// SPDX-License-Identifier: BSD-2-Clause
// Copyright (c) 2026 Haruki Inoue
// Copyright (c) 2021 MapLibre contributors
// Copyright (c) 2018-2021 MapTiler.com
// Copyright (c) 2014-2020 Mapbox
// louwers/maplibre-native-plugin-template の square レイヤーと、maplibre-native の ngon-layer を下敷きにしている。
// ライセンスの全文はリポジトリ直下の LICENSE を参照。
//
// com.example.diamond: 点フィーチャーごとに、画面に正対したひし形を描くレイヤー型。
//
//   {"id": "stations", "type": "com.example.diamond", "source": "stations",
//    "paint": {"diamond-color": ["get", "color"], "diamond-size": 28, "diamond-pulse": 0.25}}
//
// - diamond-color / diamond-size / diamond-pulse は定数・ズーム式・データ駆動式・feature-state に対応する
// - diamond-pulse が 0 より大きいと、ひし形が脈打つように拡大縮小する（should_animate で再描画を続ける）
// - query_feature を実装しているので、MLNMapView.visibleFeatures(at:) でタップ判定ができる
//
// iOS（Metal）専用。OpenGL / Vulkan 用のシェーダーは用意していない。

#include "diamond_layer.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <string_view>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// 文字列ヘルパー（mln_plugin_string は NUL 終端を要求しない「ポインタ + 長さ」）
// ---------------------------------------------------------------------------

constexpr mln_plugin_string str(const char* value, size_t size) { return {value, size}; }

template <size_t N>
constexpr mln_plugin_string str(const char (&value)[N]) {
    return str(value, N - 1);
}

// ---------------------------------------------------------------------------
// 1. レイアウト（タイルのワーカースレッドで呼ばれる）
// ---------------------------------------------------------------------------

// シェーダーの頂点属性 ID。2〜5 はプロパティがデータ駆動のときだけ使われる。
constexpr uint32_t positionAttribute = 0;
constexpr uint32_t cornerAttribute = 1;
constexpr uint32_t sizeAttribute = 2;         // float2: 下側と上側のズーム段の値
constexpr uint32_t colorMinimumAttribute = 3; // float4: 下側のズーム段の色
constexpr uint32_t colorMaximumAttribute = 4; // float4: 上側のズーム段の色
constexpr uint32_t pulseAttribute = 5;        // float2

constexpr uint32_t vertexStream = 0;
constexpr uint64_t diamondDrawable = 1;

// ひし形の 4 頂点は、どれも点の中心のタイル座標と「どの角か」を持つ。
// 頂点シェーダーが角の方向へ size / 2 ピクセルだけ押し出す。
struct Vertex {
    int16_t position[2];
    int16_t corner[2];
};
static_assert(sizeof(Vertex) == 8);

struct Layout {
    uint32_t extent = 8192;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    // インデックスは 16 bit なので、頂点を 65536 個ずつのセグメントに分ける。
    std::vector<mln_plugin_segment_v1> segments;
    // どの頂点がどのフィーチャーのものか。データ駆動の値をホストが書き込むのに使う。
    std::vector<mln_plugin_feature_vertex_range_v1> featureRanges;
    // finish_layout でホストに渡すビュー。destroy_layout まで有効でなければならない。
    mln_plugin_vertex_stream_v1 stream{};
    std::array<mln_plugin_attribute_binding_v1, 2> attributes{};
    mln_plugin_drawable_descriptor_v1 drawable{};
};

void startSegment(Layout& layout) {
    mln_plugin_segment_v1 segment{};
    segment.struct_size = sizeof(segment);
    segment.vertex_offset = static_cast<uint32_t>(layout.vertices.size());
    segment.index_offset = static_cast<uint32_t>(layout.indices.size());
    layout.segments.push_back(segment);
}

