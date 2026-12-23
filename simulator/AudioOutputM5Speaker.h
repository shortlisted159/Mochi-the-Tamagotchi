#pragma once
// simulator stand-in for the music path: nothing streams here, the UI is what gets tested
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <atomic>
struct AudioFileSource { virtual ~AudioFileSource(){} virtual bool close(){return true;} virtual bool isOpen(){return false;} virtual uint32_t read(void*,uint32_t){return 0;} virtual uint32_t readNonBlock(void* d,uint32_t n){return read(d,n);} virtual bool seek(int32_t,int){return false;} virtual uint32_t getSize(){return 0;} virtual uint32_t getPos(){return 0;} virtual void RegisterMetadataCB(void(*)(void*,const char*,bool,const char*),void*){} };
struct AudioOutput { virtual ~AudioOutput(){} };
struct AudioFileSourceICYStream : AudioFileSource { AudioFileSourceICYStream(const char*){} bool isOpen() override {return false;} };
struct AudioFileSourceBuffer : AudioFileSource { AudioFileSourceBuffer(AudioFileSource*,void*,int){} uint32_t read(void*,uint32_t){return 0;} uint32_t getFillLevel(){return 0;} bool loop(){return true;} };
struct AudioGenerator { virtual ~AudioGenerator(){} virtual bool begin(AudioFileSource*,AudioOutput*){return false;} virtual bool loop(){return false;} virtual bool stop(){return true;} virtual bool isRunning(){return false;} };
struct AudioGeneratorMP3 : AudioGenerator { AudioGeneratorMP3(void*,int){} };
namespace m5 { struct Speaker_Class; }
struct AudioOutputM5Speaker : AudioOutput {
  template<class T> AudioOutputM5Speaker(T*, uint8_t = 0) {}
  void setup() {}
  typedef void (*monitor_fn_t)(void*, const int16_t*, size_t);
  void setMonitor(monitor_fn_t, void*) {}
  bool stop() { return true; }
  uint32_t getFrames() const { return 0; }
  uint32_t getRate() const { return 0; }
};
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) (void)(x)
#define portEXIT_CRITICAL(x) (void)(x)
#define PRO_CPU_NUM 0
inline void vTaskDelay(int) {}
inline void vTaskDelete(void*) {}
inline int xTaskCreatePinnedToCore(void(*)(void*), const char*, int, void*, int, void*, int) { return 1; }
#ifndef strlcpy
inline size_t strlcpy_(char* d, const char* s, size_t n) { size_t l = strlen(s); if (n) { size_t k = l < n - 1 ? l : n - 1; memcpy(d, s, k); d[k] = 0; } return l; }
#define strlcpy strlcpy_
#endif
