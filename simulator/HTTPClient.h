#pragma once
#include "Arduino.h"
struct HTTPClient{ void setTimeout(uint16_t); bool begin(const String&); int GET(); String getString(); void end(); };
