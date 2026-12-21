#pragma once
#include "Arduino.h"
#define WIFI_STA 1
#define WL_CONNECTED 3
struct IP{ String toString(); };
struct WiFi_{ void mode(int); void begin(const char*,const char*); int status(); IP localIP(); void setSleep(bool){} void begin(){} }; extern WiFi_ WiFi;