mln_plugin_status createLayout(const mln_plugin_layout_context_v1* context, void** instance) try {
    if (!context || context->struct_size < sizeof(*context) || !instance) return MLN_PLUGIN_STATUS_INVALID_ARGUMENT;
    auto layout = std::unique_ptr<Layout>(new (std::nothrow) Layout());
    if (!layout) return MLN_PLUGIN_STATUS_CALLBACK_ERROR;
    layout->extent = context->extent;
    startSegment(*layout);
    *instance = layout.release(); // ここから先の所有権はホストに移る（destroy_layout で解放する）
    return MLN_PLUGIN_STATUS_OK;
} catch (...) {
    return MLN_PLUGIN_STATUS_CALLBACK_ERROR;
}

mln_plugin_status layoutFeature(void* instance, const mln_plugin_feature_v1* feature) try {
    if (!instance || !feature || feature->struct_size < sizeof(*feature) ||
        feature->geometry_type != MLN_PLUGIN_GEOMETRY_POINT || (feature->point_count && !feature->points)) {
        return MLN_PLUGIN_STATUS_INVALID_ARGUMENT;
    }
    auto& layout = *static_cast<Layout*>(instance);
    const auto firstVertex = static_cast<uint32_t>(layout.vertices.size());
    const auto extent = static_cast<int>(layout.extent);

    for (size_t i = 0; i < feature->point_count; ++i) {
        const auto point = feature->points[i];
        // タイルには境界の外側（バッファ）の点も入っている。自分のタイルの点だけ描いて二重描画を防ぐ。
        if (point.x < 0 || point.y < 0 || point.x >= extent || point.y >= extent) continue;

        if (layout.segments.back().vertex_length > std::numeric_limits<uint16_t>::max() - 4u) {
            startSegment(layout);
        }
        auto& segment = layout.segments.back();
        const auto base = static_cast<uint16_t>(segment.vertex_length);
        // 上・右・下・左の順。角の座標の |x| + |y| はどれも 1 になる。
        constexpr int16_t corners[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        for (const auto& corner : corners) {
            layout.vertices.push_back({{point.x, point.y}, {corner[0], corner[1]}});
        }
        const uint16_t triangles[] = {base,
                                      static_cast<uint16_t>(base + 1),
                                      static_cast<uint16_t>(base + 2),
                                      base,
                                      static_cast<uint16_t>(base + 2),
                                      static_cast<uint16_t>(base + 3)};
        layout.indices.insert(layout.indices.end(), std::begin(triangles), std::end(triangles));
        segment.vertex_length += 4;
        segment.index_length += 6;
    }

    if (layout.vertices.size() > firstVertex) {
        layout.featureRanges.push_back({sizeof(mln_plugin_feature_vertex_range_v1),
                                        feature->feature_index,
                                        diamondDrawable,
                                        firstVertex,
                                        static_cast<uint32_t>(layout.vertices.size() - firstVertex)});
    }
    return MLN_PLUGIN_STATUS_OK;
} catch (...) {
    // コールバックから C++ の例外を外に出してはいけない（plugin_api.h の約束）。
    return MLN_PLUGIN_STATUS_CALLBACK_ERROR;
}

mln_plugin_status finishLayout(void* instance, mln_plugin_bucket_v1* bucket) {
    if (!instance || !bucket || bucket->struct_size < sizeof(*bucket)) return MLN_PLUGIN_STATUS_INVALID_ARGUMENT;
    auto& layout = *static_cast<Layout*>(instance);
    if (layout.indices.empty()) return MLN_PLUGIN_STATUS_OK; // このタイルには描くものが無い
    if (layout.segments.back().index_length == 0) layout.segments.pop_back();

    layout.stream = {sizeof(mln_plugin_vertex_stream_v1),
                     vertexStream,
                     reinterpret_cast<const uint8_t*>(layout.vertices.data()),
                     layout.vertices.size() * sizeof(Vertex),
                     static_cast<uint32_t>(layout.vertices.size()),
                     sizeof(Vertex)};
    layout.attributes = {{
        {sizeof(mln_plugin_attribute_binding_v1), positionAttribute, vertexStream, offsetof(Vertex, position), 0},
        {sizeof(mln_plugin_attribute_binding_v1), cornerAttribute, vertexStream, offsetof(Vertex, corner), 0},
    }};

    auto& drawable = layout.drawable;
    drawable.struct_size = sizeof(drawable);
    drawable.drawable_key = diamondDrawable;
    drawable.shader_id = str("diamond");
    drawable.depth_mode = MLN_PLUGIN_DRAWABLE_DEPTH_READ_ONLY;
    drawable.attributes = layout.attributes.data();
    drawable.attribute_count = layout.attributes.size();
    drawable.segments = layout.segments.data();
    drawable.segment_count = layout.segments.size();

    bucket->vertex_streams = &layout.stream;
    bucket->vertex_stream_count = 1;
    bucket->indices = layout.indices.data();
    bucket->index_count = layout.indices.size();
    bucket->drawables = &layout.drawable;
    bucket->drawable_count = 1;
    bucket->feature_vertex_ranges = layout.featureRanges.data();
    bucket->feature_vertex_range_count = layout.featureRanges.size();
    return MLN_PLUGIN_STATUS_OK;
}

void destroyLayout(void* instance) { delete static_cast<Layout*>(instance); }

// ---------------------------------------------------------------------------
// 2. ユニフォームブロック（レンダースレッドで毎フレーム呼ばれる）
// ---------------------------------------------------------------------------

// 下の MSL の DiamondUBO と同じ並び。オフセットがずれると表示が壊れるので static_assert で固定する。
// matrix / extrudeScale / time はプラグインが書き、それ以外（プロパティの値と補間係数）はホストが書く。
struct alignas(16) DiamondUBO {
    float matrix[16];      // タイル座標 → クリップ座標
    float extrudeScale[2]; // 画面のピクセル → クリップ座標
    float size;            // diamond-size（データ駆動でないとき）
    float sizeT;           // diamond-size のズーム段の補間係数
    float color[4];        // diamond-color（乗算済みアルファ。データ駆動でないとき）
    float colorT;
    float pulse;           // diamond-pulse（データ駆動でないとき）
    float pulseT;
    float time;            // 経過秒（アニメーション用）
};
static_assert(offsetof(DiamondUBO, extrudeScale) == 64);
static_assert(offsetof(DiamondUBO, size) == 72);
static_assert(offsetof(DiamondUBO, color) == 80);
static_assert(offsetof(DiamondUBO, colorT) == 96);
static_assert(offsetof(DiamondUBO, pulse) == 100);
static_assert(offsetof(DiamondUBO, time) == 108);
static_assert(sizeof(DiamondUBO) == 112);

float elapsedSeconds() {
    using clock = std::chrono::steady_clock;
    static const auto start = clock::now(); // 関数内 static の初期化はスレッドセーフ
    const std::chrono::duration<double> elapsed = clock::now() - start;
    // float の精度が落ちないよう、適当な周期で巻き戻す（1 秒周期のアニメーションなので 1000 秒でよい）
    return static_cast<float>(std::fmod(elapsed.count(), 1000.0));
}

mln_plugin_status updateUniform(const mln_plugin_uniform_context_v1* context,
                                uint32_t uniformID,
                                uint8_t* output,
                                size_t outputSize) {
    if (!context || context->struct_size < sizeof(*context) || !output || uniformID != 0 ||
        outputSize != sizeof(DiamondUBO)) {
        return MLN_PLUGIN_STATUS_INVALID_ARGUMENT;
    }
    // ホストが書くプロパティの範囲は上書きしない。自分のフィールドだけを書く。
    std::memcpy(output + offsetof(DiamondUBO, matrix), context->tile_matrix, sizeof(DiamondUBO::matrix));
    std::memcpy(output + offsetof(DiamondUBO, extrudeScale), context->pixels_to_gl_units, sizeof(float) * 2);
    const float time = elapsedSeconds();
    std::memcpy(output + offsetof(DiamondUBO, time), &time, sizeof(float));
    return MLN_PLUGIN_STATUS_OK;
}

// ---------------------------------------------------------------------------
// 3. シェーダー（Metal Shading Language）
// ---------------------------------------------------------------------------
//
// ホストは先頭に次のマクロを足してからコンパイルする。
// - MLN_PLUGIN_UNIFORM_0_BINDING: ユニフォームブロック 0 のバッファ番号
// - MLN_PLUGIN_PROPERTY_DIAMOND_SIZE_IS_UNIFORM など: 1 ならユニフォームから、0 なら頂点属性から値を読む

constexpr char metalSource[] = R"SHADER(
struct alignas(16) DiamondUBO {
    float4x4 matrix;
    float2 extrude_scale;
    float size;
    float size_t_;
    float4 color;
    float color_t;
    float pulse;
    float pulse_t;
    float time;
};

struct DiamondVertex {
    short2 position [[attribute(0)]];
    short2 corner [[attribute(1)]];
#if !MLN_PLUGIN_PROPERTY_DIAMOND_SIZE_IS_UNIFORM
    float2 size [[attribute(2)]];
#endif
#if !MLN_PLUGIN_PROPERTY_DIAMOND_COLOR_IS_UNIFORM
    float4 color_min [[attribute(3)]];
    float4 color_max [[attribute(4)]];
#endif
#if !MLN_PLUGIN_PROPERTY_DIAMOND_PULSE_IS_UNIFORM
    float2 pulse [[attribute(5)]];
#endif
};

struct DiamondFragment {
    float4 position [[position, invariant]];
    float4 color;
    float2 local;      // ひし形の中での位置（角で |x| + |y| = 1）
    float size;        // 画面上の大きさ（ピクセル）
};

DiamondFragment vertex diamondVertex(thread const DiamondVertex vertx [[stage_in]],
                                     device const DiamondUBO& u [[buffer(MLN_PLUGIN_UNIFORM_0_BINDING)]]) {
    float size = u.size;
    float4 color = u.color;
    float pulse = u.pulse;
#if !MLN_PLUGIN_PROPERTY_DIAMOND_SIZE_IS_UNIFORM
    size = mix(vertx.size.x, vertx.size.y, u.size_t_);
#endif
#if !MLN_PLUGIN_PROPERTY_DIAMOND_COLOR_IS_UNIFORM
    color = mix(vertx.color_min, vertx.color_max, u.color_t);
#endif
#if !MLN_PLUGIN_PROPERTY_DIAMOND_PULSE_IS_UNIFORM
    pulse = mix(vertx.pulse.x, vertx.pulse.y, u.pulse_t);
#endif
    // 1 秒周期で 1.0 〜 1.0 + pulse 倍に拡大縮小する
    float wave = 0.5 + 0.5 * sin(u.time * 6.2831853);
    size = max(size, 0.0) * (1.0 + max(pulse, 0.0) * wave);

    float4 position = u.matrix * float4(float2(vertx.position), 0.0, 1.0);
    // w を掛けると、地図を傾けても画面上の大きさが変わらない
    position.xy += float2(vertx.corner) * 0.5 * size * u.extrude_scale * position.w;
    return {position, color, float2(vertx.corner), size};
}

half4 fragment diamondFragment(DiamondFragment in [[stage_in]]) {
    float d = abs(in.local.x) + abs(in.local.y);         // 中心 0、縁 1
    float aa = fwidth(d);                                // 1 ピクセルぶんの d の変化量
    float border = clamp(3.0 / max(in.size, 1.0), 0.0, 0.5); // 白い縁取りの太さ（約 1.5px 相当）
    float edge = 1.0 - smoothstep(1.0 - aa, 1.0, d);     // 縁のアンチエイリアス
    float inner = 1.0 - smoothstep(1.0 - border - aa, 1.0 - border, d);
    // 色は乗算済みアルファ。白い縁取り（不透明）と塗りを混ぜる。
    float4 white = float4(1.0, 1.0, 1.0, 1.0) * in.color.a;
    float4 color = mix(white, in.color, inner) * edge;
    return half4(color);
}
)SHADER";

