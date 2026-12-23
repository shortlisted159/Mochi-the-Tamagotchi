#include <map>
#include <filesystem>
#include "mochi_impl.cpp"
#include <cstdio>
uint16_t FB[240][320];
namespace fonts { F FreeSerifBold12pt7b{17}, FreeSerifBold9pt7b{13}, Font2{15}, FreeSerif12pt7b{17}, FreeSerifBold18pt7b{25}, FreeSerifBold24pt7b{33}, Font0{8}, FreeSansBold9pt7b{13}; }
int SIM_SR_MODE=0, SIM_SR_PAUSED=1; bool SIM_PWR=false; std::vector<int16_t> SIM_AUDIO; int SIM_PLAYS=0;
int SIM_PROX=10, SIM_LIGHT=300; float SIM_G=1.0f;
m5::rtc_datetime_t SIM_RTC = {{2026,12,21,0},{14,30,0}};
Ser Serial; m5::touch_detail_t SIM_T; M5_ M5; WiFi_ WiFi; MDNS_ MDNS;
static uint32_t g_ms=0;
uint32_t millis(){return g_ms++;} /* time moves on every call, like real hardware */ void delay(uint32_t ms){g_ms+=ms;} long random(long a,long b){return a+rand()%(b-a);} void randomSeed(uint32_t){} uint32_t esp_random(){return 1;}
// unused network stubs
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

