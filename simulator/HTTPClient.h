#pragma once
#include "Arduino.h"
#include "NetworkClientSecure.h"
struct HTTPClient{ void setTimeout(uint16_t); bool begin(const String&); int GET(); String getString(); void end(); bool begin(NetworkClientSecure&, const String& u){ return begin(u); } void addHeader(const String&, const String&){} };