// ---------------------------------------------------------------------------
// 4. 当たり判定（MLNMapView.visibleFeatures(at:) から使われる）
// ---------------------------------------------------------------------------

const mln_plugin_value* valueFor(const mln_plugin_property_value_v1* values, size_t count, std::string_view name) {
    for (size_t i = 0; i < count; ++i) {
        if (std::string_view(values[i].name.data, values[i].name.size) == name) return &values[i].value;
    }
    return nullptr;
}

float floatValue(const mln_plugin_property_value_v1* values, size_t count, std::string_view name, float fallback) {
    const auto* value = valueFor(values, count, name);
    return value && value->type == MLN_PLUGIN_VALUE_FLOAT ? value->data.float_value : fallback;
}

struct ScreenPoint {
    double x, y;
};

// タイル座標 → 画面座標（論理ピクセル）。w <= 0（カメラの後ろ）のときは false。
bool toScreen(double x, double y, const mln_plugin_query_context_v1& c, ScreenPoint& out) {
    const double* m = c.tile_matrix;
    const double cx = m[0] * x + m[4] * y + m[12];
    const double cy = m[1] * x + m[5] * y + m[13];
    const double cw = m[3] * x + m[7] * y + m[15];
    if (cw <= 0) return false;
    out = {(cx / cw + 1) * 0.5 * c.viewport_width, (1 - cy / cw) * 0.5 * c.viewport_height};
    return true;
}

