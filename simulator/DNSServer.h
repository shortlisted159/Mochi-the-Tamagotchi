#pragma once
#include "WiFi.h"
enum class DNSReplyCode { NoError };
struct DNSServer { void setErrorReplyCode(DNSReplyCode) {} bool start(int, const char*, IP) { return true; } void stop() {} void processNextRequest() {} };
