#pragma once
#include <cstdint>
#include <cstring>
typedef int esp_err_t;
#define ESP_OK 0
typedef enum { WIFI_IF_STA = 0, WIFI_IF_AP } wifi_interface_t;
typedef struct { uint8_t ssid[32]; uint8_t password[64]; } wifi_sta_config_t;
typedef union { wifi_sta_config_t sta; } wifi_config_t;
inline wifi_config_t SIM_CFG = {};                     // the Wi-Fi the pretend cube remembers
inline esp_err_t esp_wifi_get_config(wifi_interface_t, wifi_config_t* c) { *c = SIM_CFG; return ESP_OK; }
inline esp_err_t esp_wifi_set_config(wifi_interface_t, wifi_config_t* c) { SIM_CFG = *c; return ESP_OK; }
inline void SIM_SAVE(const char* s, const char* p) { memset(&SIM_CFG, 0, sizeof SIM_CFG); strncpy((char*)SIM_CFG.sta.ssid, s, 32); strncpy((char*)SIM_CFG.sta.password, p, 64); }
