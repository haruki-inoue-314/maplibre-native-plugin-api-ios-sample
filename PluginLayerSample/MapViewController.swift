import MapLibre
import UIKit

final class MapViewController: UIViewController, MLNMapViewDelegate {
    private enum ID {
        static let stationsSource = "stations"
        static let diamondLayer = "stations-diamond"
    }

    private var mapView: MLNMapView!
    private let infoLabel = UILabel()
    private var stations = Station.samples
    private var selectedStationID: Int?

    override func viewDidLoad() {
        super.viewDidLoad()
        title = "Diamond Layer"

        // 1. プラグインのレイヤー型を使うスタイル（アプリに同梱）で地図を作る
        let styleURL = Bundle.main.url(forResource: "diamond-style", withExtension: "json")
        mapView = MLNMapView(frame: view.bounds, styleURL: styleURL)
        mapView.autoresizingMask = [.flexibleWidth, .flexibleHeight]
        mapView.delegate = self
        mapView.setCenter(CLLocationCoordinate2D(latitude: 35.681, longitude: 139.740), zoomLevel: 11.3, animated: false)
        view.addSubview(mapView)

        // 2. タップで駅を選ぶ（地図のダブルタップズームを優先させる）
        let tap = UITapGestureRecognizer(target: self, action: #selector(handleTap(_:)))
        for recognizer in mapView.gestureRecognizers ?? [] where recognizer is UITapGestureRecognizer {
            tap.require(toFail: recognizer)
        }
        mapView.addGestureRecognizer(tap)

        // 3. 下部のラベルと、色を入れ替えるボタン
        setUpInfoLabel()
        navigationItem.rightBarButtonItem = UIBarButtonItem(
            title: "色を変える", style: .plain, target: self, action: #selector(shuffleColors)
        )
    }

    // MARK: - MLNMapViewDelegate

    func mapView(_ mapView: MLNMapView, didFinishLoading style: MLNStyle) {
        // 7.1.0 では、プラグインのレイヤーは素の MLNStyleLayer として見える
        if let layer = style.layer(withIdentifier: ID.diamondLayer) {
            print("plugin layer:", type(of: layer), layer.identifier)
        }
        // 駅のデータを流し込む。プラグインの layout_feature がタイルごとに呼ばれる
        stationsSource?.shape = Station.shape(stations)
    }

    // MARK: - 操作

    @objc private func handleTap(_ gesture: UITapGestureRecognizer) {
        let point = gesture.location(in: mapView)
        // プラグインの get_query_radius / query_feature が当たり判定に使われる
        let features = mapView.visibleFeatures(at: point, styleLayerIdentifiers: [ID.diamondLayer])
        select(features.first)
    }

    private func select(_ feature: MLNFeature?) {
        guard let source = stationsSource else { return }
        if let previous = selectedStationID {
            source.removeFeatureState(featureID: String(previous), stateKey: "selected")
        }
        guard let feature, let id = (feature.identifier as? NSNumber)?.intValue else {
            selectedStationID = nil
            infoLabel.text = "ダイヤをタップすると駅名を表示します"
            return
        }
        // feature-state を変えると、ホストが diamond-size の式を評価し直す（レイアウトはやり直さない）
        selectedStationID = id
        source.setFeatureState(featureID: String(id), state: ["selected": true])
        let name = feature.attribute(forKey: "name") as? String ?? "?"
        infoLabel.text = "選択中: \(name)駅"
    }

    @objc private func shuffleColors() {
        let palette = stations.map(\.color).shuffled()
        for index in stations.indices {
            stations[index].color = palette[index]
        }
        // データを差し替えると、ホストがタイルを作り直してプラグインの layout_feature を呼び直す
        stationsSource?.shape = Station.shape(stations)
    }

    private var stationsSource: MLNShapeSource? {
        mapView.style?.source(withIdentifier: ID.stationsSource) as? MLNShapeSource
    }

    private func setUpInfoLabel() {
        infoLabel.text = "ダイヤをタップすると駅名を表示します"
        infoLabel.textAlignment = .center
        infoLabel.font = .preferredFont(forTextStyle: .headline)
        infoLabel.backgroundColor = UIColor.systemBackground.withAlphaComponent(0.9)
        infoLabel.layer.cornerRadius = 12
        infoLabel.layer.masksToBounds = true
        infoLabel.translatesAutoresizingMaskIntoConstraints = false
        view.addSubview(infoLabel)
        NSLayoutConstraint.activate([
            infoLabel.leadingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.leadingAnchor, constant: 16),
            infoLabel.trailingAnchor.constraint(equalTo: view.safeAreaLayoutGuide.trailingAnchor, constant: -16),
            infoLabel.bottomAnchor.constraint(equalTo: view.safeAreaLayoutGuide.bottomAnchor, constant: -40),
            infoLabel.heightAnchor.constraint(equalToConstant: 48),
        ])
    }
}