uint8_t queryFeature(const mln_plugin_feature_v1* feature,
                     const mln_plugin_tile_point_v1* query,
                     size_t queryCount,
                     const mln_plugin_query_context_v1* context,
                     const mln_plugin_property_value_v1* properties,
                     size_t propertyCount) try {
    if (!feature || !feature->points || !query || !queryCount || !context ||
        context->struct_size < sizeof(*context)) {
        return 0;
    }
    // パルスで一番大きくなったときの大きさで判定する
    const double size = std::max(0.0f, floatValue(properties, propertyCount, "diamond-size", 24)) *
                        (1.0 + std::max(0.0f, floatValue(properties, propertyCount, "diamond-pulse", 0)));
    const double half = size / 2;

    // クエリの形（点なら 1 点、矩形なら多角形）の外接矩形を画面座標で求める
    double minX = std::numeric_limits<double>::infinity(), minY = minX;
    double maxX = -minX, maxY = -minX;
    for (size_t i = 0; i < queryCount; ++i) {
        ScreenPoint p{};
        if (!toScreen(query[i].x, query[i].y, *context, p)) return 0;
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }

    for (size_t i = 0; i < feature->point_count; ++i) {
        ScreenPoint center{};
        if (!toScreen(feature->points[i].x, feature->points[i].y, *context, center)) continue;
        // ひし形の中心に一番近い、クエリ矩形内の点
        const double nx = std::clamp(center.x, minX, maxX);
        const double ny = std::clamp(center.y, minY, maxY);
        // ひし形の内側 ⇔ |dx| + |dy| <= size / 2
        if (std::abs(nx - center.x) + std::abs(ny - center.y) <= half) return 1;
    }
    return 0;
} catch (...) {
    return 0;
}

