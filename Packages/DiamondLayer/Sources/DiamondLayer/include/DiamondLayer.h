#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

/// `+[MLNDiamondLayerPlugin registerPluginWithError:]` が返すエラーのドメイン。
FOUNDATION_EXPORT NSErrorDomain const MLNDiamondLayerPluginErrorDomain;

/// `com.example.diamond` レイヤー型を MapLibre に登録する。
///
/// スタイルを読み込む前（MLNMapView を作る前）に呼ぶ。2 回目以降の呼び出しも成功扱いになる。
NS_SWIFT_NAME(DiamondLayerPlugin)
@interface MLNDiamondLayerPlugin : NSObject

+ (BOOL)registerPluginWithError:(NSError *_Nullable *_Nullable)error NS_SWIFT_NAME(registerPlugin());

- (instancetype)init NS_UNAVAILABLE;

@end

NS_ASSUME_NONNULL_END
