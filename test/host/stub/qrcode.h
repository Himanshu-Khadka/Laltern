#pragma once
#include <stdint.h>
typedef const uint8_t* esp_qrcode_handle_t;
typedef struct { void (*display_func)(esp_qrcode_handle_t); int max_qrcode_version; int qrcode_ecc_level; } esp_qrcode_config_t;
enum { ESP_QRCODE_ECC_LOW };
#define ESP_QRCODE_CONFIG_DEFAULT() (esp_qrcode_config_t){0, 10, 0}
inline int esp_qrcode_generate(esp_qrcode_config_t*, const char*) { return 0; }
inline int esp_qrcode_get_size(esp_qrcode_handle_t) { return 0; }
inline bool esp_qrcode_get_module(esp_qrcode_handle_t, int, int) { return false; }
