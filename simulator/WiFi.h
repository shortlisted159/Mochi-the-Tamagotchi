#pragma once
#include "Arduino.h"
#include <functional>
#include <vector>
#include "esp_wifi.h"
#define WIFI_STA 1
#define WIFI_AP 2
#define WIFI_AP_STA 3
#define WL_CONNECTED 3
#define WIFI_SCAN_RUNNING (-1)
#define WIFI_SCAN_FAILED (-2)
#define WIFI_AUTH_OPEN 0
enum WiFiEvent_t { ARDUINO_EVENT_WIFI_STA_DISCONNECTED = 1, ARDUINO_EVENT_OTHER };
struct WiFiEventInfo_t { struct { uint8_t reason; } wifi_sta_disconnected; };
struct IP { String v; String toString() const { return v; } };
inline int SIM_WIFI = 0;                 // 1: the pretend router let Mochi in
inline int SIM_STATIONS = 0;             // phones on Mochi's hotspot
inline int SIM_BEGINS = 0;               // how many times Mochi tried to join
inline String SIM_JOINED_SSID = "";
inline bool SIM_AP = false;
struct SimNet { const char* s; int r; int lock; };
inline std::vector<SimNet> SIM_NETS = {{"HomeWiFi", -48, 1}, {"Neighbours", -80, 1}, {"HomeWiFi", -60, 1}, {"Cafe Free", -70, 0}};
struct WiFi_ {
  std::function<void(WiFiEvent_t, WiFiEventInfo_t)> ev;
  int scanState = WIFI_SCAN_FAILED;
  void mode(int) {}
  void setHostname(const char*) {}
  void setSleep(bool) {}
  void setAutoReconnect(bool) {}
  void persistent(bool) {}
  void onEvent(std::function<void(WiFiEvent_t, WiFiEventInfo_t)> f) { ev = f; }
  void begin() { SIM_BEGINS++; SIM_JOINED_SSID = String((const char*)SIM_CFG.sta.ssid); }
  void begin(const char* s, const char* p) { SIM_BEGINS++; SIM_SAVE(s, p ? p : ""); SIM_JOINED_SSID = String(s); }
  bool disconnect(bool = false, bool = false) { return true; }
  int status() { return SIM_WIFI ? WL_CONNECTED : 0; }
  IP localIP() { return {String("192.168.1.23")}; }
  String SSID() { return SIM_JOINED_SSID; }
  bool softAP(const char*, const char*) { SIM_AP = true; return true; }
  bool softAPdisconnect(bool) { SIM_AP = false; return true; }
  IP softAPIP() { return {String("192.168.4.1")}; }
  int softAPgetStationNum() { return SIM_STATIONS; }
  int scanNetworks(bool, bool) { scanState = WIFI_SCAN_RUNNING; return WIFI_SCAN_RUNNING; }
  int scanComplete() { if (scanState == WIFI_SCAN_RUNNING) { scanState = (int)SIM_NETS.size(); return WIFI_SCAN_RUNNING; } return scanState; }
  String SSID(int i) { return String(SIM_NETS[i].s); }
  int RSSI(int i) { return SIM_NETS[i].r; }
  int encryptionType(int i) { return SIM_NETS[i].lock ? 3 : WIFI_AUTH_OPEN; }
  void scanDelete() { scanState = WIFI_SCAN_FAILED; }
  void simDrop(uint8_t reason) { SIM_WIFI = 0; WiFiEventInfo_t i; i.wifi_sta_disconnected.reason = reason; if (ev) ev(ARDUINO_EVENT_WIFI_STA_DISCONNECTED, i); }
};
extern WiFi_ WiFi;