// ---- a pretend Groq for the chat checks
int SIM_GROQ_STT=200, SIM_GROQ_LLM=200, SIM_GROQ_LLM_20B=200, SIM_GROQ_TTS=200; std::string SIM_GROQ_HEARD="Hi Mochi, I had a long day.", SIM_GROQ_DO="", SIM_GROQ_TTSREQ, SIM_GROQ_ACTION="none", SIM_GROQ_MODELS, SIM_GROQ_LASTREQ, SIM_GROQ_SAY="[curious] Hmmmm.... how was your day????";
int groqPost(const char* path, const char* ctype, const uint8_t* body, size_t len, String* text, uint8_t** bin, size_t* binLen) {
  std::string p(path), b((const char*)body, len);
  if (p=="audio/transcriptions") { if (b.find("whisper-large-v3-turbo")==std::string::npos || b.find("RIFF")==std::string::npos) return 400; if (SIM_GROQ_STT!=200) return SIM_GROQ_STT; *text=String(("{\"text\":\" "+SIM_GROQ_HEARD+"\"}").c_str()); return 200; }
  if (p=="chat/completions") {
    SIM_GROQ_LASTREQ=b;
    size_t m=b.find("\"model\":\""); std::string model=b.substr(m+9, b.find('"',m+9)-m-9); SIM_GROQ_MODELS+=model+";";
    if (model=="openai/gpt-oss-20b" && SIM_GROQ_LLM_20B!=200) return SIM_GROQ_LLM_20B;
    if (SIM_GROQ_LLM!=200) return SIM_GROQ_LLM;
    std::string inner="{\"say\":\""+SIM_GROQ_SAY+"\",\"mood\":\"curious\",\"happy\":50,\"full\":0,\"energy\":-2,\"clean\":0,\"action\":\""+SIM_GROQ_ACTION+"\""+(SIM_GROQ_DO.size()? ",\"do\":["+SIM_GROQ_DO+"]" : "")+"}", esc;
    for (char c: inner) { if (c=='"'||c=='\\') esc+='\\'; esc+=c; }
    *text=String(("{\"id\":\"x\",\"choices\":[{\"index\":0,\"message\":{\"role\":\"assistant\",\"content\":\""+esc+"\"}}]}").c_str()); return 200; }
  if (p=="audio/speech") {
    SIM_GROQ_TTSREQ=b;
    if (SIM_GROQ_TTS!=200) return SIM_GROQ_TTS;
    if (b.find("canopylabs/orpheus-v1-english")==std::string::npos || b.find("\"voice\":\"hannah\"")==std::string::npos) return 400;
    const uint32_t sr=24000; const size_t n=sr; uint8_t* w=(uint8_t*)malloc(44+n*2);
    uint32_t db=n*2, riff=36+db, br=sr*2; uint8_t h[44]={'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,1,0,0,0,0,0,0,0,0,0,2,0,16,0,'d','a','t','a',0,0,0,0};
    memcpy(h+4,&riff,4); memcpy(h+24,&sr,4); memcpy(h+28,&br,4); memcpy(h+40,&db,4); memcpy(w,h,44);
    int16_t* d=(int16_t*)(w+44); for (size_t i=0;i<n;i++){ double t=i/(double)sr; double env=(t<0.4||t>0.6)? sin(3.14159*fmod(t,0.4)/0.4):0; d[i]=(int16_t)(9000*env*sin(2*3.14159*220*t)); }
    *bin=w; *binLen=44+n*2; return 200; }
  return 404;
}

int main(){
  std::filesystem::remove_all("sdcard");
  SIM_SAVE("HomeWiFi","homepass1");   // like Sanjukta's cube: it already knows a Wi-Fi
  setup(); idle(4500);
  check(introDone && view==V_FACE, "intro finishes on Mochi's face"); snap("01_face_idle");
  goSleep(SW_NAP); idle(1500); check(sleeping && emo==E_SLEEP,"nap puts Mochi to sleep"); snap("02_sleeping");
  frame(true,160,120); check(!sleeping,"the first instant of a touch wakes Mochi"); frame(false,160,120); idle(300); check(emo==E_YAWN,"waking shows a yawn, not a boop");
  goSleep(SW_NIGHT); SIM_RTC.time.hours=1; idle(500); hold(160,120,1300); check(view==V_MENU,"at night, holding on sleeping Mochi opens the menu"); release(); view=V_FACE; SIM_RTC.time.hours=14; idle(300);
  
  idle(2000);
  hold(160,120,1300); check(view==V_MENU, "holding a wobbly finger for 1.3 s opens the menu"); release();
  snap("03_menu");
  // press Done (second row, last button)
  { int bw=(320-28-18)/4; tap(14+3*(bw+6)+bw/2, BTN_Y2+BTN_H/2); }
  check(view==V_FACE, "Done closes the menu");
  view=V_CLOCK; idle(300); snap("04_clock");
  tap(160,120); check(view==V_FACE, "a tap on the clock returns to the face");
  view=V_CLOCK; idle(300); hold(160,120,1300); check(view==V_MENU, "holding on the clock opens the menu"); release();
  { int bw=(320-28-18)/4; tap(14+0*(bw+6)+bw/2, BTN_Y2+BTN_H/2); } check(view==V_CLOCK, "menu Clock button opens the clock");
  tap(160,120); idle(500);
  stroke(); check(emo==E_LOVE, "stroking the screen shows love"); snap("05_love");
  idle(4000);
  hold(160,120,700); release(); check(view==V_FACE && emo!=E_LOVE, "a 0.7 s still press is not a stroke");
  // auto clock after 3 min idle (daytime)
  idle(185000); check(view==V_CLOCK, "after 3 minutes alone it shows the clock");
  tap(160,120);
  // play screens
  view=V_PLAY; idle(200); snap("06_play"); tap(160,81); check(view==V_RPS,"Play > rock paper scissors opens"); tap(60,203); idle(200); snap("07_rps");
  tap(40,22); check(view==V_PLAY,"Back from rock paper scissors");
  tap(160,116); check(view==V_REFLEX,"reflex opens"); tap(160,120); idle(5000); check(reflexState==2,"reflex eyes pop"); tap(160,120); check(reflexState==3 && reflexMs>0,"reflex records a time"); snap("08_reflex");
  tap(40,22); idle(200); check(view==V_PLAY,"Back from reflex goes to the game list");
  goFace(); idle(300);
  showMessage("message","Don't forget lunch at one!",false,S_MSG,5,SND_MSG); idle(600); snap("09_message"); tap(160,120); check(view==V_FACE,"tap closes a message");
  view=V_TODO; todos[0].text="Buy groceries"; todos[0].done=false; todos[1].text="Call mom"; todos[1].done=true; todoN=2; idle(200); snap("10_todo");
  tap(160,48+13); check(todos[0].done,"tap ticks a to-do");
  goFace();
  // emotions gallery
  const Emo gal[]={E_HAPPY,E_SAD,E_ANGRY,E_SURPRISED,E_DIZZY,E_SMUG,E_CRYING,E_CONFUSED,E_HUNGRY,E_LAUGH,E_SHY,E_EXCITED};
  for(int i=0;i<12;i++){ setEmo(gal[i],3000); idle(900); char n[32]; snprintf(n,32,"e%02d_%s",i,EMO_NAMES[gal[i]]); snap(n); }
  setEmo(E_HAPPY,0); idle(500); check(emo!=E_HAPPY,"(known) a feeling with no time limit gets replaced by the mood");
  goSleep(SW_NAP); idle(500); SIM_PWR=true; idle(200); check(view==V_MENU && !sleeping,"power button opens the menu and wakes Mochi"); SIM_PWR=true; idle(200); check(view==V_FACE,"power button again closes the menu");
  frame(true,200,100); snap("11_debug_touch"); frame(false,0,0);
  // ---- bath time ----
  {
    goFace(); sleeping=false; emoUntil=0; idle(300);
    wash(); idle(300); check(scene==SC_BATH && emo==E_BATH, "bath: Mochi closes its eyes happily");
    { std::vector<int16_t> v(VMAX); size_t n=appendClip(v.data(),0,SND_BATH); v.resize(n); check(SIM_AUDIO==v, "bath: says bath time"); }
    idle(1500); snap("b1_bath_shower");
    int p0=SIM_PLAYS; tap(160,120); check(scene==SC_BATH && SIM_PLAYS==p0, "bath: taps do not interrupt the bath");
    idle(1100); snap("b2_bath_bubbles");
    idle(1100); snap("b3_bath_shake");
    idle(900); check(emo==E_EXCITED, "bath: ends sparkly"); snap("b4_bath_sparkly");
    idle(1800); check(scene==SC_NONE, "bath: the show ends by itself");
  }
  // ---- snack time ----
  {
    goFace(); emoUntil=0; idle(300);
    feed(); idle(250); snap("e1_food_drops"); check(scene==SC_EAT && emo==E_SURPRISED, "snack: food drops in, eyes go big");
    idle(1500); check(bites>=1 && emo==E_EAT, "snack: Mochi starts eating"); snap("e2_first_bite");
    idle(800); snap("e3_more_bites"); check(bites==3, "snack: three bites so far");
    idle(1300); check(bites==4 && emo==E_LOVE, "snack: food gone, so yummy"); snap("e4_yummy");
    idle(1800); check(scene==SC_NONE, "snack: the show ends by itself");
  }
  // ---- both foods stay on screen while they bounce ----
  for (int kind = 0; kind < 2; kind++) {
    goFace(); emoUntil=0; idle(300); feed(); foodKind=kind; idle(900);
    bool seen=false; for(int y=180;y<235;y++) for(int x=140;x<180;x++) if(FB[y][x]!=C_BG) seen=true;
    check(seen, kind==0 ? "snack: the rice ball stays visible while it bounces" : "snack: the cookie stays visible while it bounces");
    idle(5000);
  }
  // ---- voice commands ----
  {
    auto clipSamples=[&](int id){ std::vector<int16_t> v(VMAX); size_t n=appendClip(v.data(),0,id); v.resize(n); return v; };
    goFace(); emoUntil=0; idle(300);
    srState=0; openMenu(); idle(100); menuArmed=true; menuButton(7); idle(100);
    check(listenState==LS_IDLE && view==V_FACE, "voice: before the ears are ready, Talk just says so");
    srState=1;
    openMenu(); idle(100); menuButton(7);
    check(listenState==LS_PREP && emo==E_LISTEN && SIM_AUDIO==clipSamples(SND_LISTEN), "voice: Talk makes Mochi say yes? and get ready");
    idle(400); check(listenState==LS_ON && micOn && !M5.Speaker.on && M5.Mic.on && SIM_SR_MODE==SR_MODE_COMMAND && !SIM_SR_PAUSED, "voice: the microphone takes over and the recognizer listens");
    snap("v1_listening");
    int p0=SIM_PLAYS; talk(SND_HI); check(SIM_PLAYS==p0, "voice: Mochi stays quiet while listening");
    srEvent(nullptr, SR_EVENT_COMMAND, VC_BATH, 0); idle(200);
    check(listenState==LS_IDLE && !micOn && M5.Speaker.on && !M5.Mic.on && SIM_SR_PAUSED, "voice: after a command the speaker gets the wiring back");
    check(scene==SC_BATH, "voice: \"take a bath\" starts bath time"); idle(6500);
    goFace(); emoUntil=0; idle(200);
    listenRequest(); idle(400); srEvent(nullptr, SR_EVENT_TIMEOUT, 0, 0); idle(100);
    check(emo==E_CONFUSED && SIM_AUDIO==clipSamples(SND_DIDNTGET), "voice: silence gets a say that again?");
    idle(2000); listenRequest(); idle(400); srEvent(nullptr, SR_EVENT_COMMAND, VC_TIMER10, 0); idle(100);
    check(mochiTimerEnd && mochiTimerEnd - millis() > 590000 && mochiTimerEnd - millis() <= 600000, "voice: set a timer for ten minutes");
    mochiTimerEnd=0; idle(1500);
    listenRequest(); idle(400); srEvent(nullptr, SR_EVENT_COMMAND, VC_LOVE, 0); idle(100);
    check(emo==E_LOVE && SIM_AUDIO==clipSamples(SND_LOVETOO), "voice: I love you gets I love you too");
    idle(2600); listenRequest(); idle(400); srEvent(nullptr, SR_EVENT_COMMAND, VC_DANCE, 0); idle(1800);
    check(scene==SC_DANCE, "voice: dance starts a dance"); snap("v2_dance"); idle(4000); check(scene==SC_NONE, "voice: the dance ends by itself");
    idle(500); listenRequest(); idle(400); tap(160,120); check(listenState==LS_IDLE && !micOn && M5.Speaker.on, "voice: a tap cancels listening");
    idle(1500); emoUntil=0; SIM_PROX=200; idle(900); check(listenState!=LS_IDLE, "voice: a hand near the chin starts listening"); SIM_PROX=10; idle(200);
    srEvent(nullptr, SR_EVENT_COMMAND, VC_HOW, 0); idle(200); check(listenState==LS_IDLE, "voice: how are you gets an answer");
    idle(2000); listenRequest(); idle(400); idle(7200); check(listenState==LS_IDLE && M5.Speaker.on, "voice: listening always ends, even if the recognizer stays silent");
    idle(2000);
  }
  // ---- music ----
  {
    goFace(); emoUntil=0; idle(300);
    SIM_WIFI=0; idle(50); view=V_PLAY; idle(200); snap("m0_play_screen"); tap(160,208);
    { std::vector<int16_t> v(VMAX); size_t n=appendClip(v.data(),0,SND_NOWIFI); v.resize(n); check(!musicOn && SIM_AUDIO==v, "music: without Wi-Fi Mochi says so"); }
    SIM_WIFI=1; idle(50); view=V_PLAY; idle(200); tap(160,208);
    check(musicOn && view==V_FACE && musReq.load()==(int)musicStation, "music: Play > Music starts the radio");
    idle(7000); musicLevel=0.6f; idle(400); snap("m1_headphones"); check(since(musicBarAt)>6000, "music: the controls hide after a while");
    tap(160,120); idle(100); check(since(musicBarAt)<1000, "music: a tap shows the controls"); snap("m2_controls");
    tap(262, 240-31); check(musicOn && musReq.load()==1, "music: Next picks the next station");
    lastInteract=millis()-200000; idle(1500); check(view==V_FACE, "music: no clock face while music plays");
    tap(160,120); idle(100); tap(160, 240-31); check(!musicOn && musReq.load()==-1, "music: Stop stops it");
    idle(300); snap("m3_after_music");
  }
  // ---- voice checks ----
  {
    auto clipSamples=[&](int id){ std::vector<int16_t> v(VMAX); size_t n=appendClip(v.data(),0,id); v.resize(n); return v; };
    bool allOk=true; for(int id=0;id<SND_COUNT;id++){ auto v=clipSamples(id); if((int)v.size()!=(int)CLIPS[id].n) allOk=false; int pk=0; for(auto x:v) pk=std::max(pk,abs((int)x)); if(pk<15000) allOk=false; }
    check(allOk,"every voice line decodes fully and is loud enough");
    goFace(); sleeping=false; int p0=SIM_PLAYS; tapCount=0; tapWindow=0; onTap(); auto a=SIM_AUDIO;
    auto boop=clipSamples(SND_BOOP), hee=clipSamples(SND_HEE);
    check(SIM_PLAYS>p0 && (a==boop || a==hee),"one tap says boop or hee");
    sleeping=true; wake(); a=SIM_AUDIO; auto yw=clipSamples(SND_YAWN), hi=clipSamples(SND_OHHI);
    check(a.size()==yw.size()+SR/12+hi.size() && std::equal(yw.begin(),yw.end(),a.begin()),"waking up: yawn, then oh hi there");
    showMessage("message","x",false,S_MSG,5,SND_MSG); a=SIM_AUDIO; auto mg=clipSamples(SND_MSG);
    check(a.size()>mg.size() && std::equal(mg.begin(),mg.end(),a.end()-mg.size()),"a message plays a chime, then you got a message");
    tap(160,120); goFace();
    volume=0; p0=SIM_PLAYS; talk(SND_HI); check(SIM_PLAYS==p0,"volume zero stays silent"); volume=60;
    FILE* f=fopen("voice_check.raw","wb"); auto h=clipSamples(SND_HELLO); fwrite(h.data(),2,h.size(),f); fclose(f);
  }
  { // ---- Wi-Fi: the phone app, and setting up Wi-Fi from a phone (nothing typed into the code)
    auto has=[](const char* t){ return server.lastBody.find(t)!=std::string::npos; };
    SIM_WIFI=1; idle(300);
    check(netState==NS_UP && wifiUp && ipStr=="192.168.1.23","with a remembered Wi-Fi, Mochi gets online");
    server.request("/"); check(has("<title>Mochi</title>"),"online: Mochi's address opens the phone app");
    server.request("/setup"); check(has("Pick your Wi-Fi"),"the app's Wi-Fi settings link opens the setup page");
    goFace(); openMenu(); menuArmed=true; idle(100); snap("p0_menu_online");
    tap(PHONE_X+50,18); idle(100);
    check(view==V_PHONE && FB[100][14]==0xFFFF,"menu > Phone app shows a code to scan"); snap("p1_phone_app");
    tap(176+60,182+17);
    check(apOn && SIM_AP && changingWifi && netState==NS_UP,"Change Wi-Fi opens Mochi's own Wi-Fi and keeps the current one"); idle(100); snap("p2_change_wifi");
    tap(W-84+37,8+15); check(!apOn && !changingWifi && netState==NS_UP,"Cancel closes Mochi's Wi-Fi again");
    goFace(); idle(200);
    WiFi.simDrop(201); idle(500); check(netState==NS_JOINING && !wifiUp,"Wi-Fi drops: Mochi tries again by itself");
    idle(26000); check(netState==NS_SETUP && apOn && netWhy.length(),"can't reach it for 25 s: Mochi opens its own Wi-Fi for setup");
    SIM_STATIONS=1;
    server.request("/hotspot-detect.html",{},"captive.apple.com");
    check(server.lastCode==302 && server.lastLocation=="http://192.168.4.1/","a phone's sign-in check is sent to the setup page");
    server.request("/",{},"192.168.4.1"); check(has("Pick your Wi-Fi") && has("Connect Mochi"),"joining Mochi's Wi-Fi opens the setup page");
    server.request("/api/scan"); idle(100); server.request("/api/scan");
    { auto b=server.lastBody; size_t a=b.find("HomeWiFi"), c=b.find("Cafe Free");
      check(a!=std::string::npos && b.find("HomeWiFi",a+1)==std::string::npos && c!=std::string::npos && a<c && b.find("\"l\":0")!=std::string::npos,
            "the page lists nearby Wi-Fi: strongest first, no repeats, open ones marked"); }
    server.request("/api/join",{{"s","HomeWiFi"},{"p","short"}}); check(has("\"ok\":0") && has("at least 8"),"a too-short password is caught right away");
    int b0=SIM_BEGINS;
    server.request("/api/join",{{"s","HomeWiFi"},{"p","wrongpass1"}}); check(has("\"ok\":1"),"the page's answer comes back before Mochi switches");
    idle(600); check(netState==NS_TRYNEW && SIM_BEGINS==b0+1,"then Mochi tries the new Wi-Fi");
    server.request("/api/wifi"); check(has("\"state\":\"trying\"") && !has("wrongpass1"),"the page sees it trying (and never sees the password)");
    WiFi.simDrop(202); idle(7000);
    check(netState==NS_SETUP && netWhy=="wrong password?" && SIM_AP,"wrong password: Mochi says so and keeps its Wi-Fi on");
    check(!strcmp((const char*)SIM_CFG.sta.password,"homepass1"),"a wrong password is not remembered, the old Wi-Fi stays");
    server.request("/api/wifi"); check(has("\"why\":\"wrong password?\""),"the page shows why it didn't work");
    view=V_PHONE; idle(100); snap("p3_wrong_password");
    server.request("/api/join",{{"s","HomeWiFi"},{"p","homepass2"}}); idle(600); SIM_WIFI=1; idle(300);
    check(netState==NS_UP && apOn && !strcmp((const char*)SIM_CFG.sta.password,"homepass2"),"right password: online, and remembered for next time");
    server.request("/api/wifi"); check(has("\"state\":\"up\"") && has("192.168.1.23"),"the page shows Mochi's new address");
    SIM_STATIONS=0; apOffAt=millis(); idle(200); check(!apOn && !SIM_AP,"with no phone on it any more, Mochi's own Wi-Fi switches off");
    apStop(); netState=NS_OFF; SIM_SAVE("",""); SIM_WIFI=0; wifiStart(); idle(100);
    check(netState==NS_SETUP && apOn && !hadSaved,"a brand-new cube opens its own Wi-Fi for setup straight away");
    check(apPass.length()==9 && apPass.substring(0,5)=="mochi","its Wi-Fi password is mochi + 4 digits, shown on screen");
    view=V_PHONE; idle(100); snap("p4_first_setup");
    goFace(); openMenu(); idle(100); snap("p5_menu_setup");
    goFace(); SIM_SAVE("HomeWiFi","homepass2"); SIM_WIFI=1; idle(300);
  }
  { // ---- AI keys: pasted on the setup page, kept on the cube, never shown in full
    auto has=[](const char* t){ return server.lastBody.find(t)!=std::string::npos; };
    const char* G="gsk_TESTkey1234567890abcdefWXYZ";
    keyBusy=false; SIM_WIFI=1; idle(200);
    server.request("/setup"); check(has("AI keys") && has("console.groq.com/keys") && has("aistudio.google.com/apikey"),"the setup page has the AI keys card with links to get keys");
    server.request("/app"); check(has("Wi-Fi and AI keys"),"the phone app links to Wi-Fi and AI keys");
    server.request("/api/keys"); check(has("\"groq\":{\"set\":0") && has("\"gemini\":{\"set\":0"),"no keys to start with");
    server.request("/api/keys/save",{{"g","gsk_short"}}); check(has("too short") && !groqKey().length(),"a too-short key is refused");
    server.request("/api/keys/save",{{"g","gsk_has a space in it 1234567890"}}); check(has("space") && !groqKey().length(),"a key with a space is refused");
    server.request("/api/keys/save",{{"g",G}});
    check(groqKey()==G && prefs.getString("kgroq","")==G,"a good Groq key is saved on the cube");
    check(has("\"end\":\"WXYZ\"") && has("\"src\":\"phone\"") && !has("TESTkey"),"the page sees only the last 4 characters");
    check(keyBusy && has("\"busy\":1"),"saving starts a check with Groq");
    server.request("/api/keys/save",{{"m","AIzaSyTESTgeminiKey0987654321"}}); check(has("checking the keys") && !geminiKey().length(),"while checking, a new save waits");
    keyBusy=false; keyOk[K_GROQ]=1;
    server.request("/api/keys/save",{{"m","AIzaSyTESTgeminiKey0987654321"}}); check(geminiKey()=="AIzaSyTESTgeminiKey0987654321" && groqKey()==G,"saving the Gemini key keeps the Groq key");
    keyBusy=false;
    server.request("/api/keys"); check(!has("TESTgemini") && !has("TESTkey") && has("\"end\":\"4321\""),"neither key ever leaves the cube in full");
    server.request("/api/keys/save",{{"clear","gemini"}}); check(!geminiKey().length() && prefs.getString("kgem","")=="" && groqKey()==G,"Remove takes away just that key");
    loadKeys(); check(groqKey()==G && keyPhone[K_GROQ],"keys survive a restart");
    SIM_WIFI=0; idle(300); keyBusy=false; startKeyCheck(); check(!keyBusy,"no check without internet");
    server.request("/api/keys/save",{{"clear","groq"}}); keyBusy=false; SIM_WIFI=1; idle(300);
  }
  { // ---- AI chat: commands stay offline, anything else becomes a spoken, feeling reply
    auto has=[](const std::string& b, const char* t){ return b.find(t)!=std::string::npos; };
    // the reply is tidied for the voice: feeling first, pauses and question marks kept but not overdone
    String a=shapeSpeech("Hmmmm.... how was your day???? \xF0\x9F\x98\x8A", "curious");
    check(a=="[curious] Hmmmm... how was your day??","a reply gets a feeling, tidy pauses and at most two question marks");
    check(shapeSpeech("[giggling] Heehee, sooo silly!!!", "laugh")=="[giggling] Heehee, sooo silly!!","a feeling the AI chose is kept");
    { std::string longS(260,'a'); String l=shapeSpeech(String(("Ooh. "+longS).c_str()),"happy"); check(l.length()<=196,"a long reply is cut to fit the voice's 200 characters"); }
    // the voice effect keeps the timing: 1 s of a 200 Hz tone stays 200 Hz but 1.3x longer, so it plays back in 1 s, 1.3x higher
    { const int sr=24000; std::vector<int16_t> x(sr); for (int i=0;i<sr;i++) x[i]=(int16_t)(8000*sin(2*M_PI*200*i/sr));
      std::vector<int16_t> y(sr*2); size_t m=stretchKeepPitch(x.data(),x.size(),1.3f,y.data(),y.size(),sr);
      int zc=0; for (size_t i=sr/10;i<m-sr/10;i++) if ((y[i-1]<0)!=(y[i]<0)) zc++; double hz=zc/2.0/((m-sr/5)/(double)sr);
      check(fabs(m/(double)sr-1.3)<0.06 && fabs(hz-200)<8,"the voice effect: same pitch, 1.3x longer before the faster playback"); }
    // set up: online with a Groq key
    goFace(); emoUntil=0; idle(300); SIM_WIFI=1; idle(200); setKey(K_GROQ,"gsk_TESTkey1234567890abcdefWXYZ"); keyBusy=false;
    keepListening=false; check(chatCan(),"with Wi-Fi and a Groq key, Mochi can chat");
    // a known command still runs offline, no Groq at all
    SIM_GROQ_MODELS=""; listenRequest(); idle(400); srEvent(nullptr, SR_EVENT_COMMAND, VC_LOVE, 0); idle(100);
    check(emo==E_LOVE && listenState==LS_IDLE && SIM_GROQ_MODELS=="","commands still work offline, without using a chat");
    idle(2700); emoUntil=0;
    // silence: no chat, no Groq request used up
    listenRequest(); idle(400); idle(5300); check(listenState==LS_IDLE && emo==E_CONFUSED && SIM_GROQ_MODELS=="","silence is not sent to Groq");
    idle(2000); emoUntil=0;
    // the recognizer giving up mid-sentence doesn't cut you off: Mochi waits for you to finish
    listenRequest(); idle(400); recLen=16000*2; recVoiceMs=1500; recLastVoice=millis(); srEvent(nullptr, SR_EVENT_TIMEOUT, 0, 0); idle(300);
    check(listenState==LS_ON,"Mochi keeps listening until you finish your sentence");
    recLastVoice=millis()-1000; idle(100);
    check(listenState==LS_CHAT && chatState.load()==CH_WORKING && emo==E_THINK && !micOn,"after you stop talking, Mochi thinks (and says hmm)");
    snap("c1_thinking");
    chatTask((void*)(uintptr_t)chatGen.load());
    check(chatState.load()==CH_READY && chatSay=="[curious] Hmmmm... how was your day??" && chatHeard=="Hi Mochi, I had a long day.","Groq hears you and Mochi gets a feeling-filled reply");
    check(has(SIM_GROQ_LASTREQ,"Tummy:") && has(SIM_GROQ_LASTREQ,"your human") && has(SIM_GROQ_LASTREQ,"reasoning_effort") && has(SIM_GROQ_LASTREQ,"Hmmmm... how was your day??"),"the AI knows Mochi's needs and how to write a line that sounds alive");
    happiness=50; float h0=happiness; idle(100);
    check(listenState==LS_CHAT && chatState.load()==CH_SPEAKING && emo==E_TALK && SIM_RATE==(uint32_t)(24000*1.3f),"Mochi speaks the reply, played smaller and higher");
    check(fabs(happiness-(h0+11))<0.2f,"the conversation changes Mochi's needs (capped)");
    idle(300); bool mouth=chatMouth>0; snap("c2_talking"); idle(1200);
    check(mouth && listenState==LS_IDLE && emo==E_CURIOUS && chatMouth<0 && !chatPcm,"the mouth follows the voice, then Mochi shows its mood");
    check(histN==1 && histUser[0]=="Hi Mochi, I had a long day.","Mochi remembers what you just talked about");
    // the next request carries the conversation so far
    idle(3000); emoUntil=0; listenRequest(); idle(400); recLen=16000; recVoiceMs=900; recLastVoice=millis()-1000; idle(100);
    SIM_GROQ_LLM_20B=429; SIM_GROQ_MODELS=""; chatTask((void*)(uintptr_t)chatGen.load());
    check(SIM_GROQ_MODELS=="openai/gpt-oss-20b;openai/gpt-oss-120b;" && chatState.load()==CH_READY,"when one free model is used up for the day, Mochi tries the other");
    check(has(SIM_GROQ_LASTREQ,"I had a long day"),"the reply knows what you said before");
    SIM_GROQ_LLM_20B=200; idle(2000); emoUntil=0;
    // out of free voice for today
    listenRequest(); idle(400); recLen=16000; recVoiceMs=900; recLastVoice=millis()-1000; idle(100);
    SIM_GROQ_TTS=429; chatTask((void*)(uintptr_t)chatGen.load()); idle(100);
    check(emo==E_CURIOUS && bubbleText=="Hmmmm... how was your day??","out of free voice for today: Mochi shows the words instead"); snap("c3_words"); listenCancel();
    SIM_GROQ_TTS=200; idle(3000); emoUntil=0; SIM_GROQ_LLM=429; listenRequest(); idle(400); recLen=16000; recVoiceMs=900; recLastVoice=millis()-1000; idle(100); chatTask((void*)(uintptr_t)chatGen.load()); idle(100);
    check(listenState==LS_IDLE && emo==E_SLEEPY && bubbleText=="all talked out for now","after the daily limit Mochi says it's all talked out"); SIM_GROQ_LLM=200; idle(2600); emoUntil=0;
    // the voice's terms aren't accepted yet, and Mochi knows today's date
    listenRequest(); idle(400); recLen=16000; recVoiceMs=900; recLastVoice=millis()-1000; idle(100);
    SIM_GROQ_TTS=-20; chatTask((void*)(uintptr_t)chatGen.load()); idle(100);
    check(listenState==LS_IDLE && emo==E_SHY && bubbleText=="accept Groq voice terms","when the voice's terms are missing, Mochi says so on screen");
    SIM_GROQ_TTS=200; idle(4200); emoUntil=0;
    { Clock c=nowClock(); struct tm t={}; t.tm_year=c.y-1900; t.tm_mon=c.mo-1; t.tm_mday=c.d; t.tm_hour=12; mktime(&t);
      char w[40]; strftime(w,sizeof w,"Today is %A, ",&t); printf("      %s\n",chatContext().substring(0,40).c_str());
      std::string x=chatContext().c_str(); check(c.ok && has(x,w) && has(x,std::to_string(c.y).c_str()),"the AI is told the right day and date"); }
    // a wrong key
    listenRequest(); idle(400); recLen=16000; recVoiceMs=900; recLastVoice=millis()-1000; idle(100);
    SIM_GROQ_STT=401; chatTask((void*)(uintptr_t)chatGen.load()); idle(100);
    check(emo==E_SAD && bubbleText=="my Groq key isn't working","a wrong key gets a clear message");
    SIM_GROQ_STT=200; idle(2600); emoUntil=0;
    // a tap stops Mochi mid-thought, and the late answer is ignored
    listenRequest(); idle(400); recLen=16000; recVoiceMs=900; recLastVoice=millis()-1000; idle(100);
    uint32_t g=chatGen.load(); tap(160,120); check(listenState==LS_IDLE,"a tap stops Mochi mid-thought");
    chatTask((void*)(uintptr_t)g); idle(200); check(listenState==LS_IDLE && chatState.load()==CH_IDLE,"an answer that comes after a tap is dropped");
    // a reply that asks for something does it
    idle(1500); emoUntil=0; hunger=40;
    SIM_GROQ_SAY="[excited] Yaaay, snack time!"; SIM_GROQ_ACTION="feed";
    listenRequest(); idle(400); recLen=16000; recVoiceMs=900; recLastVoice=millis()-1000; idle(100);
    chatTask((void*)(uintptr_t)chatGen.load()); idle(1700);
    check(scene==SC_EAT && hunger>70,"\"can I give you a snack?\" ends with Mochi eating");
    idle(6000); clearKey(K_GROQ); SIM_GROQ_SAY="[curious] Hmmmm.... how was your day????"; SIM_GROQ_ACTION="none";
  }
  // ---- v5: lists, reminders, memory and songs by voice
  { auto has=[](const std::string& b, const char* t){ return b.find(t)!=std::string::npos; };
    musicStop(); alarmRinging=false; mochiTimerEnd=0; focusOn=false; goFace(); idle(3000); emoUntil=0; SIM_WIFI=1; idle(200); setKey(K_GROQ,"gsk_TESTkey1234567890abcdefWXYZ"); keyBusy=false; keepListening=false; srState=1;
    SIM_RTC={{2026,12,23,0},{14,30,0}}; todoN=0; remN=0; noteN=0; notesSave();
    auto ask=[&](const char* what, const char* todo, bool wait=true){ SIM_GROQ_SAY=what; SIM_GROQ_DO=todo; SIM_GROQ_TTSREQ=""; if (listenState!=LS_IDLE) listenCancel(); idle(100); listenRequest(); idle(400); recLen=16000; recVoiceMs=900; recLastVoice=millis()-1000; idle(100); chatTask((void*)(uintptr_t)chatGen.load()); idle(100); (void)wait; };
    ask("[happy] Okay!", R"({"a":"todo_add","what":"buy milk","when":""},{"a":"todo_add","what":"call the \"plumber\" {soon}, ok","when":""})");
    check(todoN==2 && todos[0].text=="buy milk" && todos[1].text=="call the \"plumber\" {soon}, ok","\"add milk and call the plumber\" adds both to the list");
    check(SIM_GROQ_TTSREQ=="" && has(bubbleText.c_str(),"+ buy milk") && listenState==LS_IDLE,"chores get a quick recorded answer, no voice request used"); snap("t1_added");
    check(has(prefs.getString("todo","").c_str(),"buy milk"),"the list is saved at once");
    ask("[happy] Done!", R"({"a":"todo_done","what":"the milks"})"); check(todos[0].done && !todos[1].done,"\"tick off the milks\" finds buy milk");
    ask("[happy] Hm", R"({"a":"todo_done","what":"feed the elephant"})"); check(emo==E_CONFUSED && has(bubbleText.c_str(),"not on the list"),"ticking something that isn't there is said honestly");
    ask("[happy] Gone", R"({"a":"todo_clear_done"})"); check(todoN==1 && todos[0].text=="call the \"plumber\" {soon}, ok","clearing the finished ones");
    check(has(SIM_GROQ_LASTREQ,"Their to-do list: ") && has(SIM_GROQ_LASTREQ,"plumber") && has(SIM_GROQ_LASTREQ,"Tomorrow is Thursday, 2026-12-24"),"the AI sees the list and tomorrow's date");
    ask("[curious] You have to call the plumber!", ""); check(SIM_GROQ_TTSREQ!="" && chatState.load()==CH_SPEAKING,"a question about the list gets a spoken answer"); idle(2500);
    todoN=0; for (int i=0;i<25;i++) todoAdd(String("thing ")+String(i)); check(todoN==MAX_TODO,"the list stops at 20"); ask("[happy] ok", R"({"a":"todo_add","what":"one more"})"); check(todoN==MAX_TODO && bubbleText=="my list is full","a full list is said honestly");
    view=V_TODO; todoPage=0; idle(100); snap("t2_list"); tap(W-40,20); check(todoPage==1,"the to-do screen has pages"); tap(160,61); check(todos[6].done,"ticking works on page two"); idle(100); snap("t3_page2"); goFace(); todoN=0; saveLists();
    // when
    uint8_t h,m; uint32_t d;
    check(parseWhen("2026-12-24 09:00",h,m,d) && h==9 && m==0 && d==20261224,"tomorrow at nine");
    check(parseWhen("+20",h,m,d) && h==14 && m>=50 && d==20261223,"in twenty minutes");
    check(parseWhen("+600",h,m,d) && h==0 && d==20261224,"in ten hours is after midnight");
    check(parseWhen("17:05",h,m,d) && h==17 && m==5 && d==20261223 && parseWhen("9:00",h,m,d) && h==9 && d==20261224,"a time alone: today, or tomorrow when it has passed");
    check(parseWhen("daily 08:30",h,m,d) && d==1 && h==8 && m==30,"every day");
    check(!parseWhen("",h,m,d) && !parseWhen("soon",h,m,d) && !parseWhen("25:00",h,m,d) && !parseWhen("2020-01-01 10:00",h,m,d) && !parseWhen("+0",h,m,d) && !parseWhen(":30",h,m,d),"nonsense times are refused");
    ask("[happy] ok", R"({"a":"remind","what":"call mom","when":"2026-12-23 14:45"},{"a":"remind","what":"take vitamins","when":"daily 14:45"},{"a":"remind","what":"book tickets","when":"2026-12-24 10:00"})");
    check(remN==3 && has(bubbleText.c_str(),"2:45 pm: call mom") && has(bubbleText.c_str(),"tomorrow"),"three reminders from one sentence"); snap("t4_remind");
    { std::string pk=packRems().c_str(); remN=0; unpackLists(); check(remN==3 && rems[0].day==20261223 && rems[1].day==1 && rems[2].text=="book tickets" && packRems().c_str()==pk,"reminders survive a restart, days included"); }
    { String old="9|30|old one\n"; prefs.putString("rem",old); Reminder keep[3]={rems[0],rems[1],rems[2]}; unpackLists(); check(remN==1 && rems[0].text=="old one" && rems[0].day==0,"reminders saved by the last version still load"); for (int i=0;i<3;i++) rems[i]=keep[i]; remN=3; saveLists(); }
    ownerName="Sam"; goFace(); idle(4000); SIM_RTC.time.minutes=45; idle(200);
    check(view==V_MSG && msgText=="call mom, and take vitamins" && remN==2,"two reminders in the same minute both show, the daily one stays"); snap("t5_reminder");
    check(listenState==LS_CHAT && has(chatLine.c_str(),"Psst, Sam! You asked me to remind you... call mom"),"and Mochi says it out loud");
    SIM_GROQ_TTSREQ=""; chatTask((void*)(uintptr_t)chatGen.load()); check(chatState.load()==CH_READY && SIM_GROQ_TTSREQ!="","the reminder gets a voice"); idle(1800); check(listenState==LS_IDLE,"then Mochi is quiet again");
    { String line=chatLine; check(SD.exists(linePath(line).c_str()),"the spoken line is kept on the card"); goFace(); SIM_GROQ_TTSREQ=""; chatSpeak(line); chatTask((void*)(uintptr_t)chatGen.load()); check(SIM_GROQ_TTSREQ=="" && chatState.load()==CH_READY && chatPcmLen>20000,"next time it comes from the card, no internet used"); idle(1800); }
    SIM_RTC={{2026,12,24,0},{11,0,0}}; goFace(); idle(200); check(view==V_MSG && msgTitle=="you missed this one" && has(msgText.c_str(),"book tickets (10:00 am)") && remN==1,"a reminder that came while Mochi was off is told later, once");
    if (listenState!=LS_IDLE) listenCancel(); remN=0; saveLists(); goFace(); SIM_RTC={{2026,12,23,0},{14,30,0}}; idle(3000); emoUntil=0;
    remAdd("water the plants",14,31,20261223); chatSpeak("[happy] A long story."); { uint32_t g=chatGen.load(); SIM_RTC.time.minutes=31; idle(100); check(view==V_MSG && chatLine=="[happy] A long story.","a reminder while Mochi is talking shows at once"); chatTask((void*)(uintptr_t)g); idle(2500); check(has(chatLine.c_str(),"water the plants"),"and is spoken right after"); g=chatGen.load(); chatTask((void*)(uintptr_t)g); idle(2500); } SIM_RTC.time.minutes=30; goFace(); idle(3000); emoUntil=0;
    // timers of any length, alarm
    ask("[happy] ok", R"({"a":"timer","what":"","when":"+7"})"); check(mochiTimerEnd && (mochiTimerEnd-millis())/60000==6,"a seven minute timer"); 
    ask("[happy] ok", R"({"a":"timer_stop"})"); check(!mochiTimerEnd,"and off again");
    ask("[happy] ok", R"({"a":"alarm","when":"06:45"})"); check(alarmOn && alarmH==6 && alarmM==45,"wake me at 6:45"); ask("[happy] ok", R"({"a":"alarm_off"})"); check(!alarmOn,"alarm off");
    ask("[happy] ok", R"({"a":"remind","what":"x","when":""})"); check(remN==0 && emo==E_CONFUSED && has(bubbleText.c_str(),"when?"),"a reminder without a time asks when");
    // memory
    ask("[happy] ok", R"({"a":"remember","what":"her sister is called Mia"})"); check(noteN==1 && notes[0]=="her sister is called Mia","\"remember that\" keeps a note");
    { File f=SD.open("/mochi/memory.txt"); char b[400]={0}; f.read((uint8_t*)b,399); check(has(b,"her sister is called Mia\n") && prefs.getString("notes","")=="","the note is plain text on the card"); }
    noteN=0; notesLoad(); check(noteN==1,"notes survive a restart");
    SIM_GROQ_LASTREQ=""; ask("[happy] Mia!", ""); check(has(SIM_GROQ_LASTREQ,"Things you remember about them") && has(SIM_GROQ_LASTREQ,"called Mia") && has(SIM_GROQ_LASTREQ,"on Sam's desk"),"the AI knows your name and the notes"); idle(2500);
    cardOk=false; noteAdd("likes tea"); notesSave(); check(has(prefs.getString("notes","").c_str(),"likes tea"),"without a card, notes stay inside the cube");
    cardOk=true; notesLoad(); check(noteN==2 && prefs.getString("notes","")=="","with the card back, they move there");
    ask("[happy] ok", R"({"a":"forget","what":"my sister Mia"})"); check(noteN==1 && notes[0]=="likes tea","\"forget about my sister\" takes it away");
    ask("[happy] ok", R"({"a":"forget","what":"quantum physics"})"); check(noteN==1 && emo==E_CONFUSED,"nothing is forgotten by mistake");
    server.request("/api/notes",{{"add","plays the drums"},{"name","Alex"}}); check(noteN==2 && ownerName=="Alex" && has(server.lastBody,"plays the drums") && has(server.lastBody,"\"card\":1"),"notes and name from the phone");
    server.request("/api/notes",{{"del","0"}}); check(noteN==1 && notes[0]=="plays the drums","Forget on the phone"); noteN=0; notesSave(); ownerName="";
    // songs: from the phone in pieces
    ask("[happy] ok", R"({"a":"songs","what":""})"); check(!musicOn && bubbleText=="no songs on my card yet","no songs yet: Mochi says so");
    { std::string mp3(150000,'x'); mp3[0]='I'; mp3[1]='D'; mp3[2]='3'; mp3[3]=3; mp3[4]=0; mp3[5]=0; mp3[6]=0; mp3[7]=0; mp3[8]=1; mp3[9]=0;
      auto send=[&](const char* n, const std::string& data){ bool ok=true; for (size_t at=0; at<data.size(); at+=65536) { server.post("/api/song/put",{{"n",n},{"at",std::to_string(at)},{"total",std::to_string(data.size())}},data.substr(at,65536)); if (!has(server.lastBody,"\"ok\":1")) { ok=false; break; } } return ok; };
      check(send("Tum_Hi_Ho.mp3",mp3) && songN==1 && songName(0)=="Tum Hi Ho" && std::filesystem::file_size("sdcard/songs/Tum_Hi_Ho.mp3")==150000,"a song sent from the phone arrives whole");
      check(send("Blinding Lights.mp3",mp3) && send("../../Kal Ho: Naa Ho?.mp3",mp3) && songN==3 && std::filesystem::exists("sdcard/songs/Kal Ho Naa Ho.mp3"),"odd names are made safe");
      check(!send("notes.txt",mp3) && !send("fake.mp3",std::string(5000,'x')) && songN==3,"only real MP3s are taken");
      server.post("/api/song/put",{{"n","half.mp3"},{"at","0"},{"total","150000"}},mp3.substr(0,65536)); server.post("/api/song/put",{{"n","half.mp3"},{"at","131072"},{"total","150000"}},mp3.substr(131072)); check(has(server.lastBody,"\"err\":\"again\"") && has(server.lastBody,"\"at\":65536"),"a lost piece is noticed and sent again");
      SongFile sf("/songs/Tum_Hi_Ho.mp3",0); uint8_t b[8]; check(sf.isOpen() && sf.getPos()==138 && sf.read(b,8)==8 && b[0]=='x' && sf.getPos()==146,"the cover picture tag is skipped"); }
    std::filesystem::create_directories("sdcard/Music/Old"); fclose(fopen("sdcard/Music/Old/Perfect.mp3","w")); fclose(fopen("sdcard/Music/Old/._Perfect.mp3","w")); fclose(fopen("sdcard/Music/cover.jpg","w"));
    server.request("/api/songs",{{"scan","1"}}); check(songN==4 && has(server.lastBody,"Perfect"),"songs in any folder are found, a Mac's hidden copies are not");
    musicOn=false; ask("[happy] ok", R"({"a":"songs","what":"tum hi hoe"})"); check(musicOn && musicName(musicStation)=="Tum Hi Ho" && has(bubbleText.c_str(),"Tum Hi Ho"),"\"play tum hi hoe\" finds Tum Hi Ho"); musicBarAt=millis(); idle(100); snap("t6_song");
    { int a=musicStation; std::map<int,int> seen; for (int i=0;i<songN;i++) { seen[musicStation]++; musicStep(1); } check((int)seen.size()==songN && musicStation==a,"next goes through every song once, shuffled"); int q=musicStation; musicStep(1); musicStep(-1); check(musicStation==q,"previous goes back"); }
    { int was=musicStation; songAt=54321; listenRequest(); check(!musicOn && resumeWhat==was,"talking pauses the song"); listenCancel(); idle(1500); check(musicOn && musicStation==was,"and it carries on afterwards"); check(songSeek.load()==54321,"from the same place"); songSeek=0; }
    ask("[happy] ok", R"({"a":"next"})"); check(musicOn && musicStation>=SONG_BASE,"\"next\" while a song plays");
    { SIM_GROQ_HEARD="Play the next song."; int was=resumeWhat>=0?resumeWhat:(int)musicStation; ask("[happy] ok", (std::string("{\"a\":\"songs\",\"what\":\"")+musicName(was).c_str()+"\"}").c_str()); check(musicOn && musicStation!=was,"\"next song\" is never the same song, even when the AI names it"); SIM_GROQ_HEARD="Hi Mochi, I had a long day."; }
    ask("[happy] ok", R"({"a":"stop_music"})"); idle(2500); check(!musicOn && resumeWhat<0,"\"stop the music\" means stop");
    ask("[happy] ok", R"({"a":"songs","what":"bohemian rhapsody"})"); check(!musicOn && bubbleText=="I don't have that song","a song that isn't there is said honestly");
    ask("[happy] ok", R"({"a":"radio"})"); check(musicOn && musicStation<NSTATIONS,"the radio still works"); musicStop();
    SIM_WIFI=0; idle(300); listenRequest(); idle(400); srEvent(nullptr, SR_EVENT_COMMAND, VC_SONGS, 0); idle(100); check(musicOn && musicStation>=SONG_BASE,"\"play my songs\" works with no internet"); musicStop(); SIM_WIFI=1; idle(300); keyBusy=false;
    server.request("/api/songs",{{"play","1"}}); check(musicOn && musicStation==SONG_BASE+1 && has(server.lastBody,"\"now\":1"),"play a song from the phone"); server.request("/api/state"); check(has(server.lastBody,("\"song\":\""+std::string(songName(1).c_str())).c_str()),"the phone shows its name"); server.request("/api/songs",{{"del","1"}}); check(songN==3 && !musicOn,"and remove one"); 
    // a command hidden in a longer sentence goes to the chat; if the chat fails the command still happens
    idle(1500); emoUntil=0; todoN=0; SIM_GROQ_SAY="[happy] ok"; SIM_GROQ_DO=R"({"a":"todo_add","what":"dance class"})";
    listenRequest(); idle(400); recLen=16000*2; recVoiceMs=2200; recLastVoice=millis(); srEvent(nullptr, SR_EVENT_COMMAND, VC_DANCE, 0); idle(200); check(listenState==LS_ON && scene==SC_NONE,"\"add dance class to my list\" doesn't start a dance");
    recLastVoice=millis()-1000; idle(100); check(listenState==LS_CHAT,"it goes to the chat"); chatTask((void*)(uintptr_t)chatGen.load()); idle(100); check(todoN==1 && todos[0].text=="dance class","and lands on the list");
    idle(2500); emoUntil=0; listenRequest(); idle(400); recLen=16000; recVoiceMs=1300; recLastVoice=millis()-1000; srEvent(nullptr, SR_EVENT_COMMAND, VC_TIMER10, 0); idle(100); check(listenState==LS_CHAT && !mochiTimerEnd,"timers are read in full by the chat"); SIM_GROQ_STT=500; chatTask((void*)(uintptr_t)chatGen.load()); idle(100); check(mochiTimerEnd,"and still work when the chat can't be reached"); SIM_GROQ_STT=200; mochiTimerEnd=0; goFace(); idle(2500); emoUntil=0;
    // your turn again
    keepListening=true; SIM_GROQ_DO=""; ask("[curious] And you??",""); idle(1300); check(listenState==LS_PREP || listenState==LS_ON,"after a reply Mochi listens again"); idle(1200); check(listenState==LS_ON && emo==E_LISTEN,"no new hover needed"); snap("t7_your_turn"); idle(5000); check(listenState==LS_IDLE && emo!=E_CONFUSED,"if you say nothing, Mochi quietly stops");
    ask("[happy] Bye bye!", R"({"a":"end"})"); idle(1500); check(listenState==LS_IDLE,"after bye it doesn't listen on");
    followN=8; chatEnds=false; chatLine=""; goFace(); chatTurn(); check(listenState==LS_IDLE,"eight turns at most, in case it's the TV talking"); followN=0; keepListening=false;
    // morning brief
    todoN=0; todoAdd("buy milk"); todoAdd("call the plumber"); remN=0; remAdd("dentist",17,0,20261223); ownerName="Sam"; tempC=19; weatherCode=0;
    { String b=briefLine(nowClock()); printf("      %s (%u)\n",b.c_str(),b.length()); check(has(b.c_str(),"Good morning, Sam! It's Wednesday.") && has(b.c_str(),"2 things to do: buy milk, call the plumber.") && has(b.c_str(),"at 5:00 pm, dentist") && b.length()<=196,"the morning brief: day, weather, list and what's coming"); }
    for (int i=0;i<18;i++) todoAdd("a rather long to-do item that goes on and on and on"); check(briefLine(nowClock()).length()<=196,"the brief always fits the voice's limit");
    goFace(); idle(3000); briefAt=millis()+500; idle(700); check(listenState==LS_CHAT && has(chatLine.c_str(),"Good morning"),"and it is spoken in the morning"); { uint32_t g=chatGen.load(); listenCancel(); chatTask((void*)(uintptr_t)g); }
    { bool ok=true; srand(7); const char* junk[]={"","{","}","[","]","\"","\\","\"do\"",":",",","\"a\"","todo_add","+","-","99:99","2026-","\n","null","{\"a\":\"remind\",\"when\":\"","daily","\xF0\x9F\x98\x80"}; for (int i=0;i<200000;i++) { std::string t="{\"say\":\"x\",\"do\":["; int n=rand()%9; for (int k=0;k<n;k++) t+=junk[rand()%21]; parseReply(String(t)); uint8_t a,b; uint32_t c; std::string w; n=rand()%5; for (int k=0;k<n;k++) w+=junk[rand()%21]; if (parseWhen(String(w),a,b,c) && (a>23||b>59)) ok=false; if (chatActN>MAX_ACTS) ok=false; } check(ok,"200,000 broken replies: nothing crashes"); }
    todoN=remN=noteN=0; ownerName=""; saveLists(); notesSave(); tempC=-100; weatherCode=-1; keepListening=true; SIM_GROQ_DO=""; SIM_GROQ_SAY="[curious] Hmmmm.... how was your day????"; clearKey(K_GROQ); musicStop(); resumeWhat=-1; mochiTimerEnd=0; goFace(); idle(3000); emoUntil=0;
  }
  // ---- little habits (v4.4)
  { SIM_PROX=10; SIM_LIGHT=300; SIM_RTC.time.hours=14; if (sleeping) { sleeping=false; sleepWhy=SW_NONE; } musicStop(); alarmRinging=false; mochiTimerEnd=0; focusOn=false; goFace(); idle(4000); emoUntil=0; hunger=energy=happiness=cleanliness=90;
    float hp=happiness=60; SIM_PROX=200; idle(250); SIM_PROX=10; idle(250);
    check(emo==E_LOVE && listenState==LS_IDLE && happiness>hp+4,"a quick pass of the hand is a pat, not a request to listen");
    idle(4000); emoUntil=0; SIM_PROX=200; idle(900); check(listenState!=LS_IDLE,"holding the hand there still means listen"); SIM_PROX=10; listenCancel(); idle(3500); emoUntil=0;
    SIM_UP=-1; idle(400); check(!flipped,"a quick flip is ignored"); idle(1500); check(flipped && bubbleText=="I'm upside down!","upside down: Mochi notices"); snap("h1_flipped");
    idle(8000); check(bubbleText=="other way up, please","still upside down: Mochi complains again");
    SIM_UP=1; idle(400); check(!flipped && bubbleText=="phew. thank you!","turned back: Mochi says thank you"); idle(4000); emoUntil=0;
    weatherCode=0; tempC=28; goFace(); emo=E_IDLE; emoUntil=0; g_ms+=(20000-(g_ms%80000)%20000); while((g_ms/20000)%4!=1) g_ms+=20000; int seen=0; for(int k=0;k<60;k++){ interact(); idle(100); if(shadesOn(g_ms)) seen++; } check(seen>10,"sunglasses on a clear day"); emoUntil=0; emo=E_IDLE; nextMicro=g_ms+20000; idle(300); snap("h2_shades");
    faceStyle=2; idle(500); snap("h3_shades_classic"); faceStyle=1; idle(500); snap("h4_shades_bun"); faceStyle=0; SIM_RTC.time.hours=20; check(!sunny(),"no sunglasses in the evening"); SIM_RTC.time.hours=14; weatherCode=61; check(!sunny() && rainy(),"no sunglasses in the rain"); weatherCode=3;
    lonelyDay=-1; lonelyAt=0; goFace(); g_ms+=LONELY_MS-60000; idle(200); check(lonelyN==0,"under two hours alone: quiet"); g_ms+=61000; idle(300); check(lonelyN==1 && view==V_FACE && bubbleText=="anyone there?","two hours alone: Mochi calls out"); snap("h5_lonely");
    idle(5000); idle(6500); check(lonelyN==1 && view==V_CLOCK,"then goes back to the clock and doesn't nag"); g_ms+=LONELY_MS; idle(300); g_ms+=LONELY_MS; idle(300); g_ms+=LONELY_MS; idle(300); check(lonelyN==3,"three calls a day at most");
    goFace(); idle(500); SIM_RTC.time.hours=1; SIM_LIGHT=0; goSleep(SW_NIGHT); idle(1000); SIM_RTC.date.date=22; SIM_RTC.time.hours=7; idle(6000); check(sleeping,"7 AM in a dark room: Mochi lets you sleep");
    SIM_LIGHT=300; idle(2000); check(sleeping,"a flash of light isn't morning"); idle(2500); check(!sleeping && mornDay==22,"the curtains open: good morning"); snap("h6_morning");
    bubbleText=""; idle(5000); check(!bubbleText.startsWith("good"),"only once a day"); SIM_RTC.time.hours=14; SIM_RTC.date.date=21; interact();
  }
  printf("\n%d failures\n",fails); return fails;
}
