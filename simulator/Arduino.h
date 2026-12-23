#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <string>
using std::min; using std::max;
#define PROGMEM
#define constrain(a,l,h) ((a)<(l)?(l):((a)>(h)?(h):(a)))
struct String { int indexOf(const String&t,int from=0)const{auto p=s.find(t.s,from<0?0:from);return p==std::string::npos?-1:(int)p;} bool startsWith(const char*t)const{return s.rfind(t,0)==0;} bool startsWith(const String&t)const{return s.rfind(t.s,0)==0;} bool endsWith(const char*t)const{size_t n=strlen(t);return s.size()>=n&&s.compare(s.size()-n,n,t)==0;} int lastIndexOf(char c)const{return s.empty()?-1:lastIndexOf(c,(int)s.size()-1);} int lastIndexOf(char c,int from)const{if(from>=(int)s.size())return -1; /* as on the cube */ auto p=s.rfind(c,from);return p==std::string::npos?-1:(int)p;} void toLowerCase(){for(auto&c:s)c=tolower((unsigned char)c);}  std::string s;
  String(){} String(const char*c):s(c?c:""){} String(const std::string&x):s(x){}
  String(int v):s(std::to_string(v)){} String(long v):s(std::to_string(v)){} String(unsigned v):s(std::to_string(v)){}
  String(unsigned long v):s(std::to_string(v)){} String(uint8_t v):s(std::to_string(v)){} String(float v,int d=2):s(std::to_string(v)){}
  String(double v,int d=2):s(std::to_string(v)){}
  unsigned length()const{return s.size();} void remove(unsigned i){ if(i<s.size()) s.erase(i); } const char* c_str()const{return s.c_str();}
  char operator[](unsigned i)const{return s[i];}
  String& operator+=(const String&o){s+=o.s;return *this;} String& operator+=(char c){s+=c;return *this;} String& operator+=(const char*c){s+=c;return *this;}
  bool operator==(const String&o)const{return s==o.s;} bool operator==(const char*o)const{return s==o;} bool operator!=(const String&o)const{return s!=o.s;} bool operator!=(const char*o)const{return s!=o;}
  int indexOf(char c,unsigned from=0)const{auto p=s.find(c,from);return p==std::string::npos?-1:(int)p;}
  int indexOf(const char*c,unsigned from=0)const{auto p=s.find(c,from);return p==std::string::npos?-1:(int)p;}
  String substring(unsigned a,unsigned b)const{return String(s.substr(a,b-a));} String substring(unsigned a)const{return String(s.substr(a));}
  long toInt()const{return atol(s.c_str());} float toFloat()const{return atof(s.c_str());}
  void trim(){ size_t a=s.find_first_not_of(" \t"); size_t b=s.find_last_not_of(" \t"); s = a==std::string::npos? "" : s.substr(a,b-a+1);} 
  void replace(const char*f,const char*t){ std::string F(f),T(t); size_t p=0; while((p=s.find(F,p))!=std::string::npos){s.replace(p,F.size(),T);p+=T.size();} } };
inline String operator+(const String&a,const String&b){String r(a);r+=b;return r;}
inline String operator+(const String&a,const char*b){String r(a);r+=b;return r;}
inline String operator+(const char*a,const String&b){String r(a);r+=b;return r;}
inline String operator+(const String&a,char b){String r(a);r+=b;return r;}
uint32_t millis(); void delay(uint32_t); long random(long,long); void randomSeed(uint32_t); uint32_t esp_random();
struct hw_timer_t;
void timerEnd(hw_timer_t*);
void timerStart(hw_timer_t*);
