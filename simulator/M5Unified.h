#pragma once
#include "Arduino.h"
#include <vector>
namespace fonts { struct F{int px;}; extern F FreeSerifBold12pt7b, FreeSerifBold9pt7b, Font2, FreeSerif12pt7b, FreeSerifBold18pt7b, FreeSerifBold24pt7b, Font0, FreeSansBold9pt7b; }
extern uint16_t FB[240][320];
struct Canvas { int w=320,h=240; const fonts::F* f=nullptr; float ts=1; uint16_t tc=0xFFFF;
 Canvas(void*){} void* getBuffer(){return FB;} void setPsram(bool){} void createSprite(int a,int b){w=a;h=b;}
 void px(int x,int y,uint16_t c){ if(x>=0&&x<w&&y>=0&&y<h) FB[y][x]=c; }
 void fillSprite(uint16_t c){ for(int y=0;y<h;y++)for(int x=0;x<w;x++)FB[y][x]=c; }
 void fillRect(int x,int y,int ww,int hh,uint16_t c){ for(int j=y;j<y+hh;j++)for(int i=x;i<x+ww;i++)px(i,j,c); }
 void fillCircle(int cx,int cy,int r,uint16_t c){ for(int j=-r;j<=r;j++)for(int i=-r;i<=r;i++) if(i*i+j*j<=r*r) px(cx+i,cy+j,c); }
 void fillEllipse(int cx,int cy,int rx,int ry,uint16_t c){ if(rx<=0||ry<=0)return; for(int j=-ry;j<=ry;j++)for(int i=-rx;i<=rx;i++) if((float)i*i/(rx*rx)+(float)j*j/(ry*ry)<=1) px(cx+i,cy+j,c); }
 void fillRoundRect(int x,int y,int ww,int hh,int r,uint16_t c){ if(ww<=0||hh<=0)return; r=std::min(r,std::min(ww,hh)/2); for(int j=y;j<y+hh;j++)for(int i=x;i<x+ww;i++){ int dx=0,dy=0; if(i<x+r)dx=x+r-i; else if(i>=x+ww-r)dx=i-(x+ww-r-1); if(j<y+r)dy=y+r-j; else if(j>=y+hh-r)dy=j-(y+hh-r-1); if(dx*dx+dy*dy<=r*r) px(i,j,c);} }
 void drawCircle(int cx,int cy,int r,uint16_t c){ for(int a=0;a<360;a++) px(cx+(int)(r*cosf(a*0.01745f)),cy+(int)(r*sinf(a*0.01745f)),c);} void drawRoundRect(int x,int y,int ww,int hh,int r,uint16_t c){ fillRect(x,y,ww,1,c);fillRect(x,y+hh-1,ww,1,c);fillRect(x,y,1,hh,c);fillRect(x+ww-1,y,1,hh,c);}
 void fillTriangle(int x0,int y0,int x1,int y1,int x2,int y2,uint16_t c){ int minx=std::min({x0,x1,x2}),maxx=std::max({x0,x1,x2}),miny=std::min({y0,y1,y2}),maxy=std::max({y0,y1,y2});
   for(int y=miny;y<=maxy;y++)for(int x=minx;x<=maxx;x++){ float d1=(x-x1)*(y0-y1)-(x0-x1)*(y-y1),d2=(x-x2)*(y1-y2)-(x1-x2)*(y-y2),d3=(x-x0)*(y2-y0)-(x2-x0)*(y-y0); bool n=d1<0||d2<0||d3<0,p=d1>0||d2>0||d3>0; if(!(n&&p))px(x,y,c);} }
 void fillArc(int cx,int cy,int r0,int r1,float a0,float a1,uint16_t c){ for(int j=-r1;j<=r1;j++)for(int i=-r1;i<=r1;i++){ float d=sqrtf(i*i+j*j); if(d<r0||d>r1)continue; float a=atan2f(j,i)*57.2958f; if(a<0)a+=360; if(a>=a0&&a<=a1) px(cx+i,cy+j,c);} }
 void setFont(const fonts::F* ff){f=ff;} void setTextSize(float s){ts=s;} void setTextColor(uint16_t c){tc=c;}
 int fpx(){ return (int)((f?f->px:12)*ts); }
 int textWidth(const char*s){ return (int)(strlen(s)*fpx()*0.55f); }
 void drawString(const char*s,int x,int y){ int n=strlen(s),cw=(int)(fpx()*0.55f); for(int k=0;k<n;k++) if(s[k]!=' ') fillRect(x+k*cw+1,y+fpx()/5,cw-2,fpx()*3/5,tc); }
 void drawRightString(const char*s,int x,int y){ drawString(s,x-textWidth(s),y);} void drawCentreString(const char*s,int x,int y){ drawString(s,x-textWidth(s)/2,y);}
 void qrcode(const char* t,int x,int y,int w,int){ unsigned h=2166136261u; for(const char*p=t;*p;p++) h=(h^(uint8_t)*p)*16777619u; int n=25,c=w/n; fillRect(x,y,w,w,0xFFFF);
   for(int j=0;j<n;j++)for(int i=0;i<n;i++){ h=h*1103515245u+12345u; bool fin=(i<7&&j<7)||(i>=n-7&&j<7)||(i<7&&j>=n-7); int fi=i%(n-7),fj=j%(n-7); bool on=fin? (fi==0||fi==6||fj==0||fj==6||(fi>=2&&fi<=4&&fj>=2&&fj<=4)) : ((h>>16)&1); if(on) fillRect(x+i*c,y+j*c,c,c,0); } }
 void pushSprite(int,int){} };
