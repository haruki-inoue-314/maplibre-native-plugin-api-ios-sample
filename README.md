# MapLibre Native Plugin API iOS Sample

MapLibre Native の C plugin API で、自作のスタイルレイヤー型 `com.example.diamond` を作り、UIKit アプリの地図に表示するサンプルです。

| 起動直後 | ダイヤをタップ | 「色を変える」の後 |
| --- | --- | --- |
| ![起動直後](docs/images/sample-initial.png) | ![選択中](docs/images/sample-selected.png) | ![色の入れ替え後](docs/images/sample-shuffled.png) |

## 関連する記事

- Qiita の記事「MapLibre Native の Plugin API について」（**未公開**。下書き中）
  - 下書き: https://github.com/haruki-inoue-314/advent-calendar-2026/blob/haruki-inoue-314/maplibre-advent-2026/public/maplibre-native-plugin-api.md （private）
  - PR: https://github.com/haruki-inoue-314/advent-calendar-2026/pull/4 （private）
  - 公開したら、ここを Qiita の記事の URL に差し替える

## できること

- 駅ごとに、プラグインが描くひし形（ダイヤ）を表示する
  - プラグインは C++ と Metal Shading Language で書いている
  - 色はデータ駆動（`["get", "color"]`）
- ダイヤが 1 秒周期で脈打つ（`should_animate`）
- ダイヤをタップすると、駅名を表示してそのダイヤを大きくする
  - 当たり判定はプラグインの `query_feature`、拡大は feature-state で切り替える
- 「色を変える」で `MLNShapeSource.shape` を差し替え、色を入れ替える

## 動作環境

| 項目 | バージョン |
| --- | --- |
| Xcode | 26.6 で確認。Xcode 27 は未確認 |
| iOS | 15.5 以上。iOS 26.5 Simulator で確認 |
| MapLibre iOS | 7.1.0（plugin API 入りの `MapLibre.dynamic.plugins.xcframework`） |

## 実行方法

1. `PluginLayerSample.xcodeproj` を Xcode で開く
2. パッケージの解決を待つ。初回は約 166MB の XCFramework をダウンロードする
3. スキーム `PluginLayerSample` を選び、iPhone Simulator で Run する
4. 実機で動かす場合は、Signing & Capabilities で Team と Bundle ID（既定は `com.example.PluginLayerSample`）を自分のものに変える

ベース地図は OpenFreeMap のベクタータイルを使うので、ネットワーク接続が必要です（API キーは不要）。

## 構成

```
PluginLayerSample/                 UIKit アプリ（Storyboard なし）
  AppDelegate.swift                プラグインの登録
  MapViewController.swift          地図、タップ、色の入れ替え
  Station.swift                    駅データ
  diamond-style.json               プラグインのレイヤーを含むスタイル
Packages/
  MapLibreWithPlugins/             MapLibre iOS 7.1.0（plugin API 入り）を配るローカルパッケージ
                                   products: MapLibre（アプリ用）、MapLibrePluginApi（ヘッダーのみ。プラグイン用）
  DiamondLayer/                    自作プラグイン（C++ / MSL ＋ ObjC++ ラッパー）
```

## 注意

- **アプリ名（`CFBundleName`）に `Diamond` を含めないでください。** MapLibre は User-Agent にアプリ名を入れます。`Diamond` を含む User-Agent は、OpenFreeMap と demotiles.maplibre.org に 403（`error code: 1010`）で拒否され、ベース地図が表示されません（2026-12-20 に確認）。
- 公式パッケージ `maplibre/maplibre-ios-with-plugin-api` は使っていません。最新タグ `2026.11.2-globe` は globe ブランチのビルドで、7.1.0 とヘッダーの中身が違うためです。そこで、`ios-v7.1.0` のバイナリとヘッダーを組にしたローカルパッケージ `MapLibreWithPlugins` を使っています。
- MapLibre iOS 7.1.0 には `MLNPluginTypeStyleLayer` が無いので、プラグインのレイヤーはスタイル JSON に書いています。
- plugin API は experimental で、安定性の保証はありません。

## ライセンス

[BSD 2-Clause License](LICENSE)。MapLibre Native と同じライセンスです。

MapLibre 由来のコード（`plugin_api.h` と、`diamond_layer.cpp` の下敷きにした部分）の著作権表示「Copyright (c) 2021 MapLibre contributors」も、`LICENSE` に併記しています。

## サードパーティのコードと出典

- `Packages/MapLibreWithPlugins/Sources/MapLibrePluginApi/include/mln/plugin/plugin_api.h`
  - [maplibre/maplibre-native](https://github.com/maplibre/maplibre-native) の `ios-v7.1.0` タグのファイルを、そのままコピーしたもの
  - BSD 2-Clause License（Copyright (c) 2021 MapLibre contributors ほか。全文は maplibre-native の [LICENSE.md](https://github.com/maplibre/maplibre-native/blob/main/LICENSE.md)）
- `Packages/MapLibreWithPlugins` の binaryTarget は、maplibre-native の Release `ios-v7.1.0` に添付された `MapLibre.dynamic.plugins.xcframework.zip` を参照している
- `Packages/DiamondLayer` は、次のコードを参考に書いた（いずれも BSD 2-Clause License）
  - [louwers/maplibre-native-plugin-template](https://github.com/louwers/maplibre-native-plugin-template) の `square` レイヤー
  - maplibre-native の `plugins/plugins/ngon-layer`、`plugins/ios/ngon-layer`
- 地図データ: © [OpenMapTiles](https://openmaptiles.org/) © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright)、タイル配信: [OpenFreeMap](https://openfreemap.org/)
