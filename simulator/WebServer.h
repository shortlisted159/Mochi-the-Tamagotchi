#pragma once
#include "Arduino.h"
#include <functional>
#include <map>
#include <string>
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };
struct WebServer {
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
