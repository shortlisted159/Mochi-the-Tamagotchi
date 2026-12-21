#pragma once
#include "Arduino.h"
#include <functional>
struct WebServer{ WebServer(int){} void on(const char*, std::function<void()>); void onNotFound(std::function<void()>); void begin(); void handleClient();
 String arg(const char*); bool hasArg(const char*); void send(int,const char*,const String&); void send_P(int,const char*,const char*); };
