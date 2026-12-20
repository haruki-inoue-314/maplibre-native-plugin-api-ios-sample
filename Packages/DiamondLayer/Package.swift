// swift-tools-version: 5.9
import PackageDescription

let package = Package(
    name: "DiamondLayer",
    platforms: [.iOS("15.5")],
    products: [
        .library(name: "DiamondLayer", targets: ["DiamondLayer"]),
    ],
    dependencies: [
        // ヘッダーとフレームワークを同じバージョンに揃えるため、アプリと同じパッケージを参照する
        .package(path: "../MapLibreWithPlugins"),
    ],
    targets: [
        .target(
            name: "DiamondLayer",
            dependencies: [
                // プラグインはヘッダーだけに依存する。MapLibre.framework はアプリがリンクする
                .product(name: "MapLibrePluginApi", package: "MapLibreWithPlugins"),
            ]
        ),
    ],
    cxxLanguageStandard: .cxx20
)
