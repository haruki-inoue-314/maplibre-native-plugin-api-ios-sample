#pragma once

#include <mln/plugin/plugin_api.h>

#ifdef __cplusplus
extern "C" {
#endif

/// MapLibre から受け取った登録関数（mln_plugin_register_v1）に、このプラグインの descriptor を渡す。
mln_plugin_status mln_diamond_layer_register(mln_plugin_register_function_v1 register_plugin,
                                             char* error_message,
                                             size_t error_message_capacity);

#ifdef __cplusplus
}
#endif