typedef Canvas M5Canvas;
namespace m5 { struct touch_detail_t{ int16_t x=0,y=0; bool pr=false,wp=false,wr=false; bool isPressed()const{return pr;} bool wasPressed()const{return wp;} bool wasReleased()const{return wr;} bool wasClicked()const{return false;} };
 struct rtc_date_t{int16_t year; int8_t month,date,weekDay;}; struct rtc_time_t{int8_t hours,minutes,seconds;};
 struct rtc_datetime_t{rtc_date_t date; rtc_time_t time;}; }
struct V3{float x,y,z;}; struct ImuData{V3 accel;};
extern int SIM_PROX, SIM_LIGHT; extern float SIM_G; inline float SIM_UP=1.0f;
struct I2C{ bool writeRegister8(uint8_t,uint8_t,uint8_t,uint32_t){return true;} bool readRegister(uint8_t,uint8_t r,uint8_t*b,size_t,uint32_t){ int v = r==0x8D?SIM_PROX:SIM_LIGHT; b[0]=v&255;b[1]=(v>>8)&255; if(r==0x88){b[2]=v&255;b[3]=(v>>8)&255;} return true;} };
struct Disp{ int width(){return 320;} int height(){return 240;} int getRotation(){return 1;} void setRotation(int){} uint16_t color565(uint8_t r,uint8_t g,uint8_t b){return ((r&0xF8)<<8)|((g&0xFC)<<3)|(b>>3);} void fillScreen(uint16_t){} void setBrightness(uint8_t){} };
extern std::vector<int16_t> SIM_AUDIO; extern int SIM_PLAYS;
inline uint32_t SIM_RATE=0;
struct Spk{ bool on=true; void tone(float,uint32_t){} void stop(){} void stop(int){} void begin(){on=true;} void end(){on=false;} bool isPlaying() const {return false;} void setVolume(uint8_t){}
  bool playRaw(const int16_t* d,size_t n,uint32_t r,bool,uint32_t,int,bool){ SIM_AUDIO.assign(d,d+n); SIM_PLAYS++; SIM_RATE=r; return true;} };
inline void* ps_malloc(size_t n){ return malloc(n); }
struct Mic_{ bool on=false; void end(){on=false;} bool begin(){on=true;return true;} bool record(int16_t* d,size_t n,uint32_t){ if(!on) return false; for(size_t k=0;k<n;k++) d[k]=0; return true;} size_t isRecording() const {return 0;} }; struct Imu_{ bool update(){return true;} ImuData getImuData(){ ImuData d; d.accel={0,0,SIM_G*SIM_UP}; return d;} };
extern m5::rtc_datetime_t SIM_RTC;
struct Rtc_{ bool isEnabled(){return true;} m5::rtc_datetime_t getDateTime(){return SIM_RTC;} void setDateTime(const m5::rtc_datetime_t&d){SIM_RTC=d;} };
struct Pow{ int getBatteryLevel(){return 80;} bool isCharging(){return true;} };
extern m5::touch_detail_t SIM_T;
struct Tch{ const m5::touch_detail_t& getDetail(){return SIM_T;} int getCount(){return SIM_T.pr?1:0;} };
extern bool SIM_PWR; struct Btn{ bool wasClicked(){ bool r=SIM_PWR; SIM_PWR=false; return r;} };
struct Cfg{}; struct M5_{ Disp Display; Spk Speaker; Mic_ Mic; Imu_ Imu; Rtc_ Rtc; Pow Power; Tch Touch; I2C In_I2C; Btn BtnPWR; Cfg config(){return {};} void begin(Cfg){} void update(){} };
extern M5_ M5;
struct Ser{ void begin(int){} template<class...A> void printf(const char*,A...){} void println(const char*){} }; extern Ser Serial;
struct ESP_{ uint32_t getFreeHeap(){return 180000;} uint32_t getFreePsram(){return 4000000;} }; inline ESP_ ESP;
#define TFT_WHITE 0xFFFF
#define TFT_BLACK 0x0000