// 広域判定用の半径（画面のピクセル）。データ駆動の値は statistics に最小・最大が入ってくる。
float queryRadius(const mln_plugin_property_statistics_v1* statistics,
                  size_t statisticsCount,
                  const mln_plugin_property_value_v1* cameraProperties,
                  size_t cameraPropertyCount) {
    float size = floatValue(cameraProperties, cameraPropertyCount, "diamond-size", 24);
    float pulse = floatValue(cameraProperties, cameraPropertyCount, "diamond-pulse", 0);
    for (size_t i = 0; i < statisticsCount; ++i) {
        const std::string_view name(statistics[i].property_name.data, statistics[i].property_name.size);
        if (statistics[i].maximum.type != MLN_PLUGIN_VALUE_FLOAT) continue;
        if (name == "diamond-size") size = std::max(size, statistics[i].maximum.data.float_value);
        if (name == "diamond-pulse") pulse = std::max(pulse, statistics[i].maximum.data.float_value);
    }
    return std::max(0.0f, size) * (1.0f + std::max(0.0f, pulse)) / 2;
}

// ---------------------------------------------------------------------------
// 5. アニメーション
// ---------------------------------------------------------------------------

// 0 以外を返している間、地図は再描画を続ける。diamond-pulse が 0 なら止めて電池を節約する。
// データ駆動の値は「フィーチャー無し」で評価されるので、ここではデフォルト値になる点に注意。
uint8_t shouldAnimate(const mln_plugin_property_value_v1* properties, size_t propertyCount) {
    return floatValue(properties, propertyCount, "diamond-pulse", 0) > 0 ? 1 : 0;
}

