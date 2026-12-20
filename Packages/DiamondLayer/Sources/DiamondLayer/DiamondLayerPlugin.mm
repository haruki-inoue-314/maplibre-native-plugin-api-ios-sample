#import "DiamondLayer.h"

#include "diamond_layer.hpp"

NSErrorDomain const MLNDiamondLayerPluginErrorDomain = @"com.example.diamond-layer";

@implementation MLNDiamondLayerPlugin

+ (BOOL)registerPluginWithError:(NSError **)error {
    char message[512] = {};
    // mln_plugin_register_v1 の実体はアプリがリンクする MapLibre.framework（plugin 対応版）にある。
    const mln_plugin_status status = mln_diamond_layer_register(&mln_plugin_register_v1, message, sizeof(message));
    if (status == MLN_PLUGIN_STATUS_OK || status == MLN_PLUGIN_STATUS_ALREADY_REGISTERED) {
        return YES;
    }
    if (error) {
        NSString *description = message[0] ? [NSString stringWithUTF8String:message]
                                            : @"MapLibre rejected the diamond layer plugin";
        *error = [NSError errorWithDomain:MLNDiamondLayerPluginErrorDomain
                                     code:status
                                 userInfo:@{NSLocalizedDescriptionKey: description ?: @""}];
    }
    return NO;
}

@end
