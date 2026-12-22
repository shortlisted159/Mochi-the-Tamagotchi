#pragma once
#include <cstdint>
#include <cstring>
#define ESP_MAC_WIFI_STA 0
inline int esp_read_mac(uint8_t* m, int) { const uint8_t v[6] = {0x24, 0x58, 0x7c, 0x12, 0x30, 0x39}; memcpy(m, v, 6); return 0; }
