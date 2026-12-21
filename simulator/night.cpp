#include "mochi_impl.cpp"
#include <cstdio>
uint16_t FB[240][320];
namespace fonts { F FreeSerifBold12pt7b{17}, FreeSerifBold9pt7b{13}, Font2{15}, FreeSerif12pt7b{17}, FreeSerifBold18pt7b{25}, FreeSerifBold24pt7b{33}, Font0{8}; }
int SIM_SR_MODE=0, SIM_SR_PAUSED=1; bool SIM_PWR=false; std::vector<int16_t> SIM_AUDIO; int SIM_PLAYS=0; int SIM_PROX=10, SIM_LIGHT=300; float SIM_G=1.0f;
m5::rtc_datetime_t SIM_RTC = {{2026,12,21,0},{1,50,0}};
Ser Serial; m5::touch_detail_t SIM_T; M5_ M5; WiFi_ WiFi; MDNS_ MDNS;
static uint32_t g_ms=0;
uint32_t millis(){return g_ms++;} /* time moves on every call, like real hardware */ void delay(uint32_t ms){g_ms+=ms;} long random(long a,long b){return a+rand()%(b-a);} void randomSeed(uint32_t){} uint32_t esp_random(){return 1;}
int SIM_WIFI=0; int WiFi_::status(){return SIM_WIFI?WL_CONNECTED:0;} void WiFi_::mode(int){} void WiFi_::begin(const char*,const char*){} IP WiFi_::localIP(){return {};} String IP::toString(){return "";}
void WebServer::on(const char*,std::function<void()>){} void WebServer::onNotFound(std::function<void()>){} void WebServer::begin(){} void WebServer::handleClient(){}
String WebServer::arg(const char*){return "";} bool WebServer::hasArg(const char*){return false;} void WebServer::send(int,const char*,const String&){} void WebServer::send_P(int,const char*,const char*){}
bool MDNS_::begin(const char*){return true;} void MDNS_::addService(const char*,const char*,int){}
void HTTPClient::setTimeout(uint16_t){} bool HTTPClient::begin(const String&){return false;} int HTTPClient::GET(){return 0;} String HTTPClient::getString(){return "";} void HTTPClient::end(){}
void configTzTime(const char*,const char*,const char*){} bool getLocalTime(struct tm*,uint32_t){return false;} int sntp_get_sync_status(){return 0;}
bool wasDown=false;
void frame(bool down,int x,int y){ SIM_T.pr=down; SIM_T.wp=down&&!wasDown; SIM_T.wr=!down&&wasDown; SIM_T.x=x; SIM_T.y=y; wasDown=down; loop(); g_ms+=1; }
void idle(int ms){ uint32_t end=g_ms+ms; while(g_ms<end) frame(false,0,0); }
const char* VN[]={"face","menu","clock","todo","play","rps","reflex","eight","msg"};
void st(const char*l){ printf("%-28s view=%-6s emo=%-8s sleeping=%d why=%d introDone=%d lastInteract_age=%u\n",l,VN[view],EMO_NAMES[emo],sleeping,(int)sleepWhy,introDone,g_ms-lastInteract);}
int main(){
  setup(); idle(4500); st("after intro");
  SIM_LIGHT=20;  idle(200000); st("after 3+ min idle at 1:50am");
  // thumb lands and stays still, covering the sensor
  SIM_PROX=600;
  frame(true,110,102); st("first touch frame");
  for(int i=0;i<10;i++) frame(true,110,102); st("touch held 0.5s");
  for(int i=0;i<30;i++) frame(true,110,102); st("touch held 2s");
  frame(false,0,0); SIM_PROX=10; idle(300); st("released");
}