// ---------------------------------------------------------------------------
// 6. 登録情報
// ---------------------------------------------------------------------------

constexpr mln_plugin_value makeFloat(float value) {
    mln_plugin_value result{};
    result.struct_size = sizeof(result);
    result.type = MLN_PLUGIN_VALUE_FLOAT;
    result.data.float_value = value;
    return result;
}

constexpr mln_plugin_value makeColor(float r, float g, float b, float a) {
    mln_plugin_value result{};
    result.struct_size = sizeof(result);
    result.type = MLN_PLUGIN_VALUE_COLOR;
    result.data.color_value = {r, g, b, a}; // 登録時はストレートアルファ。ホストが乗算済みに変換する
    return result;
}

constexpr uint32_t anyExpression = MLN_PLUGIN_EXPRESSION_CAMERA | MLN_PLUGIN_EXPRESSION_FEATURE |
                                   MLN_PLUGIN_EXPRESSION_COMPOSITE | MLN_PLUGIN_EXPRESSION_FEATURE_STATE;

constexpr mln_plugin_property_descriptor_v1 property(mln_plugin_string name, mln_plugin_value value, float minimum) {
    mln_plugin_property_descriptor_v1 result{};
    result.struct_size = sizeof(result);
    result.name = name;
    result.type = value.type;
    result.default_value = value;
    result.expression_capabilities = anyExpression;
    result.supports_transitions = 1;
    result.has_minimum = value.type == MLN_PLUGIN_VALUE_FLOAT;
    result.minimum = minimum;
    return result;
}

// スタイルの "paint" に書けるプロパティとデフォルト値
const std::array<mln_plugin_property_descriptor_v1, 3> properties = {{
    property(str("diamond-color"), makeColor(0.13f, 0.45f, 0.85f, 1.0f), 0),
    property(str("diamond-size"), makeFloat(24), 0),
    property(str("diamond-pulse"), makeFloat(0), 0),
}};

// 頂点属性。location は 0 から連番にする
const std::array<mln_plugin_shader_attribute_v1, 6> attributes = {{
    {sizeof(mln_plugin_shader_attribute_v1), positionAttribute, 0, str("a_position"), MLN_PLUGIN_VERTEX_INT16_X2},
    {sizeof(mln_plugin_shader_attribute_v1), cornerAttribute, 1, str("a_corner"), MLN_PLUGIN_VERTEX_INT16_X2},
    {sizeof(mln_plugin_shader_attribute_v1), sizeAttribute, 2, str("a_size"), MLN_PLUGIN_VERTEX_FLOAT_X2},
    {sizeof(mln_plugin_shader_attribute_v1), colorMinimumAttribute, 3, str("a_color_min"), MLN_PLUGIN_VERTEX_FLOAT_X4},
    {sizeof(mln_plugin_shader_attribute_v1), colorMaximumAttribute, 4, str("a_color_max"), MLN_PLUGIN_VERTEX_FLOAT_X4},
    {sizeof(mln_plugin_shader_attribute_v1), pulseAttribute, 5, str("a_pulse"), MLN_PLUGIN_VERTEX_FLOAT_X2},
}};

const std::array<mln_plugin_uniform_block_descriptor_v1, 1> uniformBlocks = {{
    {sizeof(mln_plugin_uniform_block_descriptor_v1),
     0,
     str("DiamondUBO"),
     sizeof(DiamondUBO),
     MLN_PLUGIN_SHADER_STAGE_VERTEX,
     MLN_PLUGIN_UNIFORM_DRAWABLE},
}};

