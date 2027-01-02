# CLAUDE.md

MapLibre Native の C plugin API で、自作のスタイルレイヤー型 `com.example.diamond` を UIKit アプリに表示するサンプルです。Qiita のアドベントカレンダー記事「MapLibre iOS で Plugin API を試す」の題材として、記事から参照されます。

- 公開した記事: https://qiita.com/kyotonagoya/items/152ac4d6a393b06ef54f
- 記事の下書き: https://github.com/haruki-inoue-314/advent-calendar-2026/blob/haruki-inoue-314/maplibre-advent-2026/public/maplibre-native-plugin-api.md （private。PR: https://github.com/haruki-inoue-314/advent-calendar-2026/pull/4 ）
- 記事の作業工程と資料は、記事リポジトリの `notes/`（`workflow.md` など）にある

## 構成

| パス | 内容 |
| --- | --- |
| `PluginLayerSample/AppDelegate.swift` | `DiamondLayerPlugin.registerPlugin()` でプラグインを登録する（スタイルを読み込む前） |
| `PluginLayerSample/MapViewController.swift` | `MLNMapView`、タップ（`visibleFeatures(at:)` と feature-state）、色の入れ替え（`MLNShapeSource.shape`） |
| `PluginLayerSample/diamond-style.json` | プラグインの型 `com.example.diamond` のレイヤーを含むスタイル。ベース地図は OpenFreeMap |
| `PluginLayerSample/Station.swift` | 駅 10 件のデータ（座標はおおよそ） |
| `Packages/MapLibreWithPlugins/` | MapLibre iOS **7.1.0** の plugin API 入り XCFramework（binaryTarget）と、`ios-v7.1.0` の `plugin_api.h` を組にしたローカルパッケージ |
| `Packages/DiamondLayer/Sources/DiamondLayer/diamond_layer.cpp` | プラグイン本体。1 レイアウト → 2 ユニフォーム → 3 MSL → 4 当たり判定 → 5 アニメーション → 6 登録情報 の 6 ブロック |
| `Packages/DiamondLayer/Sources/DiamondLayer/DiamondLayerPlugin.mm` | Swift から呼ぶための ObjC++ ラッパー（`NS_SWIFT_NAME(DiamondLayerPlugin)`） |

## 検証済みの事実（2026-12-20、Xcode 26.6 / iOS 26.5 Simulator）

- Simulator で動くことを確認した
  - 描画、データ駆動の色、パルスのアニメーション
  - タップ判定: 新宿の中心と (+10pt, 0) は当たり、(+10pt, +10pt) と (+80pt, 0) は外れ
  - feature-state による拡大、色の入れ替え
- 実機向けビルド（署名なし）と、Swift 6 言語モードでのビルドが通る
- Xcode 27.3 でのビルドと、iOS 27.3 Simulator での起動時の表示（ひし形とベース地図）を確認した（2026-12-26）
- **未検証**
  - 実機での実行
  - 地図を傾けたとき・ズームしたときの見た目
  - Xcode 27 / iOS 27 でのタップ判定、feature-state、色の入れ替え
- 対応しているのは Metal だけ（`backend_mask = MLN_PLUGIN_BACKEND_METAL`）。Android や OpenGL / Vulkan では動かない

## 守ること（変えると壊れるもの）

- **アプリ名（`PRODUCT_NAME` / `CFBundleName`）に `Diamond` を含めない**
  - MapLibre は User-Agent にアプリ名を入れる
  - `Diamond` を含む User-Agent は、OpenFreeMap と demotiles.maplibre.org に 403（`error code: 1010`）で拒否され、ベース地図が出なくなる
- `plugin_api.h` と XCFramework は **同じリリース（ios-v7.1.0）** の組にする
  - 公式パッケージ `maplibre-ios-with-plugin-api` の `2026.11.2-globe` タグは globe ブランチのヘッダーで、7.1.0 と構造体が違う（`element_offset` などが無い）
- 7.1.0 には `MLNPluginTypeStyleLayer` が無い。プラグインのレイヤーはスタイル JSON に書く（コードからは追加できない）
- `DiamondUBO` の並びは、C++ と MSL で一致させる（`static_assert(offsetof(...))` で固定している）
- MSL は実行時にコンパイルされるので、Xcode のビルドでは文法エラーが分からない。`size_t` は MSL の予約語なのでフィールド名に使わない

## ビルドと実行（CLI）

```sh
xcodebuild -project PluginLayerSample.xcodeproj -scheme PluginLayerSample \
  -destination 'platform=iOS Simulator,name=iPhone 16' -derivedDataPath build \
  build 2>&1 | grep -E "^/.*(error|warning):|BUILD"
xcrun simctl install booted build/Build/Products/Debug-iphonesimulator/PluginLayerSample.app
xcrun simctl launch --console-pty booted com.example.PluginLayerSample
```

## 記事を書くときの約束

- 記事に載せるコード片は、このリポジトリのファイルから引用する（記憶で書き直さない）。行番号よりも、関数名・構造体名で参照する
- 「確認済み」と「未検証・推測」を書き分ける。上の「検証済みの事実」にないことを、動作確認したように書かない
- バージョンは「MapLibre iOS 7.1.0（タグ ios-v7.1.0）」のように、プラットフォーム名を付けて書く
- ライセンスは BSD 2-Clause。MapLibre 由来の部分（`plugin_api.h`、`diamond_layer.cpp` の下敷き）の著作権表示を残す
