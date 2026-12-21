#pragma once
#include_next <time.h>
void configTzTime(const char*,const char*,const char*); bool getLocalTime(struct tm*,uint32_t);
