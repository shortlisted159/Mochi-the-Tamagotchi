#pragma once
// simulator stand-in for the SD card: a folder called sdcard next to the simulator
#include "Arduino.h"
#include <filesystem>
#include <memory>
#include <vector>
#ifndef FILE_READ
#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"
#endif
inline bool SIM_CARD = true;
inline std::string simPath(const char* p) { return std::string("sdcard") + p; }
struct File {
  std::shared_ptr<FILE> f; std::string p; bool dir = false; std::vector<std::string> names; size_t k = 0; long sz = 0;
  operator bool() const { return f != nullptr || dir; }
  bool isDirectory() { return dir; }
  int read(uint8_t* b, size_t n) { return f ? (int)fread(b, 1, n, f.get()) : -1; }
  size_t write(const uint8_t* b, size_t n) { return f ? fwrite(b, 1, n, f.get()) : 0; }
  bool seek(uint32_t p) { return f && !fseek(f.get(), p, SEEK_SET); }
  size_t size() { return sz; }
  void close() { f.reset(); dir = false; }
  String getNextFileName(bool* isDir) { if (k >= names.size()) return ""; std::string n = names[k++]; *isDir = std::filesystem::is_directory("sdcard" + n); return String(n); }
};
struct SDFS {
  bool begin() { if (SIM_CARD) std::filesystem::create_directories("sdcard"); return SIM_CARD; }
  uint64_t cardSize() { return 16ull << 30; } uint64_t totalBytes() { return 16ull << 30; } uint64_t usedBytes() { return 0; }
  bool exists(const char* p) { return SIM_CARD && std::filesystem::exists(simPath(p)); }
  bool mkdir(const char* p) { return std::filesystem::create_directory(simPath(p)); }
  bool remove(const char* p) { return std::filesystem::remove(simPath(p)); }
  bool rename(const char* a, const char* b) { std::error_code e; if (std::filesystem::exists(simPath(b))) return false; std::filesystem::rename(simPath(a), simPath(b), e); return !e; }   // FAT refuses to overwrite, so this does too
  File open(const char* p, const char* m = "r") {
    File r; r.p = p; std::string h = simPath(p);
    if (!SIM_CARD) return r;
    if (std::filesystem::is_directory(h)) { r.dir = true; std::string b = p; if (b == "/") b = ""; for (auto& e : std::filesystem::directory_iterator(h)) r.names.push_back(b + "/" + e.path().filename().string()); std::sort(r.names.begin(), r.names.end()); return r; }
    FILE* f = fopen(h.c_str(), (std::string(m) + "b").c_str());
    if (f) { r.f = std::shared_ptr<FILE>(f, fclose); r.sz = std::filesystem::file_size(h); }
    return r;
  }
};
inline SDFS SD;
