// swift-tools-version: 5.9
import PackageDescription

// MapLibre iOS 7.1.0 の「plugin API 入り」ビルドを、公式の maplibre-ios-with-plugin-api と同じ
// 2 つのプロダクト（MapLibre / MapLibrePluginApi）で配るためのローカルパッケージ。
// XCFramework とヘッダーは、必ず同じリリース（ios-v7.1.0）のものを使う。
let package = Package(
    name: "MapLibreWithPlugins",
    platforms: [.iOS("15.5")],
    products: [
        // アプリがリンクする。import MapLibre で使う
        .library(name: "MapLibre", targets: ["MapLibre"]),
        // プラグインが依存する。<mln/plugin/plugin_api.h> だけを提供する
        .library(name: "MapLibrePluginApi", targets: ["MapLibrePluginApi"]),
    ],
    targets: [
        .binaryTarget(
            name: "MapLibre",
            url: "https://github.com/maplibre/maplibre-native/releases/download/ios-v7.1.0/MapLibre.dynamic.plugins.xcframework.zip",
            checksum: "f29b45700ea6b08a3508bd344b082789207c207a5db7b306a938813cf63082f8"
        ),
        .target(name: "MapLibrePluginApi"),
    ]
)
