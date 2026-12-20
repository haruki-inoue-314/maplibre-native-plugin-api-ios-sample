import CoreLocation
import MapLibre

/// 地図に並べる駅。`id` は feature-state を使うための数値 ID。
struct Station {
    let id: Int
    let name: String
    let coordinate: CLLocationCoordinate2D
    var color: String

    static let samples: [Station] = [
        Station(id: 1, name: "東京", coordinate: .init(latitude: 35.6812, longitude: 139.7671), color: "#E63946"),
        Station(id: 2, name: "有楽町", coordinate: .init(latitude: 35.6751, longitude: 139.7630), color: "#F4A261"),
        Station(id: 3, name: "新橋", coordinate: .init(latitude: 35.6664, longitude: 139.7583), color: "#E9C46A"),
        Station(id: 4, name: "浜松町", coordinate: .init(latitude: 35.6555, longitude: 139.7570), color: "#2A9D8F"),
        Station(id: 5, name: "品川", coordinate: .init(latitude: 35.6285, longitude: 139.7387), color: "#264653"),
        Station(id: 6, name: "渋谷", coordinate: .init(latitude: 35.6580, longitude: 139.7016), color: "#8338EC"),
        Station(id: 7, name: "新宿", coordinate: .init(latitude: 35.6896, longitude: 139.7006), color: "#3A86FF"),
        Station(id: 8, name: "池袋", coordinate: .init(latitude: 35.7295, longitude: 139.7109), color: "#FF006E"),
        Station(id: 9, name: "上野", coordinate: .init(latitude: 35.7138, longitude: 139.7773), color: "#06D6A0"),
        Station(id: 10, name: "秋葉原", coordinate: .init(latitude: 35.6984, longitude: 139.7731), color: "#FB8500"),
    ]

    /// MLNShapeSource.shape に渡す形（MLNPointFeature の集まり）に変換する。
    /// identifier は feature-state のキーになり、attributes はスタイルの ["get", ...] から読める。
    static func shape(_ stations: [Station]) -> MLNShape {
        let features: [MLNPointFeature] = stations.map { station in
            let feature = MLNPointFeature()
            feature.identifier = station.id
            feature.coordinate = station.coordinate
            feature.attributes = ["name": station.name, "color": station.color]
            return feature
        }
        return MLNShapeCollectionFeature(shapes: features)
    }
}
