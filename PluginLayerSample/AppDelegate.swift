import DiamondLayer
import UIKit

@main
final class AppDelegate: UIResponder, UIApplicationDelegate {
    func application(
        _ application: UIApplication,
        didFinishLaunchingWithOptions launchOptions: [UIApplication.LaunchOptionsKey: Any]?
    ) -> Bool {
        // プラグインのレイヤー型は、それを使うスタイルを読み込む前に登録しておく。
        // 登録はプロセス全体で有効で、解除はできない。
        do {
            try DiamondLayerPlugin.registerPlugin()
        } catch {
            assertionFailure("ダイヤレイヤーの登録に失敗: \(error.localizedDescription)")
        }
        return true
    }

    func application(
        _ application: UIApplication,
        configurationForConnecting connectingSceneSession: UISceneSession,
        options: UIScene.ConnectionOptions
    ) -> UISceneConfiguration {
        UISceneConfiguration(name: "Default Configuration", sessionRole: connectingSceneSession.role)
    }
}
