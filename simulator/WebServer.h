#pragma once
#include "Arduino.h"
#include <functional>
#include <map>
#include <string>
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };
enum HTTPRawStatus { RAW_START, RAW_WRITE, RAW_END, RAW_ABORTED };
struct HTTPRaw { HTTPRawStatus status; size_t totalSize = 0, currentSize = 0; uint8_t buf[1436]; };
struct WebServer {
  std::map<std::string, std::function<void()>> raws; HTTPRaw rawv; HTTPRaw& raw() { return rawv; }
  void on(const char* p, HTTPMethod, std::function<void()> f, std::function<void()> r) { routes[p] = f; raws[p] = r; }
  void post(const char* path, std::map<std::string, std::string> a, const std::string& body) {
    args = a; auto r = raws[path]; rawv.status = RAW_START; r(); rawv.status = RAW_WRITE;
    for (size_t i = 0; i < body.size(); i += 1436) { rawv.currentSize = std::min((size_t)1436, body.size() - i); memcpy(rawv.buf, body.data() + i, rawv.currentSize); r(); }
    rawv.status = RAW_END; r(); request(path, a);
  }
  std::map<std::string, std::function<void()>> routes;
  std::function<void()> nf;
  std::map<std::string, std::string> args;
  std::string host = "192.168.1.23", lastBody, lastType, lastLocation;
  int lastCode = 0;
  WebServer(int) {}
  void on(const char* p, std::function<void()> f) { routes[p] = f; }
  void on(const char* p, HTTPMethod, std::function<void()> f) { routes[p] = f; }
  void onNotFound(std::function<void()> f) { nf = f; }
  void begin() {}
  void handleClient() {}
  String arg(const char* n) { auto it = args.find(n); return it == args.end() ? String("") : String(it->second); }
  bool hasArg(const char* n) { return args.count(n) > 0; }
  String hostHeader() { return String(host); }
  void sendHeader(const char* k, const String& v, bool = false) { if (!strcmp(k, "Location")) lastLocation = v.s; }
  void send(int c, const char* t, const String& b) { lastCode = c; lastType = t; lastBody = b.s; }
  void send(int c, const char* t, const char* b) { lastCode = c; lastType = t; lastBody = b; }
  void send_P(int c, const char* t, const char* b) { lastCode = c; lastType = t; lastBody = b; }
  // for the checks: pretend a phone asked for a page
  void request(const char* path, std::map<std::string, std::string> a = {}, const char* h = "192.168.1.23") {
    args = a; host = h; lastLocation = ""; lastCode = 0; lastBody = "";
    auto it = routes.find(path);
    if (it != routes.end()) it->second(); else if (nf) nf();
  }
};
