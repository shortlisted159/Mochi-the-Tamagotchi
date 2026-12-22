#pragma once
#include "Arduino.h"
#include <map>
struct Preferences{ std::map<std::string,double> n; std::map<std::string,std::string> st;
 bool begin(const char*,bool){return true;}
 void putFloat(const char*k,float v){n[k]=v;} float getFloat(const char*k,float d){return n.count(k)?n[k]:d;}
 void putUChar(const char*k,uint8_t v){n[k]=v;} uint8_t getUChar(const char*k,uint8_t d){return n.count(k)?n[k]:d;}
 void putUInt(const char*k,uint32_t v){n[k]=v;} uint32_t getUInt(const char*k,uint32_t d){return n.count(k)?n[k]:d;}
 void putBool(const char*k,bool v){n[k]=v;} bool getBool(const char*k,bool d){return n.count(k)?n[k]:d;}
 void putInt(const char*k,int32_t v){n[k]=v;} int32_t getInt(const char*k,int32_t d){return n.count(k)?n[k]:d;}
 bool remove(const char*k){n.erase(k);return st.erase(k)>0;}
 void putString(const char*k,const String&v){st[k]=v.s;} String getString(const char*k,const String&d){return st.count(k)?String(st[k]):d;} };