// プロパティの値の置き場所。定数・ズーム式ならユニフォームのオフセットに、データ駆動なら頂点属性に入る。
// minimum と maximum に同じ属性 ID を指定すると、2 つのズーム段の値を 1 つの float2 に詰める。
const std::array<mln_plugin_shader_property_binding_v1, 3> propertyBindings = {{
    {sizeof(mln_plugin_shader_property_binding_v1),
     str("diamond-size"),
     MLN_PLUGIN_PROPERTY_ENCODING_FLOAT,
     0,
     offsetof(DiamondUBO, size),
     sizeAttribute,
     sizeAttribute,
     0,
     offsetof(DiamondUBO, sizeT)},
    {sizeof(mln_plugin_shader_property_binding_v1),
     str("diamond-color"),
     MLN_PLUGIN_PROPERTY_ENCODING_COLOR,
     0,
     offsetof(DiamondUBO, color),
     colorMinimumAttribute,
     colorMaximumAttribute,
     0,
     offsetof(DiamondUBO, colorT)},
    {sizeof(mln_plugin_shader_property_binding_v1),
     str("diamond-pulse"),
     MLN_PLUGIN_PROPERTY_ENCODING_FLOAT,
     0,
     offsetof(DiamondUBO, pulse),
     pulseAttribute,
     pulseAttribute,
     0,
     offsetof(DiamondUBO, pulseT)},
}};

const std::array<mln_plugin_shader_source_v1, 1> shaderSources = {{
    {sizeof(mln_plugin_shader_source_v1),
     MLN_PLUGIN_BACKEND_METAL,
     str(metalSource),
     {}, // Metal ではフラグメント側も vertex_source に含めるので空
     str("diamondVertex"),
     str("diamondFragment")},
}};

const mln_plugin_shader_descriptor_v1 shader = [] {
    mln_plugin_shader_descriptor_v1 value{};
    value.struct_size = sizeof(value);
    value.shader_id = str("diamond");
    value.sources = shaderSources.data();
    value.source_count = shaderSources.size();
    value.attributes = attributes.data();
    value.attribute_count = attributes.size();
    value.uniform_blocks = uniformBlocks.data();
    value.uniform_block_count = uniformBlocks.size();
    value.property_bindings = propertyBindings.data();
    value.property_binding_count = propertyBindings.size();
    return value;
}();

const mln_plugin_layer_type_v1 layerType = [] {
    mln_plugin_layer_type_v1 value{};
    value.struct_size = sizeof(value);
    value.layer_type = str("com.example.diamond"); // スタイル JSON の "type"
    value.backend_mask = MLN_PLUGIN_BACKEND_METAL;
    value.properties = properties.data();
    value.property_count = properties.size();
    value.geometry_type_mask = MLN_PLUGIN_GEOMETRY_POINT;
    value.shaders = &shader;
    value.shader_count = 1;
    value.create_layout = createLayout;
    value.layout_feature = layoutFeature;
    value.finish_layout = finishLayout;
    value.destroy_layout = destroyLayout;
    value.query_feature = queryFeature;
    value.update_uniform_block = updateUniform;
    value.get_query_radius = queryRadius;
    value.should_animate = shouldAnimate;
    return value;
}();

const mln_plugin_descriptor_v1 descriptor = {sizeof(mln_plugin_descriptor_v1),
                                             MLN_PLUGIN_ABI_VERSION_1,
                                             str("com.example.diamond-layer"),
                                             str("0.1.0"),
                                             MLN_PLUGIN_ABI_VERSION_1,
                                             MLN_PLUGIN_ABI_VERSION_1,
                                             &layerType,
                                             1};

} // namespace

extern "C" mln_plugin_status mln_diamond_layer_register(mln_plugin_register_function_v1 registerPlugin,
                                                        char* errorMessage,
                                                        size_t errorMessageCapacity) {
    if (!registerPlugin) return MLN_PLUGIN_STATUS_NOT_FOUND;
    // ホストは descriptor の中身をコピーする。保持するのはコールバックのアドレスだけ。
    return registerPlugin(&descriptor, errorMessage, errorMessageCapacity);
}
