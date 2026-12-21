#include "mochi_impl.cpp"
#include <cstdio>
uint16_t FB[240][320];
namespace fonts { F FreeSerifBold12pt7b{17}, FreeSerifBold9pt7b{13}, Font2{15}, FreeSerif12pt7b{17}, FreeSerifBold18pt7b{25}, FreeSerifBold24pt7b{33}, Font0{8}; }
int SIM_SR_MODE=0, SIM_SR_PAUSED=1; bool SIM_PWR=false; std::vector<int16_t> SIM_AUDIO; int SIM_PLAYS=0;
int SIM_PROX=10, SIM_LIGHT=300; float SIM_G=1.0f;
m5::rtc_datetime_t SIM_RTC = {{2026,12,21,0},{14,30,0}};
Ser Serial; m5::touch_detail_t SIM_T; M5_ M5; WiFi_ WiFi; MDNS_ MDNS;
static uint32_t g_ms=0;
uint32_t millis(){return g_ms++;} /* time moves on every call, like real hardware */ void delay(uint32_t ms){g_ms+=ms;} long random(long a,long b){return a+rand()%(b-a);} void randomSeed(uint32_t){} uint32_t esp_random(){return 1;}
// unused network stubs
int SIM_WIFI=0; int WiFi_::status(){return SIM_WIFI?WL_CONNECTED:0;} void WiFi_::mode(int){} void WiFi_::begin(const char*,const char*){} IP WiFi_::localIP(){return {};} String IP::toString(){return "";}
void WebServer::on(const char*,std::function<void()>){} void WebServer::onNotFound(std::function<void()>){} void WebServer::begin(){} void WebServer::handleClient(){}
String WebServer::arg(const char*){return "";} bool WebServer::hasArg(const char*){return false;} void WebServer::send(int,const char*,const String&){} void WebServer::send_P(int,const char*,const char*){}
bool MDNS_::begin(const char*){return true;} void MDNS_::addService(const char*,const char*,int){}
void HTTPClient::setTimeout(uint16_t){} bool HTTPClient::begin(const String&){return false;} int HTTPClient::GET(){return 0;} String HTTPClient::getString(){return "";} void HTTPClient::end(){}
void configTzTime(const char*,const char*,const char*){} bool getLocalTime(struct tm*,uint32_t){return false;} int sntp_get_sync_status(){return 0;}

bool wasDown=false;
void frame(bool down,int x,int y){ SIM_T.pr=down; SIM_T.wp=down&&!wasDown; SIM_T.wr=!down&&wasDown; SIM_T.x=x; SIM_T.y=y; wasDown=down; loop(); g_ms+=1; }
void idle(int ms){ uint32_t end=g_ms+ms; while(g_ms<end) frame(false,0,0); }
void tap(int x,int y){ for(int i=0;i<4;i++) frame(true,x+(i%2),y); frame(false,x,y); idle(200); }
void hold(int x,int y,int ms){ uint32_t end=g_ms+ms; int i=0; while(g_ms<end){ frame(true,x+((i++%3)-1)*2,y+((i%2)?2:-1)); } }  // 1-2 px wobble
void release(){ frame(false,0,0); idle(200); }
void stroke(){ for(int k=0;k<3;k++) for(int i=0;i<12;i++) frame(true,80+i*14,120+(i%3)); frame(false,0,0); idle(100); }
void snap(const char*name){ char fn[64]; snprintf(fn,64,"%s.ppm",name); FILE*f=fopen(fn,"wb"); fprintf(f,"P6 320 240 255\n");
  for(int y=0;y<240;y++)for(int x=0;x<320;x++){uint16_t c=FB[y][x]; unsigned char p[3]={(unsigned char)(((c>>11)&31)*255/31),(unsigned char)(((c>>5)&63)*255/63),(unsigned char)((c&31)*255/31)}; fwrite(p,1,3,f);} fclose(f);}
int fails=0;
void check(bool ok,const char*what){ printf("%s  %s\n", ok?"PASS":"FAIL", what); if(!ok)fails++; }
const char* VN[]={"face","menu","clock","todo","play","rps","reflex","eight","msg"};


std::vector<std::vector<uint16_t>> FR;
void grab(){ std::vector<uint16_t> v(240*320); for(int y=0;y<240;y++)for(int x=0;x<320;x++) v[y*320+x]=FB[y][x]; FR.push_back(v); }
uint32_t lastGrab=0;
void run(int ms){ uint32_t end=g_ms+ms; while(g_ms<end){ bubbleUntil=0; frame(false,0,0); if(g_ms-lastGrab>=66){ lastGrab=g_ms; grab(); } } fprintf(stderr,"run done at %u ms, %zu frames\n",(unsigned)g_ms,FR.size()); }  // about 15 frames a second
void dump(const char* name){ FILE*f=fopen(name,"wb"); int n=FR.size(); fwrite(&n,4,1,f); for(auto&v:FR) fwrite(v.data(),2,v.size(),f); fclose(f); FR.clear(); }
int main(){
  setup(); idle(4500); goFace(); idle(500);
  wash(); run(6400); dump("bath.raw"); fprintf(stderr,"bath dumped\n");
  emoUntil=0; fprintf(stderr,"idle...\n"); idle(800); fprintf(stderr,"feed\n"); feed(); run(5400); dump("eat.raw");
  SIM_WIFI=1; idle(50); musicPlay(0,true); idle(6500); 
  for(int i=0;i<60;i++){ musicLevel = (i%8<2)?0.7f:0.15f; run(66); }
  dump("music.raw");
  return 0;
}
