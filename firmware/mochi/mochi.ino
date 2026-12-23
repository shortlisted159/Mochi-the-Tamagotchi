// =====================================================================
//  Mochi  -  desk pet for M5Stack CoreS3 / CoreS3 Lite
//
//  On the cube:
//    stroke the screen   -> love + purr
//    tap                 -> boop (3+ taps: giggles, 7+: "hey!")
//    shake               -> dizzy        tilt -> eyes slide
//    hold 1 second       -> menu (needs, volume, brightness, feed, clean,
//                           nap, play, clock, to-do, focus)
//    dark room / night   -> sleeps        hand near camera -> says hi
//    left alone 3 min    -> calm clock face
//    Play > Music         -> internet radio, with headphones on (needs Wi-Fi)
//    hand near the chin   -> Mochi says "yes?" and listens for a voice command (or menu > Talk)
//
//  Wi-Fi: no typing needed. Menu > "Set up Wi-Fi" shows a code: scan it with your phone to join
//    Mochi's own Wi-Fi, a page opens, pick your home Wi-Fi and type its password there.
//  On your phone (same Wi-Fi): menu > "Phone app" shows a code to scan, or open http://mochi.local
// =====================================================================

#include <M5Unified.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <time.h>
#include <esp_sntp.h>
#include <DNSServer.h>
#include <esp_wifi.h>
#ifndef MOCHI_SIM
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>
#endif
#include <esp_mac.h>
#include <NetworkClientSecure.h>
#include <atomic>
#include <AudioFileSourceICYStream.h>   // music: install "ESP8266Audio" by Earle F. Philhower in the Library Manager
#include <AudioFileSourceBuffer.h>
#include <AudioGeneratorMP3.h>
#include <SPI.h>
#include <SD.h>                        // songs and memory on the SD card
#include "AudioOutputM5Speaker.h"       // from M5Unified's web radio example (keep this file next to mochi.ino)
#include <esp32-hal-sr.h>              // voice commands: Espressif's offline speech recognizer, built into the ESP32 core
                                       // (upload with Tools > Partition Scheme > "Custom": it uses partitions.csv next to this file)

// ============================ YOUR SETTINGS ============================
const char* WIFI_NAME   = "";           // optional: your Wi-Fi name (easier: leave empty and use menu > Set up Wi-Fi)
const char* WIFI_PASS   = "";           // your Wi-Fi password, inside the quotes
const char* TIMEZONE    = "IST-5:30";   // India time
const float WEATHER_LAT = 12.97f;       // Bengaluru; change for another city
const float WEATHER_LON = 77.59f;
const char* NEWS_COUNTRY = "IN";        // whose news to look at first (IN India, US, GB, ...)
const float S           = 1.35f;        // face size (1.0 small, 1.5 big)
// AI chat (needs Wi-Fi and a Groq key, pasted on the setup page)
const char* OWNER_NAME  = "";           // your name, so Mochi can use it when it chats (optional)
const char* CHAT_VOICE  = "hannah";     // Groq voice: autumn, diana, hannah (female) or austin, daniel, troy (male)
const float CHAT_PITCH  = 1.3f;         // how much smaller and higher Mochi makes that voice (1.0 = as it is)
// Mochi's voice: 0 classic, 1 toddler, 2 soft, 3 bouncy. Change the number and upload again.
// Listen to them all first: extras/mochi-voice-picker.html
#ifndef MOCHI_VOICE
#define MOCHI_VOICE 0
#endif
// Radio stations for music: a name and an http:// MP3 stream address. Add your own the same way.
const char* const STATIONS[][2] = {
  {"Chill (SomaFM Groove Salad)", "http://ice1.somafm.com/groovesalad-128-mp3"},
  {"Beats (SomaFM Fluid)",        "http://ice1.somafm.com/fluid-128-mp3"},
  {"Radio Paradise",              "http://stream.radioparadise.com/mp3-128"},
  {"Jazz (181.fm Jazz Mix)",      "http://listen.181fm.com/181-jazzmix_128k.mp3"},
  {"FIP (eclectic)",              "http://icecast.radiofrance.fr/fip-midfi.mp3"},
};
// =======================================================================
#include "mochi_voice.h"     // loads the voice chosen above from src/voices
#if __has_include("secrets.h")
#include "secrets.h"          // optional: #define GROQ_API_KEY "gsk_..." and GEMINI_API_KEY "AIza..." (git ignores this file)
#endif
#ifndef GROQ_API_KEY
#define GROQ_API_KEY ""
#endif
#ifndef GEMINI_API_KEY
#define GEMINI_API_KEY ""
#endif
const int NSTATIONS = sizeof(STATIONS) / sizeof(STATIONS[0]);

const char* MOCHI_VERSION = "v5.2.1";
const uint32_t LONELY_MS = 7200000;    // how long Mochi waits alone before calling out (2 hours); 0xFFFFFFFF = never
const bool DEBUG_INFO = false;         // true shows version, speed and touch in the corner

// ---------------------------------------------------------------- types
// (kept at the top so the Arduino IDE knows them before any function)
struct Note { uint16_t f; uint16_t ms; };
struct Seg { uint16_t f0, f1, ms; uint8_t wave, vib, amp; };
enum Mouth { M_NONE, M_SMILE, M_GRIN, M_O, M_FROWN, M_FLAT, M_WAVY, M_CHOMP, M_SMIRK };
struct Pose { float w, h, rt, rb, lt, tl, y, blush, mouth; uint8_t mt; uint32_t fx; };
enum Emo {
  E_IDLE, E_HAPPY, E_EXCITED, E_LOVE, E_LAUGH, E_CURIOUS, E_SURPRISED, E_SHY, E_BORED,
  E_SAD, E_ANGRY, E_SLEEPY, E_SLEEP, E_DIZZY, E_HUNGRY, E_WINK, E_EAT, E_YAWN, E_DOT,
  E_SMUG, E_SCARED, E_CRYING, E_CONFUSED, E_FOCUS, E_PLAYALONE, E_BATH, E_VIBE, E_LISTEN, E_THINK, E_TALK, E_COUNT
};
enum Scene { SC_NONE, SC_BATH, SC_EAT, SC_DANCE };
struct Spring { float x, v; };
enum SleepWhy { SW_NONE, SW_DARK, SW_NAP, SW_NIGHT };
enum View { V_FACE, V_MENU, V_CLOCK, V_TODO, V_PLAY, V_RPS, V_REFLEX, V_EIGHT, V_MSG, V_PHONE };
struct Shape { float wm, hm, rm; };
struct Todo { String text; bool done; uint8_t h, m, ring; uint32_t day; };   // day: 0 no time, 1 every day, or 20261224. ring: 0 a reminder, 1 rings like an alarm, +2 once you have been told
struct Bday { String name; uint8_t m, d; };
struct Reminder { uint8_t h, m; String text; uint32_t day; bool ring; };   // day: 0 the next time that hour comes, 1 every day, or a date like 20261224
struct Clock { int y, mo, d, h, mi, s; bool ok; };

// functions with default values are declared here once
void play(const Note* n, int len, bool interrupt = true);
void talk(int id, int then = -1);
void springTo(Spring& s, float target, float k = 0.24f, float damp = 0.66f);
// shows and music (defined further down)
void startScene(Scene sc);
void sceneTick(uint32_t now);
void drawFood();
void fillRoundTri(int ax, int ay, int bx, int by, int cx, int cy, int r, uint16_t c);
void drawBath(int cy, int lx);
void drawHeadphones(int x, int cy, int gap);
void drawNotes(uint32_t now, int cy);
void drawMusicBar();
void musicPlay(int i, bool greet);
void musicStop();
void musicStep(int d);
String musicTitle();
void voiceInit();
void listenRequest();
void listenTick(uint32_t now);
void listenCancel();
void drawListening(uint32_t now, int cy);
void drawDance(uint32_t now, int cy);
void startSetup();
void setupServer();
String jsonEsc(const String& s);
void apStop();
void openPhone();
void phoneTouch();
void drawPhone(uint32_t now);
void button(int x, int y, int w, int h, const char* label, bool primary);
bool hit(int tx, int ty, int x, int y, int w, int h);

// ---------------------------------------------------------------- effects
const uint32_t FX_HEART = 1, FX_SPIRAL = 2, FX_CLOSED = 4, FX_WINK = 8, FX_ZZZ = 16,
               FX_STARS = 32, FX_TEAR = 64, FX_FOOD = 128, FX_CUR = 256, FX_BOUNCE = 512,
               FX_CONF = 1024, FX_Q = 2048, FX_SHAKE = 4096, FX_JUGGLE = 8192, FX_HAPPYCL = 16384;

//                    w    h   rt  rb   lid  tilt  y   blush mouth  type      effects
const Pose POSES[E_COUNT] = {
  /* IDLE      */ {70,  88, 26, 26, 0,   0,   0,   0,   0,   M_NONE,  0},
  /* HAPPY     */ {76,  60, 32, 10, 0,   0,  -8,   1,   1,   M_SMILE, 0},
  /* EXCITED   */ {78, 100, 34, 34, 0,   0, -10, 0.6,   1,   M_GRIN,  FX_STARS | FX_BOUNCE},
  /* LOVE      */ {70,  88, 26, 26, 0,   0,   0,   1, 0.8,   M_SMILE, FX_HEART | FX_BOUNCE},
  /* LAUGH     */ {80,  38, 18,  8, 0,   0, -10,   1,   1,   M_GRIN,  FX_BOUNCE},
  /* CURIOUS   */ {70,  90, 26, 26, 0,   0,  -6,   0,   0,   M_NONE,  FX_CUR},
  /* SURPRISED */ {60, 110, 30, 30, 0,   0, -12,   0, 0.9,   M_O,     0},
  /* SHY       */ {62,  70, 26, 22, 0,   0,   8,   1, 0.6,   M_SMILE, 0},
  /* BORED     */ {72,  74, 24, 24, 0.5, 0,   6,   0, 0.8,   M_FLAT,  0},
  /* SAD       */ {66,  76, 26, 26, 0.38,-1, 10,   0, 0.9,   M_FROWN, 0},
  /* ANGRY     */ {74,  72, 20, 20, 0.5, 1,   4,   0, 0.9,   M_FROWN, 0},
  /* SLEEPY    */ {74,  30, 12, 12, 0.3, 0,  12,   0,   0,   M_NONE,  0},
  /* SLEEP     */ {74,   8,  4,  4, 0,   0,  16,   0,   0,   M_NONE,  FX_CLOSED | FX_ZZZ},
  /* DIZZY     */ {70,  88, 26, 26, 0,   0,   0,   0, 0.9,   M_WAVY,  FX_SPIRAL},
  /* HUNGRY    */ {72,  92, 28, 28, 0.12,-0.5, 4,  0,   1,   M_WAVY,  FX_FOOD},
  /* WINK      */ {76,  60, 32, 10, 0,   0,  -6, 0.6,   1,   M_SMILE, FX_WINK},
  /* EAT       */ {76,  56, 32, 10, 0,   0,  -6, 0.7,   1,   M_CHOMP, 0},
  /* YAWN      */ {74,  28, 14, 14, 0.2, 0,   6,   0, 1.3,   M_O,     0},
  /* DOT       */ {10,  10,  5,  5, 0,   0,   0,   0,   0,   M_NONE,  0},
  /* SMUG      */ {72,  64, 24, 24, 0.42,0,   2,   0,   1,   M_SMIRK, 0},
  /* SCARED    */ {46,  58, 20, 20, 0,   0,  -2,   0, 0.8,   M_WAVY,  FX_SHAKE},
  /* CRYING    */ {60,  64, 26, 26, 0.38,-1, 10,   0, 0.9,   M_WAVY,  FX_TEAR},
  /* CONFUSED  */ {68,  84, 26, 26, 0,   0,   0,   0, 0.9,   M_WAVY,  FX_CONF | FX_Q},
  /* FOCUS     */ {74,  62, 22, 22, 0.32,0,   4,   0, 0.6,   M_FLAT,  0},
  /* PLAYALONE */ {70,  84, 26, 26, 0,   0,   0, 0.3, 0.7,   M_SMILE, FX_JUGGLE},
  /* BATH      */ {76,  60, 32, 10, 0,   0,  -4,   1, 0.8,   M_SMILE, FX_HAPPYCL},
  /* VIBE      */ {76,  60, 32, 10, 0,   0,  -4, 0.5,   1,   M_SMILE, FX_HAPPYCL},
  /* LISTEN    */ {68,  98, 34, 34, 0,   0,  -8,   0,   0,   M_NONE,  0},
  /* THINK     */ {70,  84, 26, 26, 0.1, 0,  -4,   0, 0.6,   M_FLAT,  0},
  /* TALK      */ {72,  86, 28, 26, 0,   0,  -4, 0.4,   1,   M_CHOMP, 0},
};
const char* EMO_NAMES[E_COUNT] = {
  "idle", "happy", "excited", "love", "laugh", "curious", "surprised", "shy", "bored",
  "sad", "angry", "sleepy", "asleep", "dizzy", "hungry", "wink", "eating", "yawn", "dot",
  "smug", "scared", "crying", "confused", "focus", "playing", "bathing", "vibing", "listening", "thinking", "talking"
};
const Shape SHAPES[5] = {{1, 1, 1}, {1, 1, 9}, {0.82f, 1.15f, 9}, {1.22f, 0.8f, 1}, {1, 0.95f, 0.45f}};
const char* SHAPE_NAMES[5] = {"rounded", "round", "pill", "wide", "square"};

// ---------------------------------------------------------------- globals
M5Canvas cv(&M5.Display);
Preferences prefs;
WebServer server(80);
int W = 320, H = 240;

uint16_t C_BG, C_EYE, C_WHITE, C_PINK, C_HEART, C_TONGUE, C_TEAR, C_DIM, C_INK, C_PANEL,
         C_TRACK, C_HAT1, C_HAT2, C_UMB, C_WATER, C_FOAM, C_NORI, C_COOKIE, C_CHIP, C_HP, C_HP2, C_SHADE, C_SHINE;
Scene scene = SC_NONE;                 // little shows: bath time, snack time
uint32_t sceneT0 = 0, biteAt = 0;
uint8_t sceneStep = 0, foodKind = 0, bites = 0;
// music: internet radio decoded in its own task, played on speaker channel 1 (Mochi's voice uses channel 0)
const int MUS_BUF = 32 * 1024, MUS_START = MUS_BUF * 3 / 4, MUS_LOW = MUS_BUF / 8, MUS_CODEC = 29192;
void* musBufMem = nullptr;
void* musCodecMem = nullptr;
AudioOutputM5Speaker musOut(&M5.Speaker, 1);
AudioGenerator* musDec = nullptr;
AudioFileSource* musFile = nullptr;
AudioFileSourceBuffer* musBuff = nullptr;
std::atomic<int> musReq{-2};            // -2 nothing new, -1 stop, 0.. play that station
std::atomic<bool> musicOn{false};
std::atomic<bool> musicFailed{false};
std::atomic<int> musicStation{0};
volatile float musicLevel = 0;
float musicBob = 0;
char musTitle[72] = "";
portMUX_TYPE musMux = portMUX_INITIALIZER_UNLOCKED;
uint32_t musicBarAt = 0;
volatile bool micOn = false;                 // voice commands: the microphone has the speaker's wiring right now
uint32_t eyeRGB = 0xFFC94D;
uint8_t shapeIdx = 0;
uint8_t faceStyle = 0;                // 0 kitten, 1 bun, 2 classic

uint8_t volume = 60, brightness = 150;
float hunger = 80, energy = 90, happiness = 80, cleanliness = 90, bond = 20;
uint32_t bornEpoch = 0;

View view = V_FACE;
Emo emo = E_DOT;
uint32_t emoUntil = 0;
bool sleeping = false;
SleepWhy sleepWhy = SW_NONE;

Spring sW, sH, sRT, sRB, sLT, sTL, sY, sBlush, sMouth, sGap;
float lookX = 0, lookY = 0, tLookX = 0, tLookY = 0, tiltX = 0, tiltY = 0;
uint32_t nextLook = 0, nextBlink = 0, nextMicro = 0, lastInteract = 0;
float blink = 0, shake = 0;

// sensors
const uint8_t LTR = 0x23;
const uint32_t I2C_HZ = 400000;
bool ltrOk = false, isNear = false;
int proxNow = 0, proxBase = -1, lightNow = 0, lightBase = -1;
uint32_t lastNearEnd = 0, darkSince = 0, brightSince = 0, lastSensor = 0;

// intro, bubble, message
uint32_t introT0 = 0;
bool introDone = false;
uint32_t briefAt = 0;        // when to say the morning brief
int mornDay = -1;            // the last day Mochi said good morning
float eyeFade = 0;
String bubbleText = "";
uint32_t bubbleUntil = 0;
String msgTitle = "", msgText = "";
bool msgParty = false;

// timer, focus, alarm, reminders
uint32_t mochiTimerEnd = 0;
bool focusOn = false, focusBreak = false;
bool alarmOn = false, alarmRinging = false;
uint8_t alarmH = 7, alarmM = 0;
uint32_t alarmStart = 0, alarmNextRing = 0;
bool waterOn = false, stretchOn = false;
uint32_t lastWater = 0, lastStretch = 0;

const int MAX_TODO = 20, TODO_LEN = 60, MAX_BDAY = 12, MAX_REM = 12;
Todo todos[MAX_TODO];  int todoN = 0;
Bday bdays[MAX_BDAY];  int bdayN = 0;
Reminder rems[MAX_REM]; int remN = 0;

// weather + wifi
bool wifiUp = false, timeSynced = false;
float tempC = -100;
int weatherCode = -1;
uint32_t lastWeather = 0, lastSyncTry = 0;
String ipStr = "";

// menu + games
bool menuArmed = false;
uint32_t menuLastTouch = 0;
int dragSlider = 0;
int rpsMe = -1, rpsMochi = -1, rpsWinsMe = 0, rpsWinsMochi = 0;
uint32_t rpsShowUntil = 0;
int reflexState = 0;
uint32_t reflexAt = 0, reflexMs = 0, reflexBest = 0;
String eightAnswer = "";
uint32_t lastSave = 0;

// taps and holds, detected the same way on every screen
bool tapEv = false, holdEv = false;
int tapX = 0, tapY = 0;
int fingerX = -1, fingerY = -1;      // where the finger is right now (-1 = no touch)
float frameMs = 33;                   // average time per screen update

// ---------------------------------------------------------------- small helpers
uint16_t lerp565(uint16_t a, uint16_t b, float t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return ((int)(ar + (br - ar) * t) << 11) | ((int)(ag + (bg - ag) * t) << 5) | (int)(ab + (bb - ab) * t);
}
uint16_t rgbTo565(uint32_t rgb) {
  return M5.Display.color565((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255);
}
// Time passed since t, measured fresh. Never wraps around if t was stamped a moment
// after this frame started (that wrap-around made Mochi think it had been ignored for weeks).
uint32_t since(uint32_t t) { uint32_t n = millis(); return n >= t ? n - t : 0; }
float clamp100(float v) { return v < 0 ? 0 : (v > 100 ? 100 : v); }
void interact() { lastInteract = millis(); }
void say(const String& t, uint32_t ms) { bubbleText = t; bubbleUntil = millis() + ms; }
String cleanText(String s, int maxLen) {
  s.replace("|", " "); s.replace("\n", " "); s.replace("\r", " ");
  s.trim();
  if ((int)s.length() > maxLen) { int k = maxLen; while (k > 0 && ((uint8_t)s[k] & 0xC0) == 0x80) k--; s = s.substring(0, k); }   // never half a letter
  return s;
}
String pad2(int v) { return v < 10 ? "0" + String(v) : String(v); }

// ---------------------------------------------------------------- dates
long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  long era = (y >= 0 ? y : y - 399) / 400;
  long yoe = y - era * 400;
  long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
void civilFromDays(long z, int& y, int& m, int& d) {
  z += 719468;
  long era = (z >= 0 ? z : z - 146096) / 146097;
  long doe = z - era * 146097;
  long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  long mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp + (mp < 10 ? 3 : -9);
  y = yoe + era * 400 + (m <= 2);
}
Clock nowClock() {
  Clock c = {2026, 1, 1, 12, 0, 0, false};
  if (M5.Rtc.isEnabled()) {
    auto dt = M5.Rtc.getDateTime();
    if (dt.date.year >= 2025 && dt.date.year < 2100) {
      c.y = dt.date.year; c.mo = dt.date.month; c.d = dt.date.date;
      c.h = dt.time.hours; c.mi = dt.time.minutes; c.s = dt.time.seconds; c.ok = true;
    }
  }
  return c;
}
uint32_t nowEpoch() {
  Clock c = nowClock();
  if (!c.ok) return 0;
  return (uint32_t)daysFromCivil(c.y, c.mo, c.d) * 86400UL + c.h * 3600UL + c.mi * 60UL + c.s;
}
bool isNight() { Clock c = nowClock(); return c.h >= 23 || c.h < 6; }

void setRtc(int y, int mo, int d, int h, int mi, int s) {
  m5::rtc_datetime_t dt;
  dt.date.year = y; dt.date.month = mo; dt.date.date = d;
  dt.time.hours = h; dt.time.minutes = mi; dt.time.seconds = s;
  M5.Rtc.setDateTime(dt);
}
void setClockFromUpload() {
  if (!M5.Rtc.isEnabled() || nowClock().ok) return;
  const char* months = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char mon[4] = {0};
  int d = 1, y = 2026, hh = 0, mm = 0, ss = 0;
  sscanf(__DATE__, "%3s %d %d", mon, &d, &y);
  sscanf(__TIME__, "%d:%d:%d", &hh, &mm, &ss);
  const char* p = strstr(months, mon);
  setRtc(y, p ? (p - months) / 3 + 1 : 1, d, hh, mm, ss);
}

// ---------------------------------------------------------------- sound: Mochi's voice
// Mochi talks with recorded voice lines stored in mochi_voice.h (a cute baby voice).
// Little chimes (timer, alarm, birthday tune) are synthesized and can be followed by a voice line.
//   chime segment: f0 -> f1 pitch glide in Hz (0 = silence), ms, wave (1 = soft flute), vib %, amp 0..100
const int SR = 16000;                      // samples per second
const int VMAX = SR * 6;                   // longest sound: 6 seconds
const float CLIP_GAIN = 0.72f;             // voice loudness compared with full scale
int16_t* vbuf[3] = {nullptr, nullptr, nullptr};
int vbi = 0;
Seg vq[96];
int vn = 0;
int clipQ[3];
int clipN = 0;

const int16_t* volatile speakBuf = nullptr;    // the sound playing now, so the mouth can follow it
volatile uint32_t speakAt = 0, speakMs = 0;
volatile size_t speakLen = 0;
volatile int speakFrom = 0;                    // where the voice starts, after any chime

void vClear() { vn = 0; clipN = 0; }
void vRest(uint16_t ms) { if (vn < 96) vq[vn++] = Seg{0, 0, ms, 0, 0, 0}; }
void vClip(int id) { if (id >= 0 && id < SND_COUNT && clipN < 3) clipQ[clipN++] = id; }

int8_t b64val(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}
size_t appendClip(int16_t* b, size_t len, int id) {
  const char* p = CLIPS[id].d;
  uint32_t left = CLIPS[id].n, acc = 0;
  int bits = 0;
  while (*p && left && (int)len < VMAX) {
    int8_t v = b64val(*p++);
    if (v < 0) continue;
    acc = (acc << 6) | (uint32_t)v; bits += 6;
    if (bits >= 8) { bits -= 8; b[len++] = (int16_t)(ULAW[(acc >> bits) & 0xFF] * CLIP_GAIN); left--; }
  }
  return len;
}

void vPlay() {
  if (volume == 0 || micOn || (vn == 0 && clipN == 0)) return;
  if (!vbuf[0]) for (int i = 0; i < 3; i++) vbuf[i] = (int16_t*)ps_malloc(VMAX * sizeof(int16_t));
  if (!vbuf[0]) return;
  int16_t* b = vbuf[vbi];
  vbi = (vbi + 1) % 3;
  size_t len = 0;
  float ph = 0;
  for (int i = 0; i < vn; i++) {
    const Seg& g = vq[i];
    int ns = g.ms * SR / 1000;
    float att = 0.012f * SR, rel = 0.022f * SR;
    for (int k = 0; k < ns && (int)len < VMAX; k++) {
      if (g.f0 == 0) { b[len++] = 0; continue; }
      float u = (float)k / ns;
      float f = g.f0 + (g.f1 - (float)g.f0) * u;
      if (g.vib) f *= 1.0f + g.vib / 100.0f * sinf(6.2832f * 7.0f * k / SR);
      ph += f / SR;
      ph -= floorf(ph);
      float v = 0.75f * sinf(6.2832f * ph) + 0.25f * sinf(12.566f * ph);   // soft flute
      float env = min(1.0f, min(k / att, (ns - k) / rel));
      b[len++] = (int16_t)(v * env * g.amp / 100.0f * 9000);
    }
  }
  size_t voiceFrom = clipN ? len : len + 1;
  for (int c = 0; c < clipN; c++) {
    if (c > 0 || vn > 0) for (int k = 0; k < SR / 12 && (int)len < VMAX; k++) b[len++] = 0;   // tiny pause
    len = appendClip(b, len, clipQ[c]);
  }
  if (len) {
    M5.Speaker.playRaw(b, len, SR, false, 1, 0, true);
    speakBuf = b; speakLen = len; speakFrom = (int)voiceFrom; speakMs = len * 1000 / SR; speakAt = millis();
  }
}

// say one voice line (a second one can follow, e.g. a yawn then "oh, hi!")
void talk(int id, int then) { vClear(); vClip(id); vClip(then); vPlay(); }

// little melodies (chimes, alarm, birthday song), optionally followed by a voice line
void play(const Note* n, int len, bool interrupt) {
  (void)interrupt;
  vClear();
  for (int i = 0; i < len && vn < 96; i++)
    vq[vn++] = n[i].f ? Seg{n[i].f, n[i].f, n[i].ms, 1, 2, 70} : Seg{0, 0, n[i].ms, 0, 0, 0};
  vPlay();
}
void playThen(const Note* n, int len, int id) {
  vClear();
  for (int i = 0; i < len && vn < 96; i++)
    vq[vn++] = n[i].f ? Seg{n[i].f, n[i].f, n[i].ms, 1, 2, 70} : Seg{0, 0, n[i].ms, 0, 0, 0};
  vClip(id);
  vPlay();
}
#define PLAY(a) play(a, sizeof(a) / sizeof(a[0]))
#define CHIME_THEN(a, id) playThen(a, sizeof(a) / sizeof(a[0]), id)
void soundTick(uint32_t now) { (void)now; }

const Note S_CLEAN[]   = {{1047, 50}, {1319, 50}, {1568, 50}, {0, 40}, {1568, 50}, {2093, 90}};
const Note S_BLIP[]    = {{988, 50}};
const Note S_DONE[]    = {{784, 60}, {988, 60}, {1319, 120}};
const Note S_ALARM[]   = {{1047, 120}, {0, 60}, {1047, 120}, {0, 60}, {1319, 220}};
const Note S_REMIND[]  = {{880, 80}, {0, 40}, {1175, 120}};
const Note S_MSG[]     = {{1175, 60}, {0, 30}, {1568, 60}, {0, 30}, {2093, 100}};
const Note S_WIN[]     = {{523, 80}, {659, 80}, {784, 80}, {1047, 200}};
const Note S_LOSE[]    = {{523, 150}, {466, 150}, {415, 150}, {392, 300}};
const Note S_GO[]      = {{1319, 90}};
const Note S_BDAY[]    = {{392, 180}, {392, 90}, {440, 260}, {392, 260}, {523, 260}, {494, 480}, {0, 160},
                          {392, 180}, {392, 90}, {440, 260}, {392, 260}, {587, 260}, {523, 480}};

// stroking: mostly a happy hum, sometimes "mmm, that's nice"
void purr() { talk(random(0, 3) ? SND_HUM : SND_NICE); }
void boop() { talk(random(0, 3) ? SND_BOOP : SND_HEE); }

void emoVoice(Emo e) {
  switch (e) {
    case E_HAPPY: talk(SND_HAPPY); break;
    case E_EXCITED: talk(SND_EXCITED); break;
    case E_LOVE: talk(SND_LOVE); break;
    case E_LAUGH: case E_PLAYALONE: talk(SND_GIGGLE); break;
    case E_CURIOUS: talk(SND_HMM); break;
    case E_SURPRISED: talk(SND_OH); break;
    case E_SHY: talk(SND_EEP); break;
    case E_BORED: case E_SLEEPY: case E_YAWN: talk(SND_YAWN); break;
    case E_SAD: talk(SND_AWW); break;
    case E_CRYING: talk(SND_WAAH); break;
    case E_ANGRY: talk(SND_HMPH); break;
    case E_DIZZY: talk(SND_DIZZY); break;
    case E_HUNGRY: talk(SND_HUNGRY); break;
    case E_WINK: talk(SND_TEEHEE); break;
    case E_EAT: talk(SND_NOM); break;
    case E_SMUG: talk(SND_HEHHEH); break;
    case E_SCARED: talk(SND_EEK); break;
    case E_CONFUSED: talk(SND_HUH); break;
    case E_BATH: talk(SND_AHH); break;
    case E_VIBE: talk(SND_LALA); break;
    case E_LISTEN: talk(SND_LISTEN); break;
    case E_THINK: talk(random(0, 2) ? SND_THINK : SND_GOODQ); break;
    default: break;
  }
}

// ---------------------------------------------------------------- springs + mood
void springTo(Spring& s, float target, float k, float damp) {
  s.v = (s.v + (target - s.x) * k) * damp;
  s.x += s.v;
}
void springSnap(Spring& s, float v) { s.x = v; s.v = 0; }

void setEmo(Emo e, uint32_t ms) {
  bool changed = (e != emo);
  emo = e;
  emoUntil = ms ? millis() + ms : 0;
  if (changed) { sW.v -= 4; sH.v += 6; }
}
void goFace() { view = V_FACE; interact(); }

// ---------------------------------------------------------------- save / load
String packTodos() {
  String s;
  for (int i = 0; i < todoN; i++) {
    Todo& t = todos[i];
    s += String(t.done ? "1" : "0") + "|" + t.text;
    if (t.day) s += "|" + String((unsigned long)t.day) + "|" + String(t.h * 60 + t.m) + "|" + String(t.ring);
    s += "\n";
  }
  return s;
}
String packBdays() { String s; for (int i = 0; i < bdayN; i++) s += bdays[i].name + "|" + String(bdays[i].m) + "|" + String(bdays[i].d) + "\n"; return s; }
String packRems()  { String s; for (int i = 0; i < remN; i++) s += String(rems[i].h) + "|" + String(rems[i].m) + "|" + rems[i].text + (rems[i].day ? "|" + String((unsigned long)rems[i].day) + (rems[i].ring ? "|1" : "") : String("")) + "\n"; return s; }

void unpackLists() {
  String s = prefs.getString("todo", "");
  todoN = 0;
  int start = 0;
  while (start < (int)s.length() && todoN < MAX_TODO) {
    int nl = s.indexOf('\n', start); if (nl < 0) nl = s.length();
    String line = s.substring(start, nl); start = nl + 1;
    int bar = line.indexOf('|'); if (bar < 0) continue;
    todos[todoN].done = line.substring(0, bar) == "1";
    int b2 = line.indexOf('|', bar + 1), b3 = b2 < 0 ? -1 : line.indexOf('|', b2 + 1), b4 = b3 < 0 ? -1 : line.indexOf('|', b3 + 1);
    Todo& t = todos[todoN];
    t.text = b2 < 0 ? line.substring(bar + 1) : line.substring(bar + 1, b2);
    t.day = 0; t.h = t.m = t.ring = 0;
    if (b4 > 0) { int at = line.substring(b3 + 1, b4).toInt(); t.day = (uint32_t)line.substring(b2 + 1, b3).toInt(); t.h = at / 60 % 24; t.m = at % 60; t.ring = line.substring(b4 + 1).toInt() & 3; }
    todoN++;
  }
  s = prefs.getString("bday", "");
  bdayN = 0; start = 0;
  while (start < (int)s.length() && bdayN < MAX_BDAY) {
    int nl = s.indexOf('\n', start); if (nl < 0) nl = s.length();
    String line = s.substring(start, nl); start = nl + 1;
    int b1 = line.indexOf('|'), b2 = line.indexOf('|', b1 + 1); if (b1 < 0 || b2 < 0) continue;
    bdays[bdayN].name = line.substring(0, b1);
    bdays[bdayN].m = line.substring(b1 + 1, b2).toInt();
    bdays[bdayN].d = line.substring(b2 + 1).toInt();
    bdayN++;
  }
  s = prefs.getString("rem", "");
  remN = 0; start = 0;
  while (start < (int)s.length() && remN < MAX_REM) {
    int nl = s.indexOf('\n', start); if (nl < 0) nl = s.length();
    String line = s.substring(start, nl); start = nl + 1;
    int b1 = line.indexOf('|'), b2 = line.indexOf('|', b1 + 1); if (b1 < 0 || b2 < 0) continue;
    rems[remN].h = line.substring(0, b1).toInt();
    rems[remN].m = line.substring(b1 + 1, b2).toInt();
    int b3 = line.indexOf('|', b2 + 1);
    rems[remN].text = b3 < 0 ? line.substring(b2 + 1) : line.substring(b2 + 1, b3);
    rems[remN].day = b3 < 0 ? 0 : (uint32_t)line.substring(b3 + 1).toInt();
    rems[remN].ring = b3 > 0 && line.indexOf('|', b3 + 1) > 0;
    remN++;
  }
}

void saveState() {
  prefs.putFloat("hu", hunger);  prefs.putFloat("en", energy);
  prefs.putFloat("ha", happiness); prefs.putFloat("cl", cleanliness);
  prefs.putFloat("bo", bond);
  prefs.putUChar("vol", volume); prefs.putUChar("bri", brightness);
  prefs.putUInt("col", eyeRGB);  prefs.putUChar("shp", shapeIdx); prefs.putUChar("face", faceStyle);
  prefs.putBool("alOn", alarmOn); prefs.putUChar("alH", alarmH); prefs.putUChar("alM", alarmM);
  prefs.putBool("wat", waterOn); prefs.putBool("str", stretchOn);
  uint32_t ep = nowEpoch();
  if (ep) prefs.putUInt("seen", ep);
  lastSave = millis();
}
void saveLists() {
  prefs.putString("todo", packTodos());
  prefs.putString("bday", packBdays());
  prefs.putString("rem", packRems());
}

void loadState() {
  hunger = prefs.getFloat("hu", 80);   energy = prefs.getFloat("en", 90);
  happiness = prefs.getFloat("ha", 80); cleanliness = prefs.getFloat("cl", 90);
  bond = prefs.getFloat("bo", 20);
  volume = prefs.getUChar("vol", 60);  brightness = prefs.getUChar("bri", 150);
  if (prefs.getUChar("ver", 1) < 2) { volume = 60; prefs.putUChar("ver", 2); }   // quieter than v1
  eyeRGB = prefs.getUInt("col", 0xFFC94D); shapeIdx = prefs.getUChar("shp", 0) % 5;
  faceStyle = prefs.getUChar("face", 0) % 3;
  alarmOn = prefs.getBool("alOn", false); alarmH = prefs.getUChar("alH", 7); alarmM = prefs.getUChar("alM", 0);
  waterOn = prefs.getBool("wat", false); stretchOn = prefs.getBool("str", false);
  bornEpoch = prefs.getUInt("born", 0);
  unpackLists();

  uint32_t seen = prefs.getUInt("seen", 0), now = nowEpoch();
  if (!bornEpoch && now) { bornEpoch = now; prefs.putUInt("born", bornEpoch); }
  if (seen && now > seen) {
    float s = min((float)(now - seen), 3.0f * 86400.0f);
    hunger      = clamp100(hunger - s * 0.00347f);
    happiness   = clamp100(happiness - s * 0.00463f);
    cleanliness = clamp100(cleanliness - s * 0.00116f);
    energy      = clamp100(energy + s * 0.004f);
    bond        = clamp100(bond - s / 86400.0f * 2.0f);
  }
}

// ---------------------------------------------------------------- sensors
void ltrInit() {
  ltrOk = M5.In_I2C.writeRegister8(LTR, 0x80, 0x19, I2C_HZ);
  M5.In_I2C.writeRegister8(LTR, 0x82, 0x7F, I2C_HZ);
  M5.In_I2C.writeRegister8(LTR, 0x83, 0x0A, I2C_HZ);
  ltrOk = M5.In_I2C.writeRegister8(LTR, 0x81, 0x03, I2C_HZ) && ltrOk;
}
int ltrProx() {
  uint8_t b[2] = {0, 0};
  if (!M5.In_I2C.readRegister(LTR, 0x8D, b, 2, I2C_HZ)) return -1;
  return ((b[1] & 0x07) << 8) | b[0];
}
int ltrLight() {
  uint8_t b[4] = {0, 0, 0, 0};
  if (!M5.In_I2C.readRegister(LTR, 0x88, b, 4, I2C_HZ)) return -1;
  return (b[3] << 8) | b[2];
}

// ---------------------------------------------------------------- sleep
void goSleep(SleepWhy why) {
  musicStop();
  sleeping = true; sleepWhy = why;
  if (view == V_CLOCK) view = V_FACE;
  setEmo(E_SLEEP, 0);
  talk(SND_NIGHT);
}
void wake() {
  sleeping = false; sleepWhy = SW_NONE;
  setEmo(E_YAWN, 1500); talk(SND_YAWN, SND_OHHI);
  interact();
}

Emo baseEmo() {
  if (sleeping) return E_SLEEP;
  if (musicOn) return (millis() / 4000) % 3 == 2 ? E_VIBE : E_HAPPY;   // grooving with eyes closed now and then
  if (mochiTimerEnd && focusOn && !focusBreak) return E_FOCUS;
  int batt = M5.Power.getBatteryLevel();
  if (batt >= 0 && batt < 12 && !M5.Power.isCharging()) return E_SLEEPY;
  if (hunger < 25) return E_HUNGRY;
  if (energy < 20) return E_SLEEPY;
  if (happiness < 25) return E_SAD;
  if (millis() - lastInteract > 120000) return E_BORED;
  return E_IDLE;
}

// ---------------------------------------------------------------- events
void showMessage(const String& title, const String& text, bool party, const Note* snd, int sndLen, int clip) {
  msgTitle = title; msgText = text; msgParty = party;
  if (sleeping) { sleeping = false; sleepWhy = SW_NONE; }
  view = V_MSG;
  setEmo(E_EXCITED, 2500);
  playThen(snd, sndLen, clip);   // chime, then Mochi says what it is
}
void startTimer(int minutes, bool focus) {
  mochiTimerEnd = millis() + (uint32_t)minutes * 60000UL;
  focusOn = focus; focusBreak = false;
  goFace();
  setEmo(focus ? E_FOCUS : E_HAPPY, 1200);
  PLAY(S_BLIP);
  say(focus ? String("focus time!") : String(String(minutes) + " min timer"), 1800);
}
void timerDone() {
  musicStop();
  if (focusOn && !focusBreak) {
    focusBreak = true;
    mochiTimerEnd = millis() + 5UL * 60000UL;
    showMessage("focus", "Great work! Take a 5 minute break.", false, S_WIN, 4, SND_FOCUSDONE);
    happiness = clamp100(happiness + 5);
  } else if (focusOn && focusBreak) {
    mochiTimerEnd = 0; focusOn = false; focusBreak = false;
    showMessage("focus", "Break is over. Ready for another round?", false, S_REMIND, 3, SND_BREAKOVER);
  } else {
    mochiTimerEnd = 0;
    showMessage("timer", "Time's up!", false, S_ALARM, 5, SND_TIMEUP);
  }
}
String alarmText;                                      // what the alarm is for ("" = the daily wake-up alarm)
void speakSoon(const String& line);
void startAlarm(const String& what = "") {
  listenCancel();                                        // the speaker is needed now
  musicStop();
  alarmText = what;
  alarmRinging = true; alarmStart = millis(); alarmNextRing = 0;
  if (sleeping) { sleeping = false; sleepWhy = SW_NONE; }
  view = V_FACE;
}
void stopAlarm() {
  alarmRinging = false;
  M5.Speaker.setVolume(volume);
  setEmo(E_HAPPY, 2000);
  if (alarmText.length()) {                              // an alarm you set for something
    String t = alarmText; alarmText = "";
    say(t, 6000);
    if (t != "alarm") speakSoon("[excited] It's time! " + t + "!");
    interact();
    return;
  }
  mornDay = nowClock().d; say("good morning!", 2500);
  if (nowClock().h < 12) briefAt = millis() + 2500;
  interact();
}
void feed() { hunger = clamp100(hunger + 35); happiness = clamp100(happiness + 5); bond = clamp100(bond + 1); goFace(); startScene(SC_EAT); }
void wash() { cleanliness = 100; happiness = clamp100(happiness + 5); bond = clamp100(bond + 1); goFace(); startScene(SC_BATH); }

// ---------------------------------------------------------------- birthdays
bool isBirthdayToday(String* who) {
  Clock c = nowClock();
  if (!c.ok) return false;
  for (int i = 0; i < bdayN; i++)
    if (bdays[i].m == c.mo && bdays[i].d == c.d) { if (who) *who = bdays[i].name; return true; }
  if (bornEpoch) {
    int by, bm, bd; civilFromDays(bornEpoch / 86400, by, bm, bd);
    if (bm == c.mo && bd == c.d && by != c.y) { if (who) *who = "Mochi"; return true; }
  }
  return false;
}
void celebrateIfBirthday() {
  Clock c = nowClock();
  String who;
  if (!c.ok || !isBirthdayToday(&who)) return;
  int key = c.y * 1000 + c.mo * 40 + c.d;
  if (prefs.getInt("cel", 0) == key) return;
  prefs.putInt("cel", key);
  String text = (who == "Mochi") ? "It's my birthday today!" : "Today is " + who + "'s birthday!";
  showMessage("birthday", text, true, S_BDAY, sizeof(S_BDAY) / sizeof(S_BDAY[0]), SND_BDAY);
}

// ---------------------------------------------------------------- per-minute checks
void speakSoon(const String& line);
void remDel(int i);
uint32_t dayKey(int y, int m, int d);
String clock12(int h, int m);
extern String ownerName;
int dueNow(uint32_t day, int at, const Clock& c) {      // 1 now, -1 the time has gone by, 0 not yet
  uint32_t today = dayKey(c.y, c.mo, c.d);
  int now = c.h * 60 + c.mi;
  if (at == now && (day <= 1 || day == today)) return 1;
  return day > 1 && (day < today || (day == today && at < now)) ? -1 : 0;
}
void remindersDue(const Clock& c) {
  String now = "", late = "", ring = "";
  bool changed = false;
  auto add = [](String& s, const String& t) { s += (s.length() ? ", and " : "") + t; };
  for (int i = 0; i < remN;) {
    Reminder r = rems[i];
    int d = dueNow(r.day, r.h * 60 + r.m, c);
    if (d > 0) add(r.ring ? ring : now, r.text);
    else if (d < 0) add(late, r.text + " (" + clock12(r.h, r.m) + ")");       // Mochi was off or busy then
    if ((d > 0 && r.day != 1) || d < 0) { remDel(i); changed = true; } else i++;
  }
  for (int i = 0; i < todoN; i++) {                      // to-dos with a time stay on the list
    Todo& t = todos[i];
    if (!t.day || (t.ring & 2)) continue;
    int d = dueNow(t.day, t.h * 60 + t.m, c);
    if (!d) continue;
    if (t.day == 1) { t.done = false; changed = true; }  // an everyday to-do starts fresh
    if (!t.done) { if (d > 0) add(t.ring & 1 ? ring : now, t.text); else add(late, t.text + " (" + clock12(t.h, t.m) + ")"); }
    if (t.day != 1) { t.ring |= 2; changed = true; }
  }
  if (changed) saveLists();
  if (ring.length()) { if (now.length()) add(ring, now); startAlarm(ring); return; }
  if (!now.length() && !late.length()) return;
  String all = now + (now.length() && late.length() ? ". And earlier: " : "") + late;
  showMessage(now.length() ? "reminder" : "you missed this one", all, false, S_REMIND, 3, SND_REMIND);
  if (now.length()) speakSoon("[excited] Psst" + (ownerName.length() ? ", " + ownerName : String("")) + "! You asked me to remind you... " + now + "!");
}

void minuteChecks(const Clock& c) {
  remindersDue(c);
  if (alarmOn && c.h == alarmH && c.mi == alarmM && !alarmRinging) startAlarm();

  bool day = c.h >= 9 && c.h < 21;
  if (waterOn && day && millis() - lastWater > 90UL * 60000UL) {
    lastWater = millis();
    showMessage("reminder", "Time to drink some water!", false, S_REMIND, 3, SND_WATER);
  }
  if (stretchOn && day && millis() - lastStretch > 120UL * 60000UL) {
    lastStretch = millis();
    showMessage("reminder", "Stand up and stretch a little!", false, S_REMIND, 3, SND_STRETCH);
  }
  if (c.h == 10 && c.mi == 0) {
    int y, m, d; civilFromDays(daysFromCivil(c.y, c.mo, c.d) + 1, y, m, d);
    for (int i = 0; i < bdayN; i++)
      if (bdays[i].m == m && bdays[i].d == d) say("tomorrow: " + bdays[i].name + "'s birthday!", 9000);
  }
  if (c.h >= 9) celebrateIfBirthday();
}

// ---------------------------------------------------------------- wifi, time, weather
//  How Mochi gets online:
//    1. it tries the Wi-Fi it remembers (or WIFI_NAME above, if you typed one in)
//    2. if there is none, or it can't reach it, Mochi opens its own little Wi-Fi called
//       "Mochi-setup". Join it on your phone (scan the code on Mochi's screen), a page opens,
//       you pick your home Wi-Fi and type its password there. Mochi remembers it.
//    3. once online, menu > Phone app shows a code to scan that opens the phone app.
enum NetState { NS_OFF, NS_JOINING, NS_UP, NS_SETUP, NS_TRYNEW };
NetState netState = NS_OFF;
uint32_t netSince = 0, apOffAt = 0, lastSavedTry = 0, lastNetLog = 0, keyAutoAt = 0;
bool apOn = false, changingWifi = false, hadSaved = false, scanBusy = false;
volatile uint8_t lastReason = 0;
String apName = "Mochi-setup", apPass = "";
String joinSsid = "", netWhy = "", scanJson = "[]";
uint32_t lastScan = 0;
wifi_config_t prevCfg;
bool prevOk = false;
DNSServer dns;

void startSetup();
void setupServer();
void netUp();

String savedSsid() {
  wifi_config_t c;
  if (esp_wifi_get_config(WIFI_IF_STA, &c) != ESP_OK) return "";
  char s[33]; memcpy(s, c.sta.ssid, 32); s[32] = 0;
  return String(s);
}

String reasonWords(uint8_t r) {
  switch (r) {
    case 201: case 210: case 211: case 212: return "can't find that Wi-Fi (Mochi only sees 2.4 GHz)";
    case 202: case 15: case 204: case 2: case 14: return "wrong password?";
    case 0: return "no answer from the Wi-Fi";
    default: return "couldn't connect (code " + String(r) + ")";
  }
}
bool reasonFinal(uint8_t r) { return r == 202 || r == 15 || r == 204 || r == 14 || r == 201 || r == 210 || r == 211; }

void startScan() {
  if (scanBusy || (lastScan && since(lastScan) < 8000)) return;
  if (netState == NS_JOINING || netState == NS_TRYNEW) return;   // the radio is busy joining
  if (WiFi.scanNetworks(true, false) == WIFI_SCAN_FAILED) return;
  scanBusy = true; lastScan = millis();
}
void scanTick() {
  if (!scanBusy) return;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  scanBusy = false;
  if (n < 0) return;
  String names[24]; int rssi[24]; bool lock[24]; int k = 0;
  for (int i = 0; i < n && k < 24; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    int j = 0; while (j < k && names[j] != s) j++;
    if (j < k) { if (WiFi.RSSI(i) > rssi[j]) rssi[j] = WiFi.RSSI(i); continue; }
    names[k] = s; rssi[k] = WiFi.RSSI(i); lock[k] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN; k++;
  }
  WiFi.scanDelete();
  for (int a = 0; a < k; a++) for (int b = a + 1; b < k; b++) if (rssi[b] > rssi[a]) {
    String s = names[a]; names[a] = names[b]; names[b] = s;
    int r = rssi[a]; rssi[a] = rssi[b]; rssi[b] = r;
    bool l = lock[a]; lock[a] = lock[b]; lock[b] = l;
  }
  String j = "[";
  for (int i = 0; i < k; i++) j += String(i ? "," : "") + "{\"s\":\"" + jsonEsc(names[i]) + "\",\"r\":" + String(rssi[i]) + ",\"l\":" + (lock[i] ? "1" : "0") + "}";
  scanJson = j + "]";
  Serial.printf("[wifi] scan found %d networks\n", k);
}

void apStart() {
  if (apOn) return;
  WiFi.softAP(apName.c_str(), apPass.c_str());
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", WiFi.softAPIP());                 // every web address leads to the setup page
  apOn = true;
  Serial.printf("[wifi] hotspot on: %s  (setup page: http://%s)\n", apName.c_str(), WiFi.softAPIP().toString().c_str());
}
void apStop() {
  if (!apOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  apOn = false; changingWifi = false;
  Serial.println("[wifi] hotspot off");
}

void wifiStart() {
  uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_WIFI_STA);
  char p[16]; snprintf(p, sizeof(p), "mochi%04u", (unsigned)(((mac[4] << 8) | mac[5]) % 10000));
  apPass = p;
  WiFi.setHostname("mochi");
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) lastReason = info.wifi_sta_disconnected.reason;
  });
  WiFi.mode(WIFI_STA);
  setupServer();                                       // the phone pages answer on home Wi-Fi and on Mochi's hotspot
  if (strlen(WIFI_NAME)) { WiFi.begin(WIFI_NAME, WIFI_PASS); joinSsid = WIFI_NAME; }
  else {
    joinSsid = savedSsid();
    if (joinSsid.length()) WiFi.begin();                // the Wi-Fi Mochi remembers from before
  }
  hadSaved = joinSsid.length() > 0;
  Serial.printf("[wifi] remembered network: %s\n", hadSaved ? joinSsid.c_str() : "(none)");
  if (hadSaved) { netState = NS_JOINING; netSince = millis(); }
  else startSetup();                                   // nothing to join yet: open Mochi's own Wi-Fi for setup
}

void startSetup() {
  apStart();
  netWhy = "";
  if (netState == NS_UP) { changingWifi = true; apOffAt = millis() + 600000; }   // keep the current Wi-Fi until a new one works
  else {
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false, false);                     // stop hunting so the hotspot stays steady (the remembered Wi-Fi is kept)
    netState = NS_SETUP; netSince = millis(); lastSavedTry = millis();
  }
  lastScan = 0; startScan();
}

// called from the setup page: check what was typed, then try it a moment later (after the page gets its answer)
String pendSsid = "", pendPass = "";
uint32_t pendAt = 0;
String joinCheck(const String& s, const String& p) {
  if (!s.length() || s.length() > 32) return "Type the Wi-Fi name.";
  if (p.length() > 63) return "That password is too long.";
  if (p.length() && p.length() < 8) return "Wi-Fi passwords are at least 8 characters.";
  return "";
}
void joinLater(const String& s, const String& p) { pendSsid = s; pendPass = p; pendAt = millis() + 400; joinSsid = s; netWhy = ""; }
void joinNow() {                                       // try the new network; it is remembered only if it works
  String s = pendSsid, p = pendPass;
  pendSsid = ""; pendPass = ""; pendAt = 0;
  apStart();                                           // keep a way back in, in case this one fails
  prevOk = esp_wifi_get_config(WIFI_IF_STA, &prevCfg) == ESP_OK && prevCfg.sta.ssid[0];
  if (scanBusy) { WiFi.scanDelete(); scanBusy = false; }
  joinSsid = s; netWhy = ""; lastReason = 0;
  wifiUp = false;
  WiFi.setAutoReconnect(true);
  WiFi.begin(s.c_str(), p.length() ? p.c_str() : nullptr);
  p = "";
  netState = NS_TRYNEW; netSince = millis();
  Serial.printf("[wifi] trying new network: %s\n", s.c_str());
}

void netUp() {
  netState = NS_UP; wifiUp = true; netWhy = "";
  ipStr = WiFi.localIP().toString();
  joinSsid = WiFi.SSID();
  hadSaved = true;
  static bool mdnsOn = false;
  if (!mdnsOn) { mdnsOn = MDNS.begin("mochi"); if (mdnsOn) MDNS.addService("http", "tcp", 80); }
  configTzTime(TIMEZONE, "pool.ntp.org", "time.google.com");
  lastSyncTry = 0; lastWeather = 0;
  keyAutoAt = millis() + 20000;                        // check the AI keys a little after getting online
  if (apOn) { changingWifi = false; apOffAt = millis() + 120000; }   // a little longer, so the setup page can show the new address
  Serial.printf("[wifi] online on %s. Phone app: http://%s  (or http://mochi.local)\n", joinSsid.c_str(), ipStr.c_str());
}

void netTick(uint32_t now) {
  bool up = WiFi.status() == WL_CONNECTED;
  if (apOn) dns.processNextRequest();
  scanTick();
  if (pendAt && (int32_t)(now - pendAt) > 0) { joinNow(); now = millis(); }   // fresh time: joinNow just set netSince
  switch (netState) {
    case NS_JOINING:
      if (up) netUp();
      else if (now - netSince > 25000) {
        Serial.printf("[wifi] could not reach %s: %s\n", joinSsid.c_str(), reasonWords(lastReason).c_str());
        startSetup();
        netWhy = "can't reach " + joinSsid;
      }
      break;
    case NS_TRYNEW:
      if (up) {
        netUp();
        if (view == V_PHONE || view == V_FACE) { setEmo(E_EXCITED, 2500); talk(SND_EXCITED); }
      } else if ((lastReason && reasonFinal(lastReason) && now - netSince > 6000) || now - netSince > 20000) {
        netWhy = reasonWords(lastReason);
        Serial.printf("[wifi] could not join %s: %s\n", joinSsid.c_str(), netWhy.c_str());
        WiFi.setAutoReconnect(false);
        WiFi.disconnect(false, false);
        if (prevOk) esp_wifi_set_config(WIFI_IF_STA, &prevCfg);   // forget the wrong one, keep the old one
        hadSaved = prevOk;
        netState = NS_SETUP; netSince = now; lastSavedTry = now; changingWifi = false;
        if (view == V_PHONE) { setEmo(E_SAD, 2000); talk(SND_AWW); }
      }
      break;
    case NS_SETUP:
      if (up) netUp();
      else if (hadSaved && WiFi.softAPgetStationNum() == 0 && now - lastSavedTry > 90000) {
        lastSavedTry = now;                            // nobody is setting me up: quietly try the remembered Wi-Fi again
        joinSsid = savedSsid();
        if (joinSsid.length()) { WiFi.setAutoReconnect(true); WiFi.begin(); netState = NS_JOINING; netSince = now; }
      }
      break;
    case NS_UP:
      if (!up) {
        wifiUp = false;
        if (changingWifi) { netState = NS_SETUP; netSince = now; changingWifi = false; }
        else { netState = NS_JOINING; netSince = now; }  // the Wi-Fi blinked: the cube tries again by itself
        Serial.printf("[wifi] lost Wi-Fi: %s\n", reasonWords(lastReason).c_str());
      } else if (apOn && apOffAt && (int32_t)(now - apOffAt) > 0 && (WiFi.softAPgetStationNum() == 0 || (int32_t)(now - apOffAt) > 180000)) {
        apStop();
      }
      break;
    default: break;
  }
  wifiUp = netState == NS_UP;
  if (since(lastNetLog) > 30000) {
    lastNetLog = now;
    if (netState != NS_UP) Serial.printf("[wifi] state %d, hotspot %s, phones on hotspot %d, last reason %d\n",
                                         (int)netState, apOn ? "on" : "off", apOn ? WiFi.softAPgetStationNum() : 0, (int)lastReason);
  }
}

// ---------------------------------------------------------------- AI keys (typed on the phone, kept on the cube)
//  Groq (voice to text, chat) and Gemini (camera). Paste them on the setup page (menu > Phone app,
//  then "Wi-Fi and AI keys"), or put them in secrets.h. The phone pages only ever see the last 4 characters.
enum KeyId { K_GROQ, K_GEMINI, K_COUNT };
const char* const KEY_PREF[K_COUNT] = {"kgroq", "kgem"};
const char* const KEY_CODE[K_COUNT] = {GROQ_API_KEY, GEMINI_API_KEY};
const char* const KEY_NAME[K_COUNT] = {"groq", "gemini"};
String keyVal[K_COUNT];
bool keyPhone[K_COUNT] = {false, false};      // typed on the phone (true) or from secrets.h
volatile int8_t keyOk[K_COUNT] = {0, 0};      // 0 not checked, 1 works, -1 rejected, -2 couldn't reach, -3 checking
volatile bool keyBusy = false;

void loadKeys() {
  for (int i = 0; i < K_COUNT; i++) {
    keyVal[i] = prefs.getString(KEY_PREF[i], "");
    keyPhone[i] = keyVal[i].length() > 0;
    if (!keyPhone[i]) keyVal[i] = KEY_CODE[i];
    keyOk[i] = 0;
  }
}
String groqKey() { return keyVal[K_GROQ]; }        // for the AI features
String geminiKey() { return keyVal[K_GEMINI]; }

String keyCheckText(const String& k) {             // what's wrong with a pasted key, or ""
  if (k.length() < 20) return "That key looks too short.";
  if (k.length() > 200) return "That key looks too long.";
  for (unsigned i = 0; i < k.length(); i++) if (k[i] <= ' ' || k[i] == '"') return "That key has a space or quote in it.";
  return "";
}
void setKey(int i, const String& k) {
  prefs.putString(KEY_PREF[i], k);
  keyVal[i] = k; keyPhone[i] = true; keyOk[i] = 0;
  Serial.printf("[keys] %s key saved (ends in %s)\n", KEY_NAME[i], k.substring(k.length() - 4).c_str());
}
void clearKey(int i) {
  prefs.remove(KEY_PREF[i]);
  keyVal[i] = KEY_CODE[i]; keyPhone[i] = false; keyOk[i] = 0;
  Serial.printf("[keys] %s key removed\n", KEY_NAME[i]);
}

int8_t checkOneKey(int i) {                         // asks the service if the key works (a list call, costs nothing)
  NetworkClientSecure c;
  c.useBuiltinCACertBundle();                      // real certificate check, so the key only ever goes to the real service
  HTTPClient h;
  h.setTimeout(10000);
  String url = i == K_GROQ ? "https://api.groq.com/openai/v1/models" : "https://generativelanguage.googleapis.com/v1beta/models?pageSize=1";
  if (!h.begin(c, url)) return -2;
  if (i == K_GROQ) h.addHeader("Authorization", "Bearer " + keyVal[i]);
  else h.addHeader("x-goog-api-key", keyVal[i]);
  int code = h.GET();
  h.end();
  Serial.printf("[keys] %s check: HTTP %d\n", KEY_NAME[i], code);
  if (code == 200) return 1;
  if (code == 400 || code == 401 || code == 403) return -1;
  return -2;
}
void keyCheckTask(void*) {
  for (int i = 0; i < K_COUNT; i++) keyOk[i] = keyVal[i].length() ? -3 : 0;
  for (int i = 0; i < K_COUNT; i++) if (keyVal[i].length()) keyOk[i] = checkOneKey(i);
  Serial.printf("[keys] checked (free memory %u KB)\n", (unsigned)(ESP.getFreeHeap() / 1024));
  keyBusy = false;
  vTaskDelete(NULL);
}
void startKeyCheck() {
  if (keyBusy || !wifiUp || (!keyVal[K_GROQ].length() && !keyVal[K_GEMINI].length())) return;
  keyBusy = true;
  if (xTaskCreatePinnedToCore(keyCheckTask, "keys", 12288, nullptr, 1, nullptr, 0) != pdPASS) {
    keyBusy = false;
    for (int i = 0; i < K_COUNT; i++) if (keyVal[i].length()) keyOk[i] = -2;
  }
}
String keyInfo(int i) {
  const String& k = keyVal[i];
  String end = k.length() >= 4 ? k.substring(k.length() - 4) : String("");
  return String("{\"set\":") + (k.length() ? "1" : "0") + ",\"end\":\"" + jsonEsc(end) + "\",\"src\":\"" +
         (k.length() ? (keyPhone[i] ? "phone" : "code") : "") + "\",\"ok\":" + String((int)keyOk[i]) + "}";
}
String keysJson(const String& err = "") {
  return String("{\"groq\":") + keyInfo(K_GROQ) + ",\"gemini\":" + keyInfo(K_GEMINI) + ",\"busy\":" + (keyBusy ? "1" : "0") +
         ",\"online\":" + (wifiUp ? "1" : "0") + (err.length() ? ",\"err\":\"" + jsonEsc(err) + "\"" : String("")) + "}";
}

void setupServer();

void wifiTick(uint32_t now) {
  netTick(now);
  server.handleClient();
  if (!wifiUp) return;
  if (keyAutoAt && (int32_t)(now - keyAutoAt) > 0) { keyAutoAt = 0; bool need = false; for (int i = 0; i < K_COUNT; i++) need |= keyVal[i].length() && keyOk[i] == 0; if (need) startKeyCheck(); }


  if (!timeSynced && since(lastSyncTry) > 2000) {
    lastSyncTry = now;
    struct tm ti;
    if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED && getLocalTime(&ti, 50) && ti.tm_year + 1900 >= 2025) {
      setRtc(ti.tm_year + 1900, ti.tm_mon + 1, ti.tm_mday, ti.tm_hour, ti.tm_min, ti.tm_sec);
      timeSynced = true;
    }
  }
  if (!lastWeather || since(lastWeather) > 30UL * 60000UL) {
    lastWeather = now;
    HTTPClient http;
    String url = "http://api.open-meteo.com/v1/forecast?latitude=" + String(WEATHER_LAT, 2) +
                 "&longitude=" + String(WEATHER_LON, 2) + "&current=temperature_2m,weather_code";
    http.setTimeout(2500);
    if (http.begin(url)) {
      if (http.GET() == 200) {
        String b = http.getString();
        int cur = b.indexOf("\"current\":{");
        if (cur >= 0) {
          int t = b.indexOf("\"temperature_2m\":", cur);
          int w = b.indexOf("\"weather_code\":", cur);
          if (t >= 0) tempC = b.substring(t + 17).toFloat();
          if (w >= 0) weatherCode = b.substring(w + 15).toInt();
        }
      }
      http.end();
    }
  }
}
bool sunny() { Clock c = nowClock(); return (weatherCode == 0 || weatherCode == 1) && c.h >= 9 && c.h < 17; }
bool rainy() { return (weatherCode >= 51 && weatherCode <= 67) || (weatherCode >= 80 && weatherCode <= 82) || weatherCode >= 95; }

// =====================================================================
//                               DRAWING
// =====================================================================
uint16_t eyeCol() { return lerp565(C_BG, C_EYE, eyeFade); }
uint16_t cv_bg = 0;   // background of the current screen, for erasing

void drawHeart(int x, int y, float s, uint16_t c) {
  cv.fillCircle(x - (int)(s * 0.5f), y - (int)(s * 0.25f), (int)(s * 0.56f), c);
  cv.fillCircle(x + (int)(s * 0.5f), y - (int)(s * 0.25f), (int)(s * 0.56f), c);
  cv.fillTriangle(x - (int)(s * 1.04f), y - (int)(s * 0.05f), x + (int)(s * 1.04f), y - (int)(s * 0.05f),
                  x, y + (int)(s * 1.05f), c);
}
void drawStar(int x, int y, int s, uint16_t c) {
  cv.fillTriangle(x - s, y, x + s, y, x, y - s * 2 / 5, c);
  cv.fillTriangle(x - s, y, x + s, y, x, y + s * 2 / 5, c);
  cv.fillTriangle(x, y - s, x, y + s, x - s * 2 / 5, y, c);
  cv.fillTriangle(x, y - s, x, y + s, x + s * 2 / 5, y, c);
}
void drawPartyHat(int x, int y) {
  cv.fillTriangle(x - 20, y, x + 20, y, x + 6, y - 44, C_HAT1);
  cv.fillTriangle(x - 10, y - 16, x + 14, y - 16, x + 3, y - 30, C_HAT2);
  cv.fillCircle(x + 6, y - 46, 6, C_WHITE);
}
void drawNightcap(int x, int y) {
  cv.fillTriangle(x - 34, y, x + 34, y, x + 46, y - 26, C_UMB);
  cv.fillRoundRect(x - 38, y - 4, 76, 10, 5, C_WHITE);
  cv.fillCircle(x + 50, y - 24, 7, C_WHITE);
}
void drawShades(int lxe, int rxe, int y, int w, int h) {   // sunglasses for clear days, slid down so the eyes peek over
  int g[2] = {lxe - w / 2, rxe - w / 2};
  cv.fillRoundRect(g[0] - 6, y - h / 2, rxe - lxe + w + 12, 9, 4, C_SHADE);                      // the bar and arms
  cv.fillRoundRect(g[0] - 6, y - h / 2, rxe - lxe + w + 12, 3, 1, C_SHINE);
  for (int i = 0; i < 2; i++) {
    cv.fillRoundRect(g[i] - 2, y - h / 2 - 1, w + 4, h + 3, h / 3, C_SHINE);                    // thin gold rim
    cv.fillRoundRect(g[i], y - h / 2 + 1, w, h - 1, h / 3, C_SHADE);
    cv.fillTriangle(g[i] + 14, y - h / 2 + 8, g[i] + 30, y - h / 2 + 8, g[i] + 12, y + h / 2 - 12, C_SHINE);
  }
}
void drawUmbrella(int x, int y) {
  cv.fillArc(x, y, 0, 52, 180, 360, C_UMB);
  for (int i = -2; i <= 2; i++) cv.fillCircle(x + i * 21, y, 10, C_BG);
  cv.fillRect(x - 2, y - 2, 4, 34, C_DIM);
  cv.fillArc(x - 7, y + 32, 4, 8, 0, 180, C_DIM);
}

void drawEye(int cx, int cy, int side, const Pose& p, uint32_t now) {
  uint16_t ec = eyeCol();
  float w = sW.x, h = sH.x;
  if (p.fx & FX_CUR) { float k = side < 0 ? 1.15f : 0.87f; w *= k; h *= k; }
  if ((p.fx & FX_CONF) && side > 0) { h *= 0.5f; w *= 1.06f; }

  if (p.fx & FX_HEART) {
    float pulse = 1.0f + sinf(now / 130.0f) * 0.07f;
    drawHeart(cx, cy - 6, 30 * S * pulse, C_HEART);
    return;
  }
  if (p.fx & FX_SPIRAL) {
    float ph = now / 120.0f * (side < 0 ? 1 : -1);
    for (float a = 0.6f; a < 14; a += 0.28f) {
      float r = a * 2.7f * S;
      cv.fillCircle(cx + (int)(cosf(a + ph) * r), cy + (int)(sinf(a + ph) * r), 4, ec);
    }
    return;
  }
  if ((p.fx & FX_WINK) && side > 0) {
    cv.fillArc(cx, cy + (int)(16 * S), (int)(22 * S), (int)(31 * S), 200, 340, ec);
    return;
  }
  if (p.fx & FX_CLOSED) {
    cv.fillArc(cx, cy - (int)(30 * S), (int)(34 * S), (int)(34 * S) + 7, 58, 122, ec);
    return;
  }
  if (p.fx & FX_HAPPYCL) {                             // happy closed eyes, like ^ ^
    cv.fillArc(cx, cy + (int)(20 * S), (int)(25 * S), (int)(25 * S) + 8, 215, 325, ec);
    return;
  }

  h *= (1.0f - blink);
  w *= (1.0f + blink * 0.18f);
  if (h < 6) h = 6;
  int iw = (int)w, ih = (int)h;
  int x0 = cx - iw / 2, y0 = cy - ih / 2;
  int rt = (int)min(sRT.x, min(w, h) / 2), rb = (int)min(sRB.x, min(w, h) / 2);
  if (rt < 2) rt = 2;
  if (rb < 2) rb = 2;

  cv.fillRoundRect(x0, y0, iw, ih, rt, ec);
  if (rb < rt - 2) cv.fillRoundRect(x0, cy, iw, ih - ih / 2, rb, ec);

  if (h > 44 && sLT.x < 0.2f && eyeFade > 0.9f)
    cv.fillCircle(cx + (int)(w * 0.2f), cy - (int)(h * 0.22f), max(3, (int)(min(w, h) * 0.09f)), C_WHITE);

  if (sLT.x > 0.02f) {
    float lh = h * sLT.x;
    float yBase = y0 + lh;
    int yR = (int)(yBase - side * sTL.x * 13 * S);
    int yL = (int)(yBase + side * sTL.x * 13 * S);
    int xa = x0 - 3, xb = x0 + iw + 3, top = y0 - 8;
    cv.fillTriangle(xa, top, xb, top, xb, yR, C_BG);
    cv.fillTriangle(xa, top, xb, yR, xa, yL, C_BG);
  }
  if (p.fx & FX_TEAR) {
    float ph = fmodf(now / 1400.0f + (side > 0 ? 0.5f : 0), 1.0f);
    int tx = cx - side * (int)(w * 0.28f);
    int ty = cy + ih / 2 + 4 + (int)(ph * 40);
    cv.fillEllipse(tx, ty, 5, 9, lerp565(C_BG, C_TEAR, 1.0f - ph));
  }
}

void drawMouth(int mx, int my, const Pose& p, uint32_t now) {
  float m = sMouth.x;
  if (m < 0.08f || p.mt == M_NONE) return;
  m *= S * 1.15f;
  uint16_t ec = eyeCol();
  switch (p.mt) {
    case M_SMILE: cv.fillArc(mx, my - (int)(8 * m), (int)(10 * m), (int)(15 * m), 25, 155, ec); break;
    case M_GRIN:
      cv.fillArc(mx, my - (int)(6 * m), 0, (int)(18 * m), 0, 180, ec);
      cv.fillEllipse(mx, my + (int)(5 * m), (int)(8 * m), (int)(4 * m), C_TONGUE); break;
    case M_O: cv.fillArc(mx, my, (int)(6 * m), (int)(11 * m), 0, 360, ec); break;
    case M_FROWN: cv.fillArc(mx, my + (int)(12 * m), (int)(10 * m), (int)(15 * m), 205, 335, ec); break;
    case M_FLAT: cv.fillRoundRect(mx - (int)(11 * m), my - 3, (int)(22 * m), 6, 3, ec); break;
    case M_WAVY:
      for (int i = -14; i <= 14; i += 2)
        cv.fillCircle(mx + (int)(i * m), my + (int)(sinf(i * 0.55f + now / 160.0f) * 3.0f), 3, ec);
      break;
    case M_CHOMP:
      if ((now / 160) % 2) {
        cv.fillEllipse(mx, my, (int)(13 * m), (int)(10 * m), ec);
        cv.fillEllipse(mx, my + 2, (int)(8 * m), (int)(5 * m), C_TONGUE);
      } else cv.fillRoundRect(mx - (int)(12 * m), my - 2, (int)(24 * m), 5, 2, ec);
      break;
    case M_SMIRK:
      cv.fillArc(mx + (int)(4 * m), my - (int)(10 * m), (int)(10 * m), (int)(14 * m), 30, 110, ec);
      cv.fillRoundRect(mx - (int)(12 * m), my + (int)(2 * m), (int)(12 * m), 4, 2, ec);
      break;
  }
}

void drawBubble(uint32_t now) {
  if (now >= bubbleUntil) return;
  uint16_t ec = eyeCol();
  cv.setFont(&fonts::FreeSerifBold9pt7b);
  const int maxW = W - 46;
  String lines[4], word = "", line = "";                // up to four lines
  int n = 0, wide = 0;
  if (cv.textWidth(bubbleText.c_str()) <= maxW) lines[n++] = bubbleText;
  else {
    for (int i = 0; i <= (int)bubbleText.length() && n < 4; i++) {
      char ch = i < (int)bubbleText.length() ? bubbleText[i] : ' ';
      if (ch != ' ') { word += ch; continue; }
      String test = line.length() ? line + " " + word : word;
      if (line.length() && cv.textWidth(test.c_str()) > maxW) { lines[n++] = line; line = word; } else line = test;
      word = "";
    }
    if (n < 4 && line.length()) lines[n++] = line;
  }
  for (int i = 0; i < n; i++) wide = max(wide, (int)cv.textWidth(lines[i].c_str()));
  int tw = min(wide + 22, W - 24), th = 10 + n * 20;
  int bx = W - tw - 12, by = 12;
  cv.fillRoundRect(bx, by, tw, th, 14, ec);
  cv.fillTriangle(bx + 18, by + th - 4, bx + 34, by + th - 4, bx + 14, by + th + 10, ec);
  cv.setTextColor(C_BG);
  for (int i = 0; i < n; i++) cv.drawString(lines[i].c_str(), bx + 11, by + 7 + i * 20);
}

void drawTimerPill(uint32_t now) {
  if (!mochiTimerEnd) return;
  long left = (long)(mochiTimerEnd - now) / 1000;
  if (left < 0) left = 0;
  String t = pad2(left / 60) + ":" + pad2(left % 60);
  String label = focusOn ? (focusBreak ? "break " : "focus ") : "timer ";
  cv.setFont(&fonts::Font2);
  String all = label + t;
  int tw = cv.textWidth(all.c_str()) + 20;
  cv.fillRoundRect(W / 2 - tw / 2, H - 26, tw, 22, 11, C_TRACK);
  cv.setTextColor(C_EYE);
  cv.drawCentreString(all.c_str(), W / 2, H - 23);
}

bool shadesOn(uint32_t now);   // sunglasses, see "little habits"
#include "mochi_face.h"      // the v4 faces (keep this file next to mochi.ino)

void drawFace(uint32_t now) {
  if (faceStyle != 2) { drawFaceNew(now); return; }
  const Pose& p = POSES[emo];
  cv.fillSprite(C_BG);

  float breath = sinf(now / 900.0f) * 2.5f;
  if (emo == E_SLEEP) breath = sinf(now / 1500.0f) * 3.5f;
  float bounce = (p.fx & FX_BOUNCE) ? -fabsf(sinf(now / 170.0f)) * 10 : 0;
  float jig = (emo == E_LAUGH) ? sinf(now / 45.0f) * 2.5f : 0;
  float shakeX = (p.fx & FX_SHAKE) ? (random(-20, 21) / 10.0f) : 0;
  if (alarmRinging) shakeX = random(-30, 31) / 10.0f;
  if (scene == SC_BATH) { uint32_t st = since(sceneT0); if (st > 4000 && st < 4700) shakeX = sinf(st / 18.0f) * 10; }
  if (musicOn) { musicBob += (min(1.0f, (float)musicLevel) * 16 - musicBob) * 0.35f; bounce -= musicBob + fabsf(sinf(now / 260.0f)) * 3; }
  if (scene == SC_DANCE) bounce -= fabsf(sinf(now / 150.0f)) * 14;

  int lx = (int)(lookX + shakeX), ly = (int)lookY;
  int cy = H / 2 - 18 + (int)(sY.x + breath + bounce + jig) + ly;
  int gap = (int)sGap.x;
  if (scene == SC_EAT) drawFood();                     // drawn first, so the face sits on top

  if (sBlush.x > 0.05f) {
    uint16_t bc = lerp565(C_BG, C_PINK, min(1.0f, sBlush.x) * 0.85f);
    int by = cy + (int)(sH.x / 2) + 14;
    cv.fillEllipse(W / 2 - gap / 2 - 20 + lx, by, 24, 9, bc);
    cv.fillEllipse(W / 2 + gap / 2 + 20 + lx, by, 24, 9, bc);
  }
  drawEye(W / 2 - gap / 2 + lx, cy, -1, p, now);
  drawEye(W / 2 + gap / 2 + lx, cy, 1, p, now);
  drawMouth(W / 2 + (int)(lx * 0.8f), cy + (int)max(36.0f, sH.x / 2) + 28, p, now);

  uint16_t ec = eyeCol();
  int topY = cy - (int)(sH.x / 2) - 12;
  if (scene == SC_BATH) drawBath(cy, lx);
  if (scene == SC_DANCE) drawDance(now, cy);
  if (musicOn) { drawHeadphones(W / 2 + lx, cy, gap); drawNotes(now, cy); }
  if (introDone && !musicOn) {
    if (!sleeping && isBirthdayToday(nullptr)) drawPartyHat(W / 2 - gap / 2 + lx, max(52, topY));
    else if (rainy() && (now / 20000) % 3 == 0) drawUmbrella(W / 2 + gap / 2 + 30 + lx, max(60, topY + 10));
    else if (shadesOn(now)) drawShades(W / 2 - gap / 2 + lx, W / 2 + gap / 2 + lx, cy + 14, 104, 62);
  }
  if (p.fx & FX_ZZZ) {
    cv.setFont(&fonts::FreeSerifBold12pt7b);
    float z = fmodf(now / 900.0f, 3.0f);
    const char* zs[3] = {"z", "z", "Z"};
    for (int i = 0; i < 3; i++) {
      float a = max(0.0f, 1.0f - fabsf(z - i));
      cv.setTextColor(lerp565(C_BG, ec, a));
      cv.drawString(zs[i], W - 62 + i * 15, 52 - i * 18);
    }
  }
  if (p.fx & FX_STARS) {
    int pts[4][2] = {{30, 40}, {W - 34, 48}, {40, H - 46}, {W - 44, H - 52}};
    for (int i = 0; i < 4; i++) drawStar(pts[i][0], pts[i][1], 4 + (int)(fabsf(sinf(now / 220.0f + i)) * 7), ec);
  }
  if (p.fx & FX_Q) {
    cv.setFont(&fonts::FreeSerifBold18pt7b);
    cv.setTextColor(ec);
    cv.drawString("?", W - 44, 28 + (int)(sinf(now / 200.0f) * 3));
  }
  if (p.fx & FX_JUGGLE) {
    float bx = W / 2 + sinf(now / 420.0f) * gap * 0.55f;
    float byy = topY - 14 - fabsf(sinf(now / 210.0f)) * 34;
    cv.fillCircle((int)bx + lx, max(10, (int)byy), 9, C_HEART);
    tLookX = (bx - W / 2) * 0.25f; tLookY = -10;
  }
  if (p.fx & FX_FOOD) say("feed me?", 600);
  if (alarmRinging) say(alarmText.length() ? alarmText : String("wake up!"), 600);

  drawListening(now, cy);
  drawTimerPill(now);
  drawBubble(now);
  drawMusicBar();
}

// ---------------------------------------------------------------- little shows: bath time and snack time
void startScene(Scene sc) {
  scene = sc; sceneT0 = millis(); sceneStep = 0; bites = 0; biteAt = 0; foodKind = random(0, 2);
  interact();
}
void sceneTick(uint32_t now) {
  if (scene == SC_NONE) return;
  if (view != V_FACE || sleeping) { scene = SC_NONE; return; }
  uint32_t t = since(sceneT0);
  lastInteract = now;                                  // no napping or clock face in the middle of a show
  if (scene == SC_BATH) {
    if (sceneStep == 0) { sceneStep = 1; setEmo(E_BATH, 0); talk(SND_BATH); }
    else if (sceneStep == 1 && t > 1100) { sceneStep = 2; talk(SND_FXBUB); }
    else if (sceneStep == 2 && t > 2600) { sceneStep = 3; talk(SND_AHH); }
    else if (sceneStep == 3 && t > 4000) { sceneStep = 4; talk(SND_FXSHAKE); }
    else if (sceneStep == 4 && t > 4700) { sceneStep = 5; setEmo(E_EXCITED, 1800); CHIME_THEN(S_CLEAN, SND_SPARKLY); say("sparkly!", 1600); }
    else if (sceneStep == 5 && t > 6300) scene = SC_NONE;
  } else if (scene == SC_EAT) {
    if (sceneStep == 0) { sceneStep = 1; setEmo(E_SURPRISED, 0); talk(SND_FXBOING, SND_FOOD); }
    else if (sceneStep == 1 && t > 1700) { sceneStep = 2; setEmo(E_EAT, 0); bites = 1; biteAt = now; talk(SND_NOMS); }
    else if (sceneStep == 2 && t > 2100) { sceneStep = 3; bites = 2; biteAt = now; }
    else if (sceneStep == 3 && t > 2500) { sceneStep = 4; bites = 3; biteAt = now; }
    else if (sceneStep == 4 && t > 3100) { sceneStep = 5; bites = 4; biteAt = now; talk(SND_FXCRUNCH); }
    else if (sceneStep == 5 && t > 3600) { sceneStep = 6; setEmo(E_LOVE, 1700); talk(SND_YUM); say("yummy!", 1500); }
    else if (sceneStep == 6 && t > 5300) scene = SC_NONE;
  } else if (scene == SC_DANCE) {
    if (sceneStep == 0) { sceneStep = 1; setEmo(E_VIBE, 0); talk(SND_LETSDANCE); }
    else if (sceneStep == 1 && t > 1300) { sceneStep = 2; setEmo(E_HAPPY, 0); talk(SND_LALA); }
    else if (sceneStep == 2 && t > 2500) { sceneStep = 3; setEmo(E_VIBE, 0); talk(SND_EXCITED); }
    else if (sceneStep == 3 && t > 3500) { sceneStep = 4; setEmo(E_HAPPY, 0); talk(SND_LALA); }
    else if (sceneStep == 4 && t > 5000) { sceneStep = 5; setEmo(E_EXCITED, 1200); scene = SC_NONE; }
  }
}
void drawBath(int cy, int lx) {
  uint32_t t = since(sceneT0);
  int hx = W / 2 + lx / 2;
  if (t < 4000) {                                      // shower head and falling water
    cv.fillRect(hx + 30, 6, W - hx - 30, 6, C_DIM);
    cv.fillRoundRect(hx + 26, 4, 10, 22, 4, C_DIM);
    cv.fillRoundRect(hx - 36, 18, 72, 14, 7, C_DIM);
    for (int i = 0; i < 14; i++) {
      int x = hx - 30 + (i % 7) * 10 + (i / 7) * 5;
      float y = 36 + fmodf(t * 0.32f + i * 53, 150);
      cv.fillEllipse(x, (int)y, 2, 5, C_WATER);
    }
  }
  if (t > 900 && t < 4300) {                           // bubbles floating up
    for (int i = 0; i < 16; i++) {
      int born = 900 + i * 190;
      if ((int)t < born) break;
      float age = t - born, y = H - 12 - age * 0.07f;
      if (y < 20) continue;
      int r = 6 + (i * 7) % 9;
      int x = (int)(W / 2 + sinf(i * 2.3f) * 120 + sinf(age / 220.0f + i) * 6);
      cv.drawCircle(x, (int)y, r, C_WATER);
      cv.drawCircle(x, (int)y, r - 1, C_WATER);
      cv.fillCircle(x - r / 3, (int)y - r / 3, max(1, r / 4), C_WHITE);
    }
  }
  if (t > 1200 && t < 4600) {                          // foam along the bottom
    int n = min(12, (int)(t - 1200) / 180);
    if (t > 4300) n = max(0, n - (int)(t - 4300) / 25);
    for (int k = 0; k < n; k++) cv.fillCircle(8 + k * 28, H - 2, 15 + (k * 5) % 8, C_FOAM);
  }
  if (t > 4000 && t < 4900) {                          // shaking off: droplets fly out
    float a = (t - 4000) / 900.0f;
    for (int i = 0; i < 10; i++) {
      float ang = i * 0.63f, d = 60 + a * 140;
      cv.fillEllipse(W / 2 + lx + (int)(cosf(ang) * d), cy + (int)(sinf(ang) * d * 0.6f + a * a * 60), 3, 4, C_WATER);
    }
  }
}
// a triangle with round corners: the corner centers plus a radius
void fillRoundTri(int ax, int ay, int bx, int by, int cx, int cy, int r, uint16_t c) {
  int px[3] = {ax, bx, cx}, py[3] = {ay, by, cy};
  float mx = (ax + bx + cx) / 3.0f, my = (ay + by + cy) / 3.0f;
  cv.fillTriangle(ax, ay, bx, by, cx, cy, c);
  for (int i = 0; i < 3; i++) {
    int j = (i + 1) % 3;
    float ex = px[j] - px[i], ey = py[j] - py[i], len = sqrtf(ex * ex + ey * ey);
    float nx = ey / len, ny = -ex / len;
    if (nx * ((px[i] + px[j]) / 2.0f - mx) + ny * ((py[i] + py[j]) / 2.0f - my) < 0) { nx = -nx; ny = -ny; }   // point outward
    int ox = (int)lroundf(nx * r), oy = (int)lroundf(ny * r);
    cv.fillTriangle(px[i], py[i], px[j], py[j], px[j] + ox, py[j] + oy, c);
    cv.fillTriangle(px[i], py[i], px[j] + ox, py[j] + oy, px[i] + ox, py[i] + oy, c);
    cv.fillCircle(px[i], py[i], r, c);
  }
}
void drawFood() {
  if (bites >= 4 && since(biteAt) > 500) return;
  uint32_t t = since(sceneT0);
  int x = W / 2, ty = H - 36, s = 30;
  float y = ty;
  if (t < 650) { float k = t / 650.0f; y = ty - 230 * (1 - k) * (1 - k); }       // drops in
  else if (t < 1400) { float dt = (float)(t - 650); y = ty - fabsf(sinf(dt / 95.0f)) * 12 * expf(-dt / 220.0f); }   // little bounce
  int yy = (int)y;
  if (bites < 4) {
    if (foodKind == 0) {                               // rice ball with seaweed
      fillRoundTri(x, yy - s + 13, x - s + 11, yy + s - 12, x + s - 11, yy + s - 12, 11, C_WHITE);
      cv.fillRoundRect(x - 12, yy + 4, 24, s - 3, 3, C_NORI);
    } else {                                           // chocolate chip cookie
      cv.fillCircle(x, yy, s, C_COOKIE);
      const int px[6] = {-12, 8, 14, -4, -16, 4}, py[6] = {-10, -14, 6, 2, 10, 16};
      for (int i = 0; i < 6; i++) cv.fillCircle(x + px[i], yy + py[i], 3, C_CHIP);
    }
    const int bx[4] = {-18, 16, 0, -6}, by[4] = {-20, -18, -30, -8};      // bite marks
    for (int i = 0; i < bites; i++) cv.fillCircle(x + bx[i], yy + by[i], 15 + i * 2, C_BG);
  }
  if (bites && since(biteAt) < 500) {                  // crumbs
    float a = since(biteAt) / 500.0f;
    uint16_t cc = foodKind == 0 ? C_WHITE : C_COOKIE;
    for (int i = 0; i < 6; i++) cv.fillCircle(x - 20 + i * 8 + (int)(sinf(i * 1.7f) * 6), ty - 30 + (int)(a * a * 70) + i * 3, 2, cc);
  }
}
void drawHeadphones(int x, int cy, int gap) {
  int rx = gap / 2 + 65, ry = 90, top = cy + 10;
  for (int a = 198; a <= 342; a += 2) {                // band over the head
    float r = a * 0.0174533f;
    cv.fillCircle(x + (int)(cosf(r) * rx), top + (int)(sinf(r) * ry), 6, C_HP);
  }
  for (int sd = -1; sd <= 1; sd += 2) {                // ear cups
    int ex = x + sd * rx;
    cv.fillRoundRect(ex - 13, cy - 22, 26, 56, 12, C_HP);
    cv.fillRoundRect(ex - 5 - sd * 6, cy - 14, 10, 40, 5, C_HP2);
  }
}
void drawNote(int x, int y, uint16_t c) {
  cv.fillEllipse(x, y, 6, 5, c);
  cv.fillRect(x + 4, y - 18, 3, 18, c);
  cv.fillTriangle(x + 7, y - 18, x + 15, y - 12, x + 7, y - 10, c);
}
void drawNotes(uint32_t now, int cy) {
  for (int i = 0; i < 3; i++) {
    float ph = fmodf(now / 1700.0f + i / 3.0f, 1.0f);
    int x = (i % 2 ? W - 30 : 24) + (int)(sinf(ph * 6 + i) * 6);
    drawNote(x, cy - 40 - (int)(ph * 70), lerp565(C_BG, C_EYE, 1.0f - ph));
  }
}
#include "mochi_card.h"      // the SD card (keep this file next to mochi.ino)
#include "mochi_memory.h"    // notes and finding things by name (keep this file next to mochi.ino)

String musicTitle() {
  char b[72];
  portENTER_CRITICAL(&musMux);
  memcpy(b, musTitle, sizeof(b));
  portEXIT_CRITICAL(&musMux);
  b[71] = 0;
  return String(b);
}
String fitText(String s, int maxW) {
  if (cv.textWidth(s.c_str()) <= maxW) return s;
  while (s.length() > 1 && cv.textWidth((s + "...").c_str()) > maxW) s.remove(s.length() - 1);
  return s + "...";
}
String musicName(int i) { return i >= SONG_BASE ? songName(i - SONG_BASE) : String(STATIONS[constrain(i, 0, NSTATIONS - 1)][0]); }
int musicAfter(int i, int d) {                         // the next song, or the next station
  if (i >= SONG_BASE && songN > 0) return SONG_BASE + songAfter(i - SONG_BASE, d);
  return i >= SONG_BASE ? 0 : (i + d + NSTATIONS) % NSTATIONS;
}
void drawMusicBar() {
  if (!musicOn || since(musicBarAt) > 6000) return;
  cv.fillRoundRect(8, H - 96, W - 16, 88, 14, C_PANEL);
  cv.drawRoundRect(8, H - 96, W - 16, 88, 14, C_TRACK);
  cv.setFont(&fonts::Font2);
  cv.setTextColor(C_EYE);
  cv.drawString(fitText(musicName(musicStation), W - 44).c_str(), 22, H - 90);
  String ti = musicStation >= SONG_BASE ? String("from your SD card, ") + String(songN) + (songN == 1 ? " song" : " songs") : musicTitle();
  cv.setTextColor(C_INK);
  cv.drawString(fitText(ti.length() ? ti : String("tuning in..."), W - 44).c_str(), 22, H - 72);
  button(16, H - 50, 82, 38, "Prev", false);
  button(106, H - 50, 108, 38, "Stop", true);
  button(222, H - 50, 82, 38, "Next", false);
}

// ---------------------------------------------------------------- music: internet radio and songs from the SD card (ESP8266Audio, as in M5Unified's example)
void musMeta(void* cb, const char* type, bool isUnicode, const char* str) {
  (void)cb; (void)isUnicode;
  if (strcmp(type, "StreamTitle") == 0) {
    portENTER_CRITICAL(&musMux);
    strlcpy(musTitle, str, sizeof(musTitle));
    portEXIT_CRITICAL(&musMux);
  }
}
void musMonitor(void* arg, const int16_t* st, size_t frames) {     // how loud the music is, for head bobbing
  (void)arg;
  if (!st || !frames) { musicLevel = 0; return; }
  float sum = 0;
  int n = 0;
  for (size_t i = 0; i < frames; i += 4, n++) { float v = (st[2 * i] + st[2 * i + 1]) * (1.0f / 65536); sum += v * v; }
  musicLevel = sqrtf(sum / max(1, n)) * 4;
}
void musClose() {
  if (musBuff && musFile && musicStation >= SONG_BASE) {        // remember the place, to carry on after a chat
    uint32_t p = musFile->getPos(), l = musBuff->getFillLevel();
    songAt = p > l ? p - l : 0;
  }
  if (musDec) { musDec->stop(); delete musDec; musDec = nullptr; }
  if (musBuff) { musBuff->close(); delete musBuff; musBuff = nullptr; }
  if (musFile) { musFile->close(); delete musFile; musFile = nullptr; }
  musOut.stop();
}
bool musWaitFill(int level, bool* timedOut) {          // false when a new request came in meanwhile
  *timedOut = false;
  uint32_t st = millis();
  while ((int)musBuff->getFillLevel() < level) {
    if (musReq.load() != -2) return false;
    if (millis() - st >= 3000) { *timedOut = true; break; }
    musBuff->loop();
    vTaskDelay(1);
  }
  return true;
}
void musicTask(void* arg) {
  (void)arg;
  int fails = 0;
  bool starved = false, confirmed = false;
  uint32_t framesAt = 0;
  for (;;) {
    int req = musReq.exchange(-2);
    if (req == -1) { musClose(); musicLevel = 0; continue; }
    if (req >= 0) {
      musClose();
      bool song = req >= SONG_BASE;
      musicStation = req; starved = false; confirmed = false;
      portENTER_CRITICAL(&musMux);
      musTitle[0] = 0;
      portEXIT_CRITICAL(&musMux);
      if (song) {
        char path[SONG_PATH] = "";
        { WireLock l; if (req - SONG_BASE < songN && songPath) strlcpy(path, songPath[req - SONG_BASE], sizeof(path)); }
        musFile = new SongFile(path, songSeek.exchange(0));
      } else musFile = new AudioFileSourceICYStream(STATIONS[req][1]);
      bool ok = musFile->isOpen();
      if (ok) {
        if (!song) musFile->RegisterMetadataCB(musMeta, nullptr);
        musBuff = new AudioFileSourceBuffer(musFile, musBufMem, MUS_BUF);
        uint8_t dummy;
        musBuff->read(&dummy, 0);
        bool to;
        if (!song) {
          if (!musWaitFill(MUS_START, &to)) continue;  // another station was picked meanwhile
          starved = to;
        }
        musDec = new AudioGeneratorMP3(musCodecMem, MUS_CODEC);
        ok = musDec->begin(musBuff, &musOut);
      }
      if (ok) { framesAt = musOut.getFrames(); continue; }
    } else if (musDec && musDec->isRunning()) {
      if (!confirmed && musOut.getRate() && musOut.getFrames() - framesAt >= musOut.getRate() * 2) { confirmed = true; fails = 0; }
      uint32_t lvl = musBuff->getFillLevel();
      if (musicStation >= SONG_BASE) {}                // the card is always quick enough
      else if (starved) { if (lvl >= (uint32_t)MUS_START) starved = false; }
      else if (lvl < (uint32_t)MUS_LOW) { bool to; if (!musWaitFill(MUS_START, &to)) continue; starved = to; }
      if (musDec->loop()) continue;
      musDec->stop();
      if (confirmed) { int none = -2; musReq.compare_exchange_strong(none, musicAfter(musicStation, 1)); continue; }
    } else { vTaskDelay(20); continue; }
    musClose();                                        // this one did not work: try the next
    musicLevel = 0;
    if (++fails >= (musicStation >= SONG_BASE ? min(songN, 5) : NSTATIONS)) { fails = 0; if (musicOn) { musicOn = false; musicFailed = true; } continue; }
    vTaskDelay(300);
    int none = -2;
    if (musicOn) musReq.compare_exchange_strong(none, musicAfter(musicStation, 1));
  }
}
extern bool chatTaskRunning;
int resumeWhat = -1;                                   // what was playing when you started talking
uint32_t resumeAt = 0, resumeSince = 0;
bool musicChosen = false;                              // you picked something since Mochi woke up
void musicPlay(int i, bool greet) {
  resumeWhat = -1;
  bool song = i >= SONG_BASE;
  if (song && i - SONG_BASE >= songN) { song = false; i = 0; }
  if (!song && !wifiUp) { goFace(); setEmo(E_CONFUSED, 1800); talk(SND_NOWIFI); say("no wi-fi :(", 1800); return; }
  if (!song && (i < 0 || i >= NSTATIONS)) i = 0;
  if (!song) WiFi.setSleep(false);                     // steadier streaming
  musicOn = true; musicFailed = false; musicChosen = true;
  musReq = i; musicStation = i;
  musicBarAt = millis();
  scene = SC_NONE;
  goFace();
  if (greet) { setEmo(E_VIBE, 1500); talk(SND_MUSIC); }
}
void musicStop() {
  if (!musicOn) return;
  musicOn = false; musReq = -1; musicLevel = 0;
}
void musicQuiet() {                                    // stop, and wait until the song's file is closed
  musicStop();
  for (int i = 0; i < 100 && musFile; i++) delay(5);
}
void cardAgain() {                                     // look at the card again: new songs, or a card that just went in
  bool there;
  { WireLock l; there = cardOk && SD.exists("/songs"); }
  if (there) { songsScan(); return; }
  if (chatTaskRunning || songJobOn) return;
  musicQuiet();
  if (!musFile && cardMount()) notesLoad();
}
void musicStep(int d) { songSeek = 0; musicPlay(musicAfter(musicStation, d), false); }
// "play music": what you had last, or your own songs if there are any
void musicDefault(bool greet) {
  songSeek = 0;
  if (!musicChosen && songN > 0) musicPlay(SONG_BASE + songOrder[0], greet);
  else musicPlay(musicStation, greet);
}
void radioPlay(bool greet) { musicPlay(musicStation >= SONG_BASE ? 0 : (int)musicStation, greet); }
bool songsPlay(const String& what, bool greet) {       // "" plays any song; false when there is nothing to play
  if (songN < 1) cardAgain();                          // the card may have gone in just now
  if (songN < 1) return false;
  int i = -1;
  if (what.length()) { i = findByName(what, songN, songName); if (i < 0) return false; }
  else i = songOrder[random(0, songN)];
  songSeek = 0;
  musicPlay(SONG_BASE + i, greet);
  return true;
}
void musicHold() {                                     // you want to talk: pause, and carry on afterwards
  if (!musicOn) return;
  resumeWhat = musicStation; resumeSince = 0;
  musicStop();
}
void resumeTick(uint32_t now) {
  if (resumeWhat < 0) return;
  if (sleeping || alarmRinging) { resumeWhat = -1; return; }
  if (view != V_FACE || scene != SC_NONE || micOn || M5.Speaker.isPlaying()) { resumeSince = 0; return; }
  if (!resumeSince) { resumeSince = now ? now : 1; return; }
  if (since(resumeSince) < 900) return;
  int w = resumeWhat;
  if (w >= SONG_BASE) songSeek = songAt.load();
  musicPlay(w, false);
}

// ---------------------------------------------------------------- voice commands (Espressif's offline recognizer, runs on the cube)
// Hold your hand in front of Mochi's chin (or press Talk in the menu), wait for "yes?", then say a command.
enum VoiceCmd {
  VC_FEED, VC_BATH, VC_SLEEP, VC_WAKE, VC_MUSIC, VC_MUSIC_STOP, VC_NEXT, VC_DANCE, VC_TIME, VC_WEATHER,
  VC_TIMER1, VC_TIMER3, VC_TIMER5, VC_TIMER10, VC_TIMER15, VC_TIMER20, VC_TIMER30, VC_TIMER_STOP, VC_FOCUS,
  VC_PLAY, VC_RPS, VC_EIGHT, VC_REFLEX, VC_TODO, VC_LOVE, VC_GOOD, VC_CUTE, VC_HOW, VC_HELLO, VC_WINK,
  VC_LAUGH, VC_LOUDER, VC_SOFTER, VC_HOME, VC_SONGS, VC_RADIO, VC_COUNT
};
// what Mochi shows in its speech bubble when it understood you
const char* VC_LABELS[VC_COUNT] = {
  "snack time!", "bath time!", "sleepy...", "i'm up!", "music!", "music off", "next one!", "dance!", "the time", "the weather",
  "1 min timer", "3 min timer", "5 min timer", "10 min timer", "15 min timer", "20 min timer", "30 min timer", "timer off", "focus time!",
  "let's play!", "rock paper scissors!", "magic 8-ball", "reflex game", "your list", "love you too!", "thank you!", "eep!", "i'm great!", "hi!", "wink!",
  "hehehe", "louder!", "softer", "okay!", "your songs!", "radio time!"
};
// the phrases Mochi understands (several ways to say each thing)
const sr_cmd_t VOICE_CMDS[] = {
  {VC_FEED, "time to eat"}, {VC_FEED, "are you hungry"}, {VC_FEED, "have a snack"}, {VC_FEED, "eat something"}, {VC_FEED, "food time"},
  {VC_BATH, "take a bath"}, {VC_BATH, "bath time"}, {VC_BATH, "time for a bath"},
  {VC_SLEEP, "go to sleep"}, {VC_SLEEP, "good night"}, {VC_SLEEP, "take a nap"},
  {VC_WAKE, "wake up"}, {VC_WAKE, "good morning"},
  {VC_MUSIC, "play music"}, {VC_MUSIC, "play some music"}, {VC_RADIO, "turn on the radio"}, {VC_RADIO, "play the radio"},
  {VC_SONGS, "play my songs"}, {VC_SONGS, "play a song"},
  {VC_MUSIC_STOP, "stop the music"}, {VC_MUSIC_STOP, "stop music"}, {VC_MUSIC_STOP, "turn off the radio"},
  {VC_NEXT, "next song"}, {VC_NEXT, "next station"}, {VC_NEXT, "change the song"},
  {VC_DANCE, "dance"}, {VC_DANCE, "let's dance"}, {VC_DANCE, "show me your moves"},
  {VC_TIME, "what time is it"}, {VC_TIME, "show the clock"}, {VC_TIME, "show me the time"},
  {VC_WEATHER, "how is the weather"}, {VC_WEATHER, "what is the weather"},
  {VC_TIMER1, "set a timer for one minute"}, {VC_TIMER3, "set a timer for three minutes"},
  {VC_TIMER5, "set a timer for five minutes"}, {VC_TIMER10, "set a timer for ten minutes"},
  {VC_TIMER15, "set a timer for fifteen minutes"}, {VC_TIMER20, "set a timer for twenty minutes"},
  {VC_TIMER30, "set a timer for thirty minutes"},
  {VC_TIMER_STOP, "cancel the timer"}, {VC_TIMER_STOP, "stop the timer"},
  {VC_FOCUS, "start focus"}, {VC_FOCUS, "help me focus"}, {VC_FOCUS, "focus time"},
  {VC_PLAY, "let's play"}, {VC_PLAY, "play a game"},
  {VC_RPS, "rock paper scissors"},
  {VC_EIGHT, "magic eight ball"}, {VC_EIGHT, "ask the magic ball"},
  {VC_REFLEX, "reflex game"},
  {VC_TODO, "show my list"}, {VC_TODO, "show my to do list"}, {VC_TODO, "what do I have to do"},
  {VC_LOVE, "I love you"}, {VC_LOVE, "love you"},
  {VC_GOOD, "good job"}, {VC_GOOD, "well done"}, {VC_GOOD, "good boy"}, {VC_GOOD, "good girl"},
  {VC_CUTE, "you are cute"}, {VC_CUTE, "you are so cute"},
  {VC_HOW, "how are you"}, {VC_HOW, "how are you feeling"},
  {VC_HELLO, "hello"}, {VC_HELLO, "hello mochi"}, {VC_HELLO, "hi mochi"},
  {VC_WINK, "wink at me"},
  {VC_LAUGH, "tickle tickle"}, {VC_LAUGH, "make me laugh"},
  {VC_LOUDER, "volume up"}, {VC_LOUDER, "louder please"},
  {VC_SOFTER, "volume down"}, {VC_SOFTER, "be quiet"}, {VC_SOFTER, "softer please"},
  {VC_HOME, "never mind"}, {VC_HOME, "go back"},
};
const int N_VOICE_CMDS = sizeof(VOICE_CMDS) / sizeof(VOICE_CMDS[0]);

enum ListenState { LS_IDLE, LS_PREP, LS_ON, LS_CHAT };   // LS_CHAT: thinking about or speaking an AI reply
ListenState listenState = LS_IDLE;
uint32_t listenT0 = 0;
volatile float micLevel = 0;                 // how loud you are, for the little sound bars
std::atomic<int> srState{0};                 // 0 starting, 1 ready, -1 not available
std::atomic<int> srHeard{-1};
std::atomic<bool> srTimeout{false};
int16_t* micBuf[2] = {nullptr, nullptr};
// while listening, the same audio is also kept here, in case it is chat rather than a command
const size_t REC_MAX = 16000 * 10;           // 10 seconds
int16_t* recBuf = nullptr;
volatile size_t recLen = 0;
volatile uint32_t recVoiceMs = 0, recLastVoice = 0;
volatile float recFloor = 1.0f;
size_t micN = 0;
int micIdx = 0;
bool micPrimed = false;

// the recognizer asks for audio here, from its own task
esp_err_t srFill(void* arg, void* out, size_t len, size_t* bytesRead, uint32_t timeoutMs) {
  (void)arg; (void)timeoutMs;
  size_t n = len / sizeof(int16_t);
  *bytesRead = len;
  if (!micOn) { memset(out, 0, len); vTaskDelay(pdMS_TO_TICKS(30)); return ESP_OK; }
  if (micN != n) {
    for (int i = 0; i < 2; i++) { if (micBuf[i]) free(micBuf[i]); micBuf[i] = (int16_t*)malloc(len); }
    micN = n; micPrimed = false;
  }
  if (!micBuf[0] || !micBuf[1]) { memset(out, 0, len); vTaskDelay(pdMS_TO_TICKS(30)); return ESP_OK; }
  if (!micPrimed) {                           // two requests in flight: recording continues without gaps
    M5.Mic.record(micBuf[0], n, 16000); M5.Mic.record(micBuf[1], n, 16000);
    micIdx = 0; micPrimed = true;
  }
  uint32_t t0 = millis();
  while (micOn && M5.Mic.isRecording() > 1 && millis() - t0 < 300) vTaskDelay(1);
  if (!micOn) { memset(out, 0, len); return ESP_OK; }
  memcpy(out, micBuf[micIdx], len);
  float sum = 0;
  for (size_t i = 0; i < n; i += 8) { float v = micBuf[micIdx][i] / 32768.0f; sum += v * v; }
  micLevel = sqrtf(sum / (n / 8 + 1)) * 6;
  if (recBuf && recLen + n <= REC_MAX) { memcpy(recBuf + recLen, micBuf[micIdx], len); recLen += n; }
  if (micLevel < recFloor) recFloor = micLevel;                                   // the quietest moment = the room
  if (micLevel > max(0.10f, recFloor * 3.0f)) { recVoiceMs += n / 16; recLastVoice = millis(); }   // sounds like you talking
  M5.Mic.record(micBuf[micIdx], n, 16000);
  micIdx ^= 1;
  return ESP_OK;
}
void srEvent(void* arg, sr_event_t ev, int cmd, int phrase) {
  (void)arg; (void)phrase;
  if (ev == SR_EVENT_COMMAND) srHeard = cmd;
  else if (ev == SR_EVENT_TIMEOUT) srTimeout = true;
}
void srInitTask(void* arg) {                  // loading the speech models takes a few seconds: done in the background
  (void)arg;
  esp_err_t e = sr_start(srFill, nullptr, SR_CHANNELS_MONO, SR_MODE_WAKEWORD, "M", VOICE_CMDS, N_VOICE_CMDS, srEvent, nullptr);
  if (e == ESP_OK) { sr_set_mode(SR_MODE_OFF); sr_pause(); srState = 1; }
  else srState = -1;
  Serial.printf("[ears] %s  (free memory: %u KB, big memory: %u KB)\n", e == ESP_OK ? "ready" : "failed to start",
                (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getFreePsram() / 1024));
  vTaskDelete(NULL);
}
void voiceInit() { xTaskCreatePinnedToCore(srInitTask, "srInit", 8192, nullptr, 1, nullptr, 0); }

void chatBegin();
void chatTick(uint32_t now);
void chatCancel();
bool chatCan();
extern bool chatTaskRunning;
extern int chatFallback;
void groqWarm();
bool followUp = false;                        // listening again after a reply, without a new hover
int followN = 0;
uint32_t bubbleHold = 0;                      // keep showing this bubble while listening again
int heardCmd = -1;                            // a command heard inside a longer sentence
void listenFollow() {                         // your turn again
  if (!introDone || alarmRinging || listenState != LS_IDLE || srState.load() != 1 || !recBuf) return;
  followUp = true; followN++;
  bubbleHold = bubbleUntil;
  srHeard = -1; srTimeout = false; heardCmd = -1;
  listenState = LS_PREP; listenT0 = millis();
}
void listenRequest() {
  if (!introDone || alarmRinging || listenState != LS_IDLE) return;
  if (chatTaskRunning) { say("one sec...", 1200); return; }
  if (!recBuf) recBuf = (int16_t*)ps_malloc(REC_MAX * sizeof(int16_t));
  if (srState.load() < 0) { goFace(); setEmo(E_SAD, 1800); talk(SND_CANTHEAR); return; }
  if (srState.load() == 0) { goFace(); say("ears warming up...", 1800); return; }
  if (sleeping) wake();
  musicHold();
  scene = SC_NONE;
  goFace();
  setEmo(E_LISTEN, 0);
  talk(SND_LISTEN);                           // "yes?"
  groqWarm();                                 // call Groq already, so the answer comes sooner
  followUp = false; followN = 0; bubbleHold = 0; heardCmd = -1;
  srHeard = -1; srTimeout = false;
  listenState = LS_PREP; listenT0 = millis();
}
void micToSpeaker() {                         // give the shared audio wiring back to the speaker
  if (!micOn) return;
  micOn = false;
  sr_pause();
  delay(80);                                  // let the recognizer's audio task park
  M5.Mic.end();
  micPrimed = false;
  M5.Speaker.begin();
  M5.Speaker.setVolume(volume);
}
void doVoiceCommand(int c) {
  interact();
  bond = clamp100(bond + 0.5f);
  if (c >= 0 && c < VC_COUNT) say(VC_LABELS[c], 1800);
  switch (c) {
    case VC_FEED: feed(); break;
    case VC_BATH: wash(); break;
    case VC_SLEEP: goSleep(SW_NAP); break;
    case VC_WAKE: setEmo(E_EXCITED, 1500); talk(SND_OHHI); break;
    case VC_MUSIC: musicDefault(true); break;
    case VC_RADIO: radioPlay(true); break;
    case VC_SONGS: if (!songsPlay("", true)) { setEmo(E_SHY, 2500); talk(SND_DUNNO); say(cardOk ? "no songs on my card yet" : "I can't find an SD card", 3000); } break;
    case VC_MUSIC_STOP: resumeWhat = -1; musicStop(); setEmo(E_HAPPY, 1200); talk(SND_OKAY); break;
    case VC_NEXT: songSeek = 0; musicPlay(musicAfter(musicStation, 1), true); break;
    case VC_DANCE: startScene(SC_DANCE); break;
    case VC_TIME: case VC_WEATHER: view = V_CLOCK; talk(SND_HEREYOUGO); break;
    case VC_TIMER1: case VC_TIMER3: case VC_TIMER5: case VC_TIMER10: case VC_TIMER15: case VC_TIMER20: case VC_TIMER30: {
      const int mins[7] = {1, 3, 5, 10, 15, 20, 30};
      startTimer(mins[c - VC_TIMER1], false); talk(SND_TIMERSET); break;
    }
    case VC_TIMER_STOP: mochiTimerEnd = 0; focusOn = false; focusBreak = false; setEmo(E_HAPPY, 1200); talk(SND_OKAY); break;
    case VC_FOCUS: startTimer(25, true); talk(SND_OKAY); break;
    case VC_PLAY: view = V_PLAY; talk(SND_HAPPY); break;
    case VC_RPS: view = V_RPS; rpsMe = -1; talk(SND_HAPPY); break;
    case VC_EIGHT: view = V_EIGHT; eightAnswer = ""; talk(SND_HEREYOUGO); break;
    case VC_REFLEX: view = V_REFLEX; reflexState = 0; talk(SND_HAPPY); break;
    case VC_TODO: view = V_TODO; talk(SND_HEREYOUGO); break;
    case VC_LOVE: setEmo(E_LOVE, 2600); talk(SND_LOVETOO); happiness = clamp100(happiness + 5); break;
    case VC_GOOD: setEmo(E_HAPPY, 1800); talk(SND_THANKS); happiness = clamp100(happiness + 4); break;
    case VC_CUTE: setEmo(E_SHY, 2000); talk(SND_EEP, SND_THANKS); happiness = clamp100(happiness + 4); break;
    case VC_HOW:
      if (hunger < 30) { setEmo(E_HUNGRY, 2000); talk(SND_HUNGRY); say("hungry...", 1800); }
      else if (energy < 25) { setEmo(E_YAWN, 2000); talk(SND_YAWN); say("sleepy...", 1800); }
      else if (happiness < 30) { setEmo(E_SAD, 2000); talk(SND_AWW); say("a bit sad", 1800); }
      else { setEmo(E_HAPPY, 2000); talk(SND_IMFINE); }
      break;
    case VC_HELLO: setEmo(E_EXCITED, 1500); talk(SND_HI); break;
    case VC_WINK: setEmo(E_WINK, 1200); talk(SND_TEEHEE); break;
    case VC_LAUGH: setEmo(E_LAUGH, 1500); talk(SND_GIGGLE); break;
    case VC_LOUDER: volume = min(255, volume + 40); M5.Speaker.setVolume(volume); setEmo(E_HAPPY, 1000); talk(SND_OKAY); break;
    case VC_SOFTER: volume = max(20, volume - 40); M5.Speaker.setVolume(volume); setEmo(E_SHY, 1000); talk(SND_OKAY); break;
    default: setEmo(E_IDLE, 500); talk(SND_OKAY); break;
  }
}
void listenTick(uint32_t now) {
  if (listenState == LS_IDLE) return;
  lastInteract = now;
  if (listenState == LS_PREP) {               // wait for "yes?" to finish, then hand the wiring to the microphone
    if (since(listenT0) > (followUp ? 700 : 250) && !M5.Speaker.isPlaying()) {
      if (followUp) { emoUntil = 0; setEmo(E_LISTEN, 0); }
      M5.Speaker.end();
      M5.Mic.begin();
      micPrimed = false; micLevel = 0;
      micOn = true;
      srHeard = -1; srTimeout = false;
      recLen = 0; recVoiceMs = 0; recLastVoice = 0; recFloor = 1.0f;
      sr_set_mode(SR_MODE_COMMAND);
      sr_resume();
      listenState = LS_ON; listenT0 = now;
    } else if (since(listenT0) > (followUp ? 6000 : 3000)) {      // the speaker never went quiet: give up quietly
      listenState = LS_IDLE; setEmo(E_IDLE, 500);
    }
    return;
  }
  if (listenState == LS_CHAT) { chatTick(now); return; }
  int heard = srHeard.exchange(-1);
  bool srGaveUp = srTimeout.exchange(false);
  bool canChat = chatCan() && recBuf;
  bool done;
  // a command inside a longer sentence ("add dance class to my list"), or a timer: let the chat understand the whole of it
  if (heard >= 0 && canChat && (recVoiceMs > 1500 || (heard >= VC_TIMER1 && heard <= VC_TIMER30))) { heardCmd = heard; heard = -1; }
  if (heard >= 0) done = true;                // a command: do it right away, offline
  else if (canChat) {                         // anything else: wait until you finish your sentence
    bool spoke = recVoiceMs >= 250;
    done = (spoke && recLastVoice && since(recLastVoice) > 900) || since(listenT0) > 10000 || (!spoke && since(listenT0) > (heardCmd >= 0 ? 1200 : followUp ? 4500 : 5000));
  } else done = srGaveUp || since(listenT0) > 7000;
  if (!done) return;
  micToSpeaker();
  listenState = LS_IDLE;
  emoUntil = 0;
  if (heard >= 0) doVoiceCommand(heard);
  else if (canChat && recVoiceMs >= 400) { chatFallback = heardCmd; listenState = LS_CHAT; interact(); chatBegin(); }
  else if (heardCmd >= 0) doVoiceCommand(heardCmd);
  else if (followUp) setEmo(E_IDLE, 300);     // nothing more to say: that's fine
  else { setEmo(E_CONFUSED, 1800); talk(SND_DIDNTGET); }
}
void listenCancel() {
  if (listenState == LS_IDLE) return;
  if (listenState == LS_CHAT) { chatCancel(); return; }
  if (listenState == LS_ON) micToSpeaker();
  listenState = LS_IDLE;
  setEmo(E_IDLE, 300);
}
void drawListening(uint32_t now, int cy) {     // little sound bars that move with your voice
  if (listenState == LS_IDLE || listenState == LS_CHAT) return;
  uint16_t ec = eyeCol();
  float lvl = listenState == LS_ON ? min(1.0f, (float)micLevel) : 0;
  int by = cy + 74;
  for (int i = -2; i <= 2; i++) {
    float h = 6 + lvl * 34 * (0.55f + 0.45f * fabsf(sinf(now / 90.0f + i * 1.3f))) * (1.0f - fabsf((float)i) * 0.18f);
    if (listenState == LS_PREP) h = 6;
    cv.fillRoundRect(W / 2 + i * 16 - 4, by - (int)(h / 2), 8, (int)h, 4, ec);
  }
  if (listenState == LS_ON && (now / 500) % 2 == 0) cv.fillCircle(20, 20, 6, C_HEART);       // "recording" dot
  if (now < bubbleHold || (followUp && listenState == LS_PREP)) return;
  say(listenState == LS_ON ? "listening..." : "yes?", 300);
}
#include "mochi_chat.h"      // AI chat (keep this file next to mochi.ino)

void drawDance(uint32_t now, int cy) {
  drawNotes(now, cy);
  float t = since(sceneT0) / 1000.0f;
  for (int i = 0; i < 4; i++) {
    float a = t * 3 + i * 1.57f;
    drawStar(W / 2 + (int)(cosf(a) * 130), cy + (int)(sinf(a) * 70), 4 + (int)(fabsf(sinf(now / 200.0f + i)) * 5), C_EYE);
  }
}

// ---------------------------------------------------------------- mini face for other screens
// kind: 0 normal, 1 happy, 2 sad, 3 surprised, 4 closed
void drawMiniFace(int cx, int cy, float sc, int kind, uint32_t now) {
  uint16_t ec = C_EYE;
  int gap = (int)(70 * sc);
  for (int side = -1; side <= 1; side += 2) {
    int x = cx + side * gap / 2;
    int w = (int)(34 * sc), h = (int)(44 * sc), r = (int)(14 * sc);
    if (kind == 4) { cv.fillArc(x, cy - (int)(14 * sc), (int)(17 * sc), (int)(17 * sc) + 4, 58, 122, ec); continue; }
    if (kind == 1) {                                   // happy squish: round top, flat bottom
      int hh = (int)(h * 0.62f);
      cv.fillRoundRect(x - w / 2, cy - hh / 2, w, hh, r, ec);
      cv.fillRoundRect(x - w / 2, cy, w, hh - hh / 2, 4, ec);
      continue;
    }
    if (kind == 2) {                                   // sad: shorter eye, outer corner drooping
      int hh = (int)(h * 0.62f), top = cy - hh / 2;
      cv.fillRoundRect(x - w / 2, top, w, hh, r, ec);
      for (int i = 0; i < w; i++) {                    // erase a sloped top edge, pixel column by column
        int col = x - w / 2 + i;
        float f = side < 0 ? (float)(w - i) / w : (float)i / w;   // higher at the outer side
        int cut = (int)(hh * 0.15f + hh * 0.35f * f);
        for (int k = 0; k < cut; k++) cv.fillRect(col, top + k, 1, 1, cv_bg);
      }
      continue;
    }
    if (kind == 3) { w = (int)(30 * sc); h = (int)(56 * sc); }
    float b = (now % 4000) < 120 ? 0.85f : 0;
    int hh = max(4, (int)(h * (1 - b)));
    cv.fillRoundRect(x - w / 2, cy - hh / 2, w, hh, r, ec);
  }
}

// ---------------------------------------------------------------- UI pieces
void button(int x, int y, int w, int h, const char* label, bool primary) {
  cv.fillRoundRect(x, y, w, h, 12, primary ? C_EYE : C_TRACK);
  cv.setFont(&fonts::Font2);
  cv.setTextColor(primary ? C_BG : C_INK);
  cv.drawCentreString(label, x + w / 2, y + h / 2 - 8);
}
bool hit(int tx, int ty, int x, int y, int w, int h) { return tx >= x && tx <= x + w && ty >= y && ty <= y + h; }
void backButton() { button(10, 8, 64, 30, "Back", false); }

void drawWrapped(const String& s, int cx, int y, int maxW, int lineH, int maxLines) {
  String lines[8]; int n = 0;
  String line = "", word = "";
  for (int i = 0; i <= (int)s.length() && n < maxLines; i++) {
    char ch = i < (int)s.length() ? s[i] : ' ';
    if (ch == ' ') {
      String test = line.length() ? line + " " + word : word;
      if (cv.textWidth(test.c_str()) > maxW && line.length()) { lines[n++] = line; line = word; }
      else line = test;
      word = "";
    } else word += ch;
  }
  if (line.length() && n < maxLines) lines[n++] = line;
  int y0 = y - (n * lineH) / 2;
  for (int i = 0; i < n; i++) cv.drawCentreString(lines[i].c_str(), cx, y0 + i * lineH);
}

// ---------------------------------------------------------------- menu
const int SL_X0 = 120, SL_Y_VOL = 100, SL_Y_BRI = 130, BTN_Y1 = 150, BTN_Y2 = 196, BTN_H = 38;
const int PHONE_X = 196, PHONE_W = 110;
const char* BTN_LABELS[8] = {"Feed", "Clean", "Nap", "Play", "Clock", "To-do", "Focus", "Talk"};

int sliderX(int x1, uint8_t v) { return SL_X0 + (int)((x1 - SL_X0) * v / 255.0f); }
void drawBar(int x, int y, const char* label, float v) {
  cv.setFont(&fonts::Font2);
  cv.setTextColor(C_INK);
  cv.drawString(label, x, y);
  int bx = x + 62, bw = 78;
  cv.fillRoundRect(bx, y + 4, bw, 9, 4, C_TRACK);
  int fw = (int)(bw * v / 100.0f);
  if (fw > 4) cv.fillRoundRect(bx, y + 4, fw, 9, 4, v < 25 ? C_HEART : C_EYE);
}
void drawSlider(int y, const char* label, uint8_t v) {
  int x1 = W - 22;
  cv.setFont(&fonts::Font2);
  cv.setTextColor(C_INK);
  cv.drawString(label, 16, y - 8);
  cv.fillRoundRect(SL_X0, y - 4, x1 - SL_X0, 8, 4, C_TRACK);
  int kx = sliderX(x1, v);
  if (kx - SL_X0 > 4) cv.fillRoundRect(SL_X0, y - 4, kx - SL_X0, 8, 4, C_EYE);
  cv.fillCircle(kx, y, 10, C_EYE);
  cv.fillCircle(kx, y, 4, C_BG);
}
void drawMenu() {
  cv.fillSprite(C_PANEL);
  cv.setFont(&fonts::FreeSerifBold12pt7b);
  cv.setTextColor(C_EYE);
  cv.drawString("Mochi", 14, 6);
  cv.setFont(&fonts::Font2);
  cv.setTextColor(C_DIM);
  int batt = M5.Power.getBatteryLevel();
  String bs = String(batt) + "%" + (M5.Power.isCharging() ? " +" : "");
  cv.drawString(bs.c_str(), 96, 4);
  cv.drawString(MOCHI_VERSION, 96, 19);
  bool online = netState == NS_UP;                     // top right: the phone app, or Wi-Fi setup
  button(PHONE_X, 4, PHONE_W, 30, online ? "Phone app" : (netState == NS_JOINING ? "Wi-Fi..." : "Set up Wi-Fi"), !online);

  drawBar(14, 40, "Hunger", hunger);  drawBar(166, 40, "Energy", energy);
  drawBar(14, 62, "Happy", happiness); drawBar(166, 62, "Clean", cleanliness);
  drawSlider(SL_Y_VOL, "Volume", volume);
  drawSlider(SL_Y_BRI, "Brightness", brightness);

  int bw = (W - 28 - 18) / 4;
  for (int i = 0; i < 8; i++) {
    int bx = 14 + (i % 4) * (bw + 6);
    int by = i < 4 ? BTN_Y1 : BTN_Y2;
    button(bx, by, bw, BTN_H, BTN_LABELS[i], i == 7);
  }
}
void openMenu() { view = V_MENU; menuArmed = false; dragSlider = 0; menuLastTouch = millis(); PLAY(S_BLIP); }
void closeMenu() { view = V_FACE; dragSlider = 0; saveState(); }

void menuButton(int i) {
  closeMenu();
  interact();
  if (sleeping && i != 2) { sleeping = false; sleepWhy = SW_NONE; }
  switch (i) {
    case 0: feed(); break;
    case 1: wash(); break;
    case 2: goSleep(SW_NAP); break;
    case 3: view = V_PLAY; break;
    case 4: view = V_CLOCK; break;
    case 5: view = V_TODO; break;
    case 6: startTimer(25, true); break;
    case 7: listenRequest(); break;
    default: setEmo(E_HAPPY, 900); break;
  }
}
void menuTouch(const m5::touch_detail_t& t) {
  uint32_t now = millis();
  if (t.isPressed()) {
    menuLastTouch = now;
    if (!menuArmed) return;
    int x1 = W - 22;
    if (dragSlider == 0 && t.wasPressed()) {
      if (abs(t.y - SL_Y_VOL) < 14 && t.x > SL_X0 - 16) dragSlider = 1;
      else if (abs(t.y - SL_Y_BRI) < 14 && t.x > SL_X0 - 16) dragSlider = 2;
    }
    if (dragSlider) {
      float f = (float)(t.x - SL_X0) / (x1 - SL_X0);
      f = f < 0 ? 0 : (f > 1 ? 1 : f);
      uint8_t v = (uint8_t)(f * 255);
      if (dragSlider == 1) { volume = v; M5.Speaker.setVolume(volume); }
      else { brightness = max((uint8_t)20, v); M5.Display.setBrightness(brightness); }
    }
  }
  if (t.wasReleased()) {
    if (!menuArmed) { menuArmed = true; return; }
    if (dragSlider == 1) talk(SND_HEE);
    if (dragSlider == 0 && hit(t.x, t.y, PHONE_X, 0, PHONE_W, 38)) { dragSlider = 0; openPhone(); return; }
    if (dragSlider == 0) {
      int bw = (W - 28 - 18) / 4;
      int row = (t.y >= BTN_Y1 && t.y <= BTN_Y1 + BTN_H) ? 0 : ((t.y >= BTN_Y2 && t.y <= BTN_Y2 + BTN_H) ? 1 : -1);
      int col = (t.x - 14) / (bw + 6);
      if (row >= 0 && col >= 0 && col < 4) menuButton(row * 4 + col);
    }
    dragSlider = 0;
  }
  if (since(menuLastTouch) > 20000) closeMenu();
}

// ---------------------------------------------------------------- other screens
void drawClock(uint32_t now) {
  cv.fillSprite(C_BG);
  cv_bg = C_BG;
  Clock c = nowClock();
  drawMiniFace(W / 2, 40, 0.55f, sleeping ? 4 : 0, now);
  cv.setFont(&fonts::FreeSerifBold24pt7b);
  cv.setTextSize(2);
  cv.setTextColor(C_EYE);
  String t = pad2(c.h) + ":" + pad2(c.mi);
  cv.drawCentreString(t.c_str(), W / 2, 74);
  cv.setTextSize(1);
  cv.setFont(&fonts::FreeSerif12pt7b);
  cv.setTextColor(C_INK);
  const char* MON[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  String d = String(c.d) + " " + MON[(c.mo + 11) % 12];
  if (tempC > -50) d += "   " + String((int)roundf(tempC)) + " C" + (rainy() ? "  rain" : "");
  cv.drawCentreString(d.c_str(), W / 2, 186);
  drawTimerPill(now);
  drawBubble(now);
}

int todoPage = 0;
void drawTodo() {
  cv.fillSprite(C_PANEL);
  backButton();
  cv.setFont(&fonts::FreeSerifBold12pt7b);
  cv.setTextColor(C_EYE);
  cv.drawString("To-do", 90, 10);
  cv.setFont(&fonts::Font2);
  if (todoN == 0) {
    todoPage = 0;
    cv.setTextColor(C_DIM);
    cv.drawCentreString("Nothing here yet.", W / 2, 100);
    cv.drawCentreString(chatCan() ? "Say: add milk to my list at 6 pm" : "Add to-dos from the Mochi app.", W / 2, 122);
    return;
  }
  int pages = (todoN + 5) / 6;
  if (todoPage >= pages) todoPage = 0;
  if (pages > 1) button(W - 84, 8, 74, 30, (String(todoPage + 1) + "/" + String(pages) + "  >").c_str(), false);
  for (int k = 0; k < 6 && todoPage * 6 + k < todoN; k++) {
    int i = todoPage * 6 + k, y = 48 + k * 31;
    cv.fillRoundRect(10, y, W - 20, 27, 8, C_TRACK);
    cv.drawRoundRect(20, y + 6, 15, 15, 4, C_EYE);
    if (todos[i].done) cv.fillRoundRect(23, y + 9, 9, 9, 2, C_EYE);
    cv.setTextColor(todos[i].done ? C_DIM : C_INK);
    cv.setFont(&fonts::Font2);
    String at = todoWhen(todos[i], true);
    int aw = at.length() ? cv.textWidth(at.c_str()) + 14 : 0;
    cv.drawString(fitText(todos[i].text, W - 66 - aw).c_str(), 44, y + 5);
    if (aw) { cv.setTextColor(todos[i].done || (todos[i].ring & 2) ? C_DIM : C_EYE); cv.drawRightString(at.c_str(), W - 20, y + 5); }
  }
}
void todoTouch(const m5::touch_detail_t& t) {
  if (!tapEv) return;
  int tx = tapX, ty = tapY;
  if (hit(tx, ty, 10, 8, 64, 30)) { goFace(); return; }
  if (todoN > 6 && hit(tx, ty, W - 84, 4, 78, 38)) { todoPage = (todoPage + 1) % ((todoN + 5) / 6); return; }
  for (int k = 0; k < 6 && todoPage * 6 + k < todoN; k++) {
    int i = todoPage * 6 + k, y = 48 + k * 31;
    if (hit(tx, ty, 10, y, W - 20, 27)) {
      todos[i].done = !todos[i].done;
      if (todos[i].done) { CHIME_THEN(S_DONE, SND_DONE); happiness = clamp100(happiness + 3); bond = clamp100(bond + 0.5f); }
      saveLists();
    }
  }
}

void drawPlay() {
  cv.fillSprite(C_PANEL);
  backButton();
  cv.setFont(&fonts::FreeSerifBold12pt7b);
  cv.setTextColor(C_EYE);
  cv.drawString("Play", 90, 10);
  button(20, 50, W - 40, 40, "Rock, paper, scissors", true);
  button(20, 96, W - 40, 40, "Reflex tap", false);
  button(20, 142, W - 40, 40, "Magic 8-ball", false);
  button(20, 188, W - 40, 40, musicOn ? "Music (playing)" : "Music", false);
}
void playTouch(const m5::touch_detail_t& t) {
  if (!tapEv) return;
  int tx = tapX, ty = tapY;
  if (hit(tx, ty, 10, 8, 64, 30)) { goFace(); return; }
  if (hit(tx, ty, 20, 50, W - 40, 40)) { view = V_RPS; rpsMe = -1; }
  if (hit(tx, ty, 20, 96, W - 40, 40)) { view = V_REFLEX; reflexState = 0; }
  if (hit(tx, ty, 20, 142, W - 40, 40)) { view = V_EIGHT; eightAnswer = ""; }
  if (hit(tx, ty, 20, 188, W - 40, 40)) { if (musicOn) { goFace(); musicBarAt = millis(); } else musicDefault(true); }
}

const char* RPS[3] = {"Rock", "Paper", "Scissors"};
void drawRps(uint32_t now) {
  cv.fillSprite(C_PANEL);
  cv_bg = C_PANEL;
  backButton();
  cv.setFont(&fonts::Font2);
  cv.setTextColor(C_DIM);
  String sc = "you " + String(rpsWinsMe) + "  :  " + String(rpsWinsMochi) + " mochi";
  cv.drawRightString(sc.c_str(), W - 14, 16);
  int kind = 0;
  String line = "Pick one!";
  if (rpsMe >= 0) {
    int r = (rpsMe - rpsMochi + 3) % 3;     // 0 tie, 1 you win, 2 mochi wins
    kind = r == 0 ? 3 : (r == 1 ? 2 : 1);
    line = String("you: ") + RPS[rpsMe] + "   mochi: " + RPS[rpsMochi];
    cv.setFont(&fonts::FreeSerifBold12pt7b);
    cv.setTextColor(C_EYE);
    cv.drawCentreString(r == 0 ? "Tie!" : (r == 1 ? "You win!" : "Mochi wins!"), W / 2, 118);
  }
  drawMiniFace(W / 2, 74, 0.8f, kind, now);
  cv.setFont(&fonts::Font2);
  cv.setTextColor(C_INK);
  cv.drawCentreString(line.c_str(), W / 2, 148);
  int bw = (W - 40) / 3;
  for (int i = 0; i < 3; i++) button(14 + i * (bw + 6), 180, bw, 46, RPS[i], false);
}
void rpsTouch(const m5::touch_detail_t& t) {
  if (!tapEv) return;
  int tx = tapX, ty = tapY;
  if (hit(tx, ty, 10, 8, 64, 30)) { view = V_PLAY; return; }
  int bw = (W - 40) / 3;
  for (int i = 0; i < 3; i++) {
    if (hit(tx, ty, 14 + i * (bw + 6), 180, bw, 46)) {
      rpsMe = i; rpsMochi = random(0, 3);
      int r = (rpsMe - rpsMochi + 3) % 3;
      if (r == 1) { rpsWinsMe++; talk(SND_YOUWIN); }
      else if (r == 2) { rpsWinsMochi++; CHIME_THEN(S_WIN, SND_IWIN); }
      else talk(SND_TIE);
      happiness = clamp100(happiness + 2); bond = clamp100(bond + 0.3f);
      interact();
    }
  }
}

void drawReflex(uint32_t now) {
  cv.fillSprite(reflexState == 2 ? C_EYE : C_PANEL);
  cv_bg = reflexState == 2 ? C_EYE : C_PANEL;
  if (reflexState != 2) backButton();
  cv.setFont(&fonts::FreeSerifBold12pt7b);
  if (reflexState == 0) {
    drawMiniFace(W / 2, 90, 0.9f, 0, now);
    cv.setTextColor(C_EYE);
    cv.drawCentreString("Tap when my eyes pop open", W / 2, 150);
    cv.setFont(&fonts::Font2); cv.setTextColor(C_DIM);
    cv.drawCentreString("tap anywhere to start", W / 2, 184);
  } else if (reflexState == 1) {
    drawMiniFace(W / 2, 100, 0.9f, 4, now);
    cv.setTextColor(C_DIM);
    cv.drawCentreString("wait for it...", W / 2, 160);
  } else if (reflexState == 2) {
    cv.setTextColor(C_BG);
    cv.setFont(&fonts::FreeSerifBold24pt7b);
    cv.drawCentreString("TAP!", W / 2, 96);
  } else {
    drawMiniFace(W / 2, 80, 0.8f, reflexMs ? 1 : 3, now);
    cv.setTextColor(C_EYE);
    String r = reflexMs ? String(String(reflexMs) + " ms") : String("Too soon!");
    cv.drawCentreString(r.c_str(), W / 2, 132);
    cv.setFont(&fonts::Font2); cv.setTextColor(C_DIM);
    if (reflexBest) { String b = "best " + String(reflexBest) + " ms"; cv.drawCentreString(b.c_str(), W / 2, 164); }
    cv.drawCentreString("tap to play again", W / 2, 190);
  }
}
void reflexTouch(const m5::touch_detail_t& t, uint32_t now) {
  bool onBack = (reflexState == 0 || reflexState == 3);
  if (onBack && tapEv && hit(tapX, tapY, 10, 8, 64, 30)) { view = V_PLAY; return; }   // Back acts on release
  if (!t.wasPressed()) return;
  int tx = t.x, ty = t.y;
  if (onBack && hit(tx, ty, 10, 8, 64, 30)) return;
  if (reflexState == 0 || reflexState == 3) { reflexState = 1; reflexAt = now + random(1200, 4200); }
  else if (reflexState == 1) { reflexState = 3; reflexMs = 0; talk(SND_TOOSOON); }
  else if (reflexState == 2) {
    reflexMs = since(reflexAt); reflexState = 3;
    if (!reflexBest || reflexMs < reflexBest) { reflexBest = reflexMs; CHIME_THEN(S_WIN, SND_FAST); } else talk(SND_HAPPY);
    happiness = clamp100(happiness + 2); bond = clamp100(bond + 0.3f);
  }
  interact();
}

const char* EIGHT[12] = {"Yes!", "Definitely.", "Ask again later.", "Probably.", "Not today.",
                         "Without a doubt.", "Hmm, unlikely.", "Go for it!", "Maybe...", "No way!",
                         "Signs point to yes.", "Better not tell you now."};
void drawEight(uint32_t now) {
  cv.fillSprite(C_PANEL);
  cv_bg = C_PANEL;
  backButton();
  if (eightAnswer.length() == 0) {
    drawMiniFace(W / 2, 90, 0.8f, 0, now);
    cv.setFont(&fonts::FreeSerifBold12pt7b);
    cv.setTextColor(C_EYE);
    cv.drawCentreString("Ask a yes or no question", W / 2, 140);
    cv.setFont(&fonts::Font2); cv.setTextColor(C_DIM);
    cv.drawCentreString("then shake me", W / 2, 172);
  } else {
    drawMiniFace(W / 2, 70, 0.7f, 3, now);
    cv.setFont(&fonts::FreeSerifBold18pt7b);
    cv.setTextColor(C_EYE);
    drawWrapped(eightAnswer, W / 2, 150, W - 40, 34, 3);
    cv.setFont(&fonts::Font2); cv.setTextColor(C_DIM);
    cv.drawCentreString("shake again for another answer", W / 2, 212);
  }
}

// ---------------------------------------------------------------- phone app + Wi-Fi setup screen
void drawQr(const String& text, int x, int y, int size) {
  cv.fillRoundRect(x, y, size, size, 10, TFT_WHITE);
  cv.qrcode(text.c_str(), x + 8, y + 8, size - 16, 2);
}
void fitString(const String& t, int x, int y, int maxW) {   // shorten with "..." so it fits
  String s = t;
  while (s.length() > 1 && cv.textWidth(s.c_str()) > maxW) s.remove(s.length() - 1);
  if (s.length() < t.length() && s.length() > 3) { s.remove(s.length() - 3); s += "..."; }
  cv.drawString(s.c_str(), x, y);
}
void drawPhone(uint32_t now) {
  cv.fillSprite(C_PANEL);
  cv_bg = C_PANEL;
  backButton();
  bool appMode = netState == NS_UP && !changingWifi;
  cv.setFont(&fonts::FreeSerifBold12pt7b);
  cv.setTextColor(C_EYE);
  cv.drawString(appMode ? "Phone app" : (netState == NS_JOINING ? "Wi-Fi" : "Wi-Fi setup"), 88, 10);
  cv.setFont(&fonts::Font2);
  const int tx = 176, tw = W - tx - 8;
  if (appMode) {
    drawQr("http://" + ipStr + "/", 12, 50, 156);
    cv.setTextColor(C_INK);
    cv.drawString("Phone on the same", tx, 52);
    cv.drawString("Wi-Fi? Scan this,", tx, 68);
    cv.drawString("or open:", tx, 84);
    cv.setTextColor(C_EYE);
    cv.setFont(&fonts::FreeSansBold9pt7b);
    if (cv.textWidth(ipStr.c_str()) > tw) cv.setFont(&fonts::Font2);
    cv.drawString(ipStr.c_str(), tx, 104);
    cv.setFont(&fonts::Font2);
    cv.setTextColor(C_DIM);
    cv.drawString("or mochi.local", tx, 126);
    fitString("on " + joinSsid, tx, 150, tw);
    button(tx, 182, tw, 34, "Change Wi-Fi", false);
  } else if (netState == NS_JOINING) {
    cv.setTextColor(C_INK);
    int dots = (now / 400) % 4;
    String t = "Joining " + joinSsid;
    for (int i = 0; i < dots; i++) t += ".";
    cv.setFont(&fonts::FreeSansBold9pt7b);
    cv.drawCentreString(t.c_str(), W / 2, 80);
    cv.setFont(&fonts::Font2);
    cv.setTextColor(C_DIM);
    cv.drawCentreString("If it can't, Mochi opens its own", W / 2, 112);
    cv.drawCentreString("Wi-Fi so you can set it up.", W / 2, 128);
    button(60, 176, 200, 40, "Set up Wi-Fi now", true);
  } else {
    drawQr("WIFI:T:WPA;S:" + apName + ";P:" + apPass + ";;", 12, 50, 156);
    cv.setTextColor(C_INK);
    cv.drawString("1. Scan to join", tx, 50);
    cv.drawString("Mochi's Wi-Fi:", tx, 66);
    cv.setTextColor(C_EYE);
    cv.drawString(apName.c_str(), tx, 84);
    cv.drawString(("pass " + apPass).c_str(), tx, 100);
    cv.setTextColor(C_INK);
    cv.drawString("2. A page opens.", tx, 122);
    cv.drawString("Pick your Wi-Fi,", tx, 138);
    cv.drawString("type its password.", tx, 154);
    cv.setTextColor(C_DIM);
    cv.drawString("No page? Open", tx, 176);
    cv.drawString(WiFi.softAPIP().toString().c_str(), tx, 192);
    if (changingWifi) button(W - 84, 8, 74, 30, "Cancel", false);
    String st = "";
    uint16_t col = C_DIM;
    if (netState == NS_TRYNEW || pendAt) { st = "joining " + joinSsid + "..."; col = C_EYE; }
    else if (netWhy.length()) { st = netWhy; col = C_PINK; }
    if (st.length()) { cv.setTextColor(col); fitString(st, 12, 216, W - 24); }
  }
}
void openPhone() {
  closeMenu();
  interact();
  view = V_PHONE;
  if (netState == NS_UP && !changingWifi) talk(SND_HEREYOUGO);
  else if (netState != NS_JOINING) startSetup();
}
void phoneTouch() {
  if (!tapEv) return;
  if (hit(tapX, tapY, 10, 8, 64, 30)) { goFace(); return; }
  bool appMode = netState == NS_UP && !changingWifi;
  if (appMode && hit(tapX, tapY, 176, 182, W - 184, 34)) { startSetup(); return; }
  if (changingWifi && hit(tapX, tapY, W - 84, 8, 74, 30)) { apStop(); return; }
  if (netState == NS_JOINING && hit(tapX, tapY, 60, 176, 200, 40)) { startSetup(); return; }
}

void drawMsg(uint32_t now) {
  cv.fillSprite(C_BG);
  cv_bg = C_BG;
  drawMiniFace(W / 2, 46, 0.6f, 1, now);
  if (msgParty) drawPartyHat(W / 2 - 21, 26);
  cv.setFont(&fonts::Font2);
  cv.setTextColor(C_DIM);
  cv.drawCentreString(msgTitle.c_str(), W / 2, 82);
  cv.setFont(&fonts::FreeSerifBold12pt7b);
  cv.setTextColor(C_EYE);
  drawWrapped(msgText, W / 2, 150, W - 36, 28, 4);
  cv.setFont(&fonts::Font2);
  cv.setTextColor(C_DIM);
  cv.drawCentreString("tap to close", W / 2, H - 20);
}

// ---------------------------------------------------------------- face touch
int tapCount = 0;
uint32_t tapWindow = 0, lastPatSound = 0;
bool tDown = false, holdFired = false, patFired = false;
int tLastX = 0, tLastY = 0;
uint32_t tStart = 0;
float tDist = 0, patDist = 0;

void onTap() {
  interact();
  bond = clamp100(bond + 0.2f);
  if (alarmRinging) { stopAlarm(); return; }
  if (sleeping) { wake(); return; }
  uint32_t now = millis();
  if (now > tapWindow) { tapCount = 0; tapWindow = now + 2500; }
  tapCount++;
  happiness = clamp100(happiness + 1.5f);
  if (tapCount >= 7) { setEmo(E_ANGRY, 2000); talk(SND_HEY); say("hey!", 1500); happiness = clamp100(happiness - 4); tapCount = 0; }
  else if (tapCount >= 3) { setEmo(E_LAUGH, 1100); talk(SND_GIGGLE); }
  else { setEmo(E_SURPRISED, 450); boop(); }
}
void onPat() {
  interact();
  if (alarmRinging) { stopAlarm(); return; }
  if (sleeping) { sleeping = false; sleepWhy = SW_NONE; }
  happiness = clamp100(happiness + 6);
  bond = clamp100(bond + 0.5f);
  setEmo(E_LOVE, 2600);
  if (millis() - lastPatSound > 1500) { purr(); lastPatSound = millis(); }
}
void faceTouch(const m5::touch_detail_t& t, uint32_t now) {
  static bool down = false;
  static int lx = 0, ly = 0;
  static float travel = 0;
  static bool swallowTap = false;
  if (holdEv) { if (alarmRinging) stopAlarm(); else openMenu(); return; }
  if (listenState != LS_IDLE) { if (tapEv) listenCancel(); return; }   // a tap while listening cancels
  if (scene != SC_NONE) return;                        // enjoying a bath or a snack
  if (musicOn && tapEv && !alarmRinging) {             // a tap shows the music controls; buttons act while they show
    if (since(musicBarAt) < 6000) {
      if (hit(tapX, tapY, 16, H - 50, 82, 38)) { musicStep(-1); return; }
      if (hit(tapX, tapY, 106, H - 50, 108, 38)) { musicStop(); setEmo(E_HAPPY, 1200); return; }
      if (hit(tapX, tapY, 222, H - 50, 82, 38)) { musicStep(1); return; }
    }
    musicBarAt = millis();
    return;
  }
  if (t.isPressed() && !down && sleeping) { wake(); swallowTap = true; }      // any touch wakes Mochi
  if (t.isPressed()) {
    if (!down) { down = true; travel = 0; lx = t.x; ly = t.y; }
    else {
      float d = hypotf(t.x - lx, t.y - ly);
      if (d > 3) { travel += d; lx = t.x; ly = t.y; }    // ignore finger wobble
      if (travel > 90) { travel = 0; onPat(); }           // a real stroke
    }
  } else down = false;
  if (tapEv) { if (swallowTap) swallowTap = false; else onTap(); }
  if (!t.isPressed() && !tapEv) swallowTap = false;
}

// =====================================================================
//                         PHONE APP (web page)
// =====================================================================
// The phone app page, stored as plain text lines (no raw strings, so the Arduino IDE reads it safely)
const char APP_HTML[] PROGMEM =
  "<!DOCTYPE html>\n"
  "<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
  "<title>Mochi</title>\n"
  "<style>\n"
  ":root{--bg:#0c0a08;--card:rgba(255,255,255,.055);--line:rgba(255,201,77,.16);--gold:#ffc94d;--ink:#f4eee4;--dim:#a39b8e;--red:#ff6f8f}\n"
  "*{box-sizing:border-box;min-width:0}\n"
  "body{margin:0;background:radial-gradient(900px 520px at 50% -12%,#4a3412 0,#0c0a08 62%) fixed,#0c0a08;color:var(--ink);font:16px/1.5 -apple-system,system-ui,\"Segoe UI\",sans-serif;padding:0 14px 40px}\n"
  "h1{font:700 40px/1.05 Georgia,\"Times New Roman\",serif;color:var(--gold);margin:22px 0 2px}\n"
  "h2{font:700 20px/1.2 Georgia,serif;color:var(--gold);margin:0 0 12px}\n"
  ".sub{color:var(--dim);font-size:14px;margin-bottom:14px}\n"
  "nav{display:flex;gap:6px;overflow-x:auto;position:sticky;top:0;padding:10px 0;background:linear-gradient(#0c0a08 70%,transparent);z-index:2}\n"
  "nav button{flex:none}\n"
  ".card{background:var(--card);border:1px solid var(--line);border-radius:20px;padding:16px;margin:12px 0;backdrop-filter:blur(14px);-webkit-backdrop-filter:blur(14px)}\n"
  "button{font:inherit;color:var(--ink);background:rgba(255,255,255,.08);border:1px solid var(--line);border-radius:14px;padding:10px 14px;min-height:44px;cursor:pointer}\n"
  "button.on,button.pri{background:var(--gold);color:#1a1206;border-color:var(--gold);font-weight:600}\n"
  ".grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(96px,1fr));gap:8px}\n"
  ".row{display:flex;gap:8px;flex-wrap:wrap;align-items:center}\n"
  "input,textarea{font:inherit;font-size:16px;color:var(--ink);background:rgba(0,0,0,.35);border:1px solid var(--line);border-radius:12px;padding:10px 12px;min-height:44px}\n"
  "input[type=text],textarea{flex:1;width:100%}\n"
  "input[type=range]{width:100%;accent-color:var(--gold);padding:0;border:0;background:none}\n"
  ".bar{display:grid;grid-template-columns:84px 1fr 38px;gap:10px;align-items:center;margin:6px 0;font-size:14px}\n"
  ".track{height:10px;border-radius:6px;background:rgba(255,255,255,.08);overflow:hidden}\n"
  ".fill{height:100%;background:var(--gold);border-radius:6px}\n"
  "ul{list-style:none;padding:0;margin:8px 0 0}\n"
  "li{display:flex;gap:10px;align-items:center;padding:8px 0;border-top:1px solid var(--line)}\n"
  "li span{flex:1}\n"
  "li.done span{color:var(--dim);text-decoration:line-through}\n"
  ".x{min-height:36px;padding:4px 10px;color:var(--dim)}\n"
  ".sw{width:44px;height:44px;border-radius:50%;padding:0;border:2px solid transparent}\n"
  ".sw.on{border-color:var(--ink)}\n"
  ".big{font:700 26px/1.2 Georgia,serif;color:var(--gold)}\n"
  ".hide{display:none}\n"
  "small{color:var(--dim)}\n"
  "</style></head><body>\n"
  "<h1>Mochi</h1><div class=\"sub\" id=\"st\">connecting...</div>\n"
  "<nav id=\"tabs\"><button data-t=\"home\" class=\"on\">Home</button><button data-t=\"time\">Time</button><button data-t=\"lists\">Lists</button><button data-t=\"songs\">Songs</button><button data-t=\"mem\">Memory</button><button data-t=\"look\">Look</button><button data-t=\"msg\">Message</button></nav>\n"
  "\n"
  "<section id=\"home\">\n"
  " <div class=\"card\"><div class=\"big\" id=\"mood\">...</div><small id=\"age\"></small>\n"
  "  <div id=\"bars\"></div></div>\n"
  " <div class=\"card\"><h2>Take care</h2><div class=\"grid\">\n"
  "  <button class=\"pri\" onclick=\"act('feed')\">Feed</button><button onclick=\"act('clean')\">Clean</button>\n"
  "  <button onclick=\"act('nap')\">Nap</button><button onclick=\"act('wake')\">Wake up</button>\n"
  "  <button onclick=\"act('play')\">Games</button><button onclick=\"act('clock')\">Clock</button>\n"
  "  <button onclick=\"act('todo')\">Show to-do</button><button onclick=\"act('face')\">Face</button></div></div>\n"
  " <div class=\"card\"><h2>Music</h2><small id=\"mnow\"></small><div class=\"grid\" id=\"mus\"></div>\n"
  "  <div class=\"grid\"><button onclick=\"api('music?stop=1')\">Stop music</button><button onclick=\"api('music?next=1')\">Next</button></div></div>\n"
  " <div class=\"card\"><h2>Make Mochi feel</h2><div class=\"grid\" id=\"moods\"></div></div>\n"
  "</section>\n"
  "\n"
  "<section id=\"time\" class=\"hide\">\n"
  " <div class=\"card\"><h2>Timer</h2><div class=\"row\"><input id=\"tmin\" type=\"number\" min=\"1\" max=\"180\" value=\"10\" style=\"width:90px\"><small>minutes</small>\n"
  "  <button class=\"pri\" onclick=\"api('timer?min='+v('tmin'))\">Start</button><button onclick=\"api('timer?cancel=1')\">Cancel</button></div>\n"
  "  <div class=\"row\" style=\"margin-top:10px\"><button onclick=\"api('focus')\">Focus 25 + break 5</button></div><small id=\"tleft\"></small></div>\n"
  " <div class=\"card\"><h2>Wake-up alarm</h2><div class=\"row\"><input id=\"al\" type=\"time\" value=\"07:00\">\n"
  "  <button class=\"pri\" onclick=\"setAlarm(1)\">Set</button><button onclick=\"setAlarm(0)\">Turn off</button></div><small id=\"alst\"></small></div>\n"
  " <div class=\"card\"><h2>Reminders and alarms</h2><div class=\"row\"><input id=\"rt\" type=\"time\"><input id=\"rx\" type=\"text\" maxlength=\"60\" placeholder=\"Call the bank\"></div>\n"
  "  <div class=\"row\" style=\"margin-top:8px\"><button class=\"pri\" onclick=\"addRem()\">Add reminder</button><button id=\"rd\" onclick=\"this.classList.toggle('on')\">Every day</button><button id=\"rr\" onclick=\"this.classList.toggle('on')\">Ring like an alarm</button></div><ul id=\"rems\"></ul></div>\n"
  " <div class=\"card\"><h2>Healthy nudges</h2><div class=\"row\">\n"
  "  <button id=\"wat\" onclick=\"tog('water')\">Water every 90 min</button><button id=\"str\" onclick=\"tog('stretch')\">Stretch every 2 h</button></div>\n"
  "  <small>Only between 9 am and 9 pm.</small></div>\n"
  "</section>\n"
  "\n"
  "<section id=\"lists\" class=\"hide\">\n"
  " <div class=\"card\"><h2>To-do</h2><div class=\"row\"><input id=\"tx\" type=\"text\" maxlength=\"60\" placeholder=\"Buy groceries\"></div>\n"
  "  <div class=\"row\" style=\"margin-top:8px\"><input id=\"tw\" type=\"datetime-local\" aria-label=\"Remind me at\"><button id=\"tr\" onclick=\"this.classList.toggle('on')\">Ring like an alarm</button></div>\n"
  "  <div class=\"row\" style=\"margin-top:8px\"><button class=\"pri\" id=\"ta\" onclick=\"addTodo()\">Add</button><button id=\"tc\" class=\"hide\" onclick=\"editTodo(-1)\">Cancel</button><small>The time is optional. Mochi reminds you then.</small></div><ul id=\"todos\"></ul></div>\n"
  " <div class=\"card\"><h2>Birthdays</h2><div class=\"row\"><input id=\"bn\" type=\"text\" maxlength=\"20\" placeholder=\"Name\"><input id=\"bd\" type=\"date\"></div>\n"
  "  <div class=\"row\" style=\"margin-top:8px\"><button class=\"pri\" onclick=\"addBday()\">Add birthday</button></div><ul id=\"bdays\"></ul>\n"
  "  <small>Mochi tells you the day before at 10 am and celebrates on the day.</small></div>\n"
  "</section>\n"
  "\n"
  "<section id=\"songs\" class=\"hide\">\n"
  " <div class=\"card\"><h2>Your songs</h2><small id=\"snow\"></small>\n"
  "  <div class=\"row\" style=\"margin:10px 0\"><button class=\"pri\" onclick=\"$('sf').click()\">Add songs from this phone</button><button onclick=\"songs('play=any')\">Shuffle</button><button onclick=\"api('music?stop=1').then(loadSongs)\">Stop</button></div>\n"
  "  <input id=\"sf\" type=\"file\" accept=\".mp3,audio/mpeg\" multiple style=\"display:none\" onchange=\"sendSongs(this)\">\n"
  "  <div class=\"track hide\" id=\"spb\"><div class=\"fill\" id=\"spf\" style=\"width:0\"></div></div><small id=\"sjob\"></small>\n"
  "  <ul id=\"slist\"></ul></div>\n"
  " <div class=\"card\"><h2>From a link</h2><div class=\"row\"><input id=\"slk\" type=\"text\" placeholder=\"https://.../song.mp3\"><button onclick=\"addLink()\">Get it</button></div>\n"
  "  <small>A direct link to an .mp3 file. Spotify, Apple Music and YouTube links don't work: their songs are locked.</small></div>\n"
  " <div class=\"card\"><h2>From a computer</h2><small>Put the SD card in a computer, copy .mp3 files into the songs folder, and put the card back.</small>\n"
  "  <div class=\"row\" style=\"margin-top:10px\"><button onclick=\"songs('scan=1')\">Look at the card again</button></div></div>\n"
  "</section>\n"
  "\n"
  "<section id=\"mem\" class=\"hide\">\n"
  " <div class=\"card\"><h2>What Mochi calls you</h2><div class=\"row\"><input id=\"own\" type=\"text\" maxlength=\"24\" placeholder=\"Your name\"><button class=\"pri\" onclick=\"mem('name='+encodeURIComponent(v('own').trim()))\">Save</button></div></div>\n"
  " <div class=\"card\"><h2>What Mochi remembers</h2><div class=\"row\"><input id=\"nx\" type=\"text\" maxlength=\"120\" placeholder=\"My sister is called Mia\"><button class=\"pri\" onclick=\"addNote()\">Add</button></div>\n"
  "  <ul id=\"nlist\"></ul><small id=\"nst\"></small></div>\n"
  " <div class=\"card\"><h2>Night study</h2><small id=\"sst\"></small><div class=\"row\" style=\"margin-top:10px\"><button id=\"so\" onclick=\"mem('study='+(N.study.on?0:1))\">Ask me every evening</button><input id=\"sat\" type=\"time\" onchange=\"mem('sat='+v('sat'))\"></div><ul id=\"slog\"></ul></div>\n"
  " <div class=\"card\"><h2>Talking</h2><div class=\"row\"><button id=\"kl\" onclick=\"mem('keep='+(N.keep?0:1))\">Keep listening after a reply</button><button id=\"br\" onclick=\"mem('brief='+(N.brief?0:1))\">Morning brief</button></div></div>\n"
  "</section>\n"
  "\n"
  "<section id=\"look\" class=\"hide\">\n"
  " <div class=\"card\"><h2>Eye color</h2><div class=\"row\" id=\"cols\"></div>\n"
  "  <div class=\"row\" style=\"margin-top:10px\"><input id=\"cc\" type=\"color\" value=\"#ffc94d\" style=\"width:60px;padding:4px\"><button onclick=\"setCol(v('cc'))\">Use this color</button></div></div>\n"
  " <div class=\"card\"><h2>Face</h2><div class=\"grid\" id=\"faces\"></div></div>\n"
  " <div class=\"card\"><h2>Eye shape</h2><div class=\"grid\" id=\"shapes\"></div></div>\n"
  " <div class=\"card\"><h2>Sound and screen</h2>\n"
  "  <div class=\"bar\"><span>Volume</span><input id=\"vol\" type=\"range\" min=\"0\" max=\"255\" onchange=\"api('set?vol='+this.value)\"><span id=\"volv\"></span></div>\n"
  "  <div class=\"bar\"><span>Brightness</span><input id=\"bri\" type=\"range\" min=\"20\" max=\"255\" onchange=\"api('set?bri='+this.value)\"><span id=\"briv\"></span></div></div>\n"
  "</section>\n"
  "\n"
  "<section id=\"msg\" class=\"hide\">\n"
  " <div class=\"card\"><h2>Send Mochi a note</h2><textarea id=\"mt\" rows=\"3\" maxlength=\"120\" placeholder=\"Don't forget lunch!\"></textarea>\n"
  "  <div class=\"row\" style=\"margin-top:8px\"><button class=\"pri\" onclick=\"sendMsg()\">Send</button><small id=\"ms\"></small></div></div>\n"
  "</section>\n"
  "\n"
  "<p class=\"sub\" style=\"text-align:center;margin-top:18px\"><a href=\"/setup\" style=\"color:var(--dim)\">Wi-Fi and AI keys</a></p>\n"
  "<script>\n"
  "const $=id=>document.getElementById(id), v=id=>$(id).value;\n"
  "const MOODS=[\"happy\",\"excited\",\"love\",\"laugh\",\"curious\",\"surprised\",\"shy\",\"bored\",\"sad\",\"angry\",\"sleepy\",\"dizzy\",\"hungry\",\"wink\",\"yawn\",\"smug\",\"scared\",\"crying\",\"confused\",\"playing\",\"thinking\",\"talking\"];\n"
  "const COLS=[[\"#ffc94d\",\"Warm yellow\"],[\"#e2d7ff\",\"Lavender\"],[\"#8ff0d0\",\"Mint\"],[\"#ff9ec7\",\"Pink\"],[\"#8fd3ff\",\"Sky\"],[\"#ffffff\",\"White\"]];\n"
  "const FACES=[\"kitten\",\"bun\",\"classic\"];\n"
  "const SHAPES=[\"rounded\",\"round\",\"pill\",\"wide\",\"square\"];\n"
  "let S={};\n"
  "document.querySelectorAll('#tabs button').forEach(b=>b.onclick=()=>{\n"
  " document.querySelectorAll('#tabs button').forEach(x=>x.classList.toggle('on',x===b));\n"
  " ['home','time','lists','songs','mem','look','msg'].forEach(t=>$(t).classList.toggle('hide',t!==b.dataset.t));if(b.dataset.t==='songs')loadSongs();if(b.dataset.t==='mem')loadNotes();});\n"
  "async function api(p){try{const r=await fetch('/api/'+p);S=await r.json();render();}catch(e){$('st').textContent='Mochi is not reachable';}}\n"
  "function act(a){api('act?a='+a)}\n"
  "function el(tag,txt,cls){const e=document.createElement(tag);if(txt!=null)e.textContent=txt;if(cls)e.className=cls;return e}\n"
  "$('moods').append(...MOODS.map(m=>{const b=el('button',m);b.onclick=()=>api('emo?e='+m);return b}));\n"
  "$('cols').append(...COLS.map(([c,n])=>{const b=el('button','','sw');b.style.background=c;b.title=n;b.setAttribute('aria-label',n);b.dataset.c=c;b.onclick=()=>setCol(c);return b}));\n"
  "$('faces').append(...FACES.map((s,i)=>{const b=el('button',s);b.dataset.i=i;b.onclick=()=>api('set?face='+i);return b}));\n"
  "$('shapes').append(...SHAPES.map((s,i)=>{const b=el('button',s);b.dataset.i=i;b.onclick=()=>api('set?shape='+i);return b}));\n"
  "function setCol(c){api('set?color='+c.replace('#',''))}\n"
  "function setAlarm(on){const [h,m]=v('al').split(':');api('alarm?on='+on+'&h='+(+h)+'&m='+(+m))}\n"
  "function addRem(){const t=v('rt');if(!t||!v('rx').trim())return;const [h,m]=t.split(':');api('rem?h='+(+h)+'&m='+(+m)+'&daily='+($('rd').classList.contains('on')?1:0)+'&ring='+($('rr').classList.contains('on')?1:0)+'&t='+encodeURIComponent(v('rx')));$('rx').value='';$('rd').classList.remove('on');$('rr').classList.remove('on')}\n"
  "let TE=-1;\n"
  "function editTodo(i){TE=i;const t=i<0?{t:'',at:'',r:0}:S.todos[i];$('tx').value=t.t;$('tw').value=(t.at||'').startsWith('daily')?'':t.at||'';$('tr').classList.toggle('on',!!t.r);$('ta').textContent=i<0?'Add':'Save';$('tc').classList.toggle('hide',i<0);if(i>=0)$('tx').focus()}\n"
  "async function addTodo(){if(!v('tx').trim())return;const e=TE,d=e>=0&&(S.todos[e].at||'').startsWith('daily')&&!v('tw');await api('todo?'+(e>=0?'edit='+e+'&':'')+'add='+encodeURIComponent(v('tx'))+(v('tw')||(e>=0&&!d)?'&when='+encodeURIComponent(v('tw'))+'&ring='+($('tr').classList.contains('on')?1:0):''));editTodo(-1)}\n"
  "function addBday(){const d=v('bd');if(!d||!v('bn').trim())return;const p=d.split('-');api('bday?n='+encodeURIComponent(v('bn'))+'&m='+(+p[1])+'&d='+(+p[2]));$('bn').value=''}\n"
  "function tog(w){api('set?'+w+'='+(S[w]?0:1))}\n"
  "function sendMsg(){if(!v('mt').trim())return;api('msg?t='+encodeURIComponent(v('mt')));$('mt').value='';$('ms').textContent='Sent!';setTimeout(()=>$('ms').textContent='',2500)}\n"
  "function pad(n){return String(n).padStart(2,'0')}\n"
  "let N={},G={songs:[]},sending=false;\n"
  "async function get(p){try{const r=await fetch('/api/'+p);return await r.json()}catch(e){$('st').textContent='Mochi is not reachable';return null}}\n"
  "async function mem(p){const j=await get('notes?'+(p||''));if(!j)return;N=j;if(document.activeElement!==$('own'))$('own').value=N.name;\n"
  " $('kl').classList.toggle('on',!!N.keep);$('br').classList.toggle('on',!!N.brief);\n"
  " const T=N.study;$('so').classList.toggle('on',!!T.on);if(document.activeElement!==$('sat'))$('sat').value=T.at;$('sst').textContent=T.streak?T.streak+(T.streak==1?' night':' nights')+' in a row':'Mochi asks how it went and keeps count.';\n"
  " $('slog').replaceChildren(...T.log.map(x=>{const li=el('li');li.append(el('span',x.d+'  '+(x.y?'Studied':'Rested')+(x.t?': '+x.t:'')));return li}));\n"
  " $('nst').textContent=N.notes.length+' of '+N.max+'. Kept '+(N.card?'on the SD card':'inside the cube')+' as plain text, and sent to Groq when you chat.';\n"
  " $('nlist').replaceChildren(...N.notes.map((t,i)=>{const li=el('li');const x=el('button','Forget','x');x.onclick=()=>mem('del='+i);li.append(el('span',t),x);return li}))}\n"
  "function loadNotes(){mem('')}\n"
  "function addNote(){if(!v('nx').trim())return;mem('add='+encodeURIComponent(v('nx')));$('nx').value=''}\n"
  "async function songs(p){const j=await get('songs?'+(p||''));if(!j)return;G=j;\n"
  " $('snow').textContent=!G.card?'No SD card found.':G.now>=0?'Playing '+G.songs[G.now]:G.songs.length?G.songs.length+(G.songs.length==1?' song':' songs')+' on the card':'No songs yet. Add some .mp3 files.';\n"
  " if(!sending)$('sjob').textContent=G.err||G.job||'';\n"
  " $('slist').replaceChildren(...G.songs.map((t,i)=>{const li=el('li');const b=el('button','Play','x'+(G.now===i?' pri':''));b.onclick=()=>songs('play='+i);const x=el('button','Remove','x');x.onclick=()=>{if(confirm('Remove '+t+' from the card?'))songs('del='+i)};li.append(el('span',t),b,x);return li}));\n"
  " if(G.busy)setTimeout(loadSongs,1500)}\n"
  "function loadSongs(){songs('')}\n"
  "async function addLink(){if(!v('slk').trim())return;await songs('link='+encodeURIComponent(v('slk').trim()));if(!G.err){$('slk').value='';setTimeout(loadSongs,1200)}}\n"
  "async function sendSongs(inp){const fs=[...inp.files];if(!fs.length||sending)return;sending=true;$('spb').classList.remove('hide');let note='';\n"
  " for(const [k,f] of fs.entries()){let at=0,bad=0;\n"
  "  if(!/[.]mp3$/i.test(f.name)){note+=f.name+': only .mp3 files work. ';continue}\n"
  "  while(at<f.size){let j=null;\n"
  "   try{const r=await fetch('/api/song/put?n='+encodeURIComponent(f.name)+'&at='+at+'&total='+f.size,{method:'POST',headers:{'Content-Type':'application/octet-stream'},body:f.slice(at,at+65536)});j=await r.json()}catch(e){}\n"
  "   if(j&&j.ok){at+=65536;bad=0;const p=Math.min(100,Math.round(at/f.size*100));$('spf').style.width=p+'%';$('sjob').textContent='Song '+(k+1)+' of '+fs.length+': '+f.name+' '+p+'%'}\n"
  "   else{if(j&&j.err&&j.err!=='again'){note+=f.name+': '+j.err+' ';break}\n"
  "    if(++bad>4){note+=f.name+': the connection dropped. ';break}\n"
  "    if(j&&j.err==='again')at=j.at<=f.size?j.at:0;await new Promise(r=>setTimeout(r,800))}}}\n"
  " sending=false;inp.value='';$('spb').classList.add('hide');await songs('');if(note)$('sjob').textContent=note}\n"
  "function render(){\n"
  " $('st').textContent='Connected. '+S.time+(S.temp>-50?'  |  '+Math.round(S.temp)+' C':'');\n"
  " $('mood').textContent='Mochi is '+S.emo;\n"
  " $('mnow').textContent=S.music?('Playing '+(S.song||S.stations[S.si]+(S.title?'  |  '+S.title:''))):'Pick a station. Mochi will put on its headphones.';\n"
  " $('mus').replaceChildren(...S.stations.map((n,i)=>{const b=el('button',n,S.music&&S.si===i?'pri':'');b.onclick=()=>api('music?i='+i);return b}));\n"
  " $('age').textContent=S.age>=0?'Age: '+S.age+' days  |  battery '+S.batt+'%':'';\n"
  " const bars=[['Hunger',S.hunger],['Energy',S.energy],['Happy',S.happy],['Clean',S.clean],['Bond',S.bond]];\n"
  " $('bars').replaceChildren(...bars.map(([n,x])=>{const d=el('div',null,'bar');d.append(el('span',n));const t=el('div',null,'track'),f=el('div',null,'fill');f.style.width=Math.round(x)+'%';if(x<25)f.style.background='var(--red)';t.append(f);d.append(t,el('span',Math.round(x)));return d}));\n"
  " $('tleft').textContent=S.timer>0?(S.focus?'Focus running: ':'Timer running: ')+Math.floor(S.timer/60)+':'+pad(S.timer%60)+' left':'';\n"
  " $('alst').textContent=S.alarmOn?'Alarm set for '+pad(S.alarmH)+':'+pad(S.alarmM)+' every day':'Alarm is off';\n"
  " if(document.activeElement!==$('vol')){$('vol').value=S.vol;} $('volv').textContent=S.vol;\n"
  " if(document.activeElement!==$('bri')){$('bri').value=S.bri;} $('briv').textContent=S.bri;\n"
  " $('wat').classList.toggle('on',!!S.water);$('str').classList.toggle('on',!!S.stretch);\n"
  " document.querySelectorAll('.sw').forEach(b=>b.classList.toggle('on',b.dataset.c.toLowerCase()==('#'+S.color).toLowerCase()));\n"
  " document.querySelectorAll('#faces button').forEach(b=>b.classList.toggle('on',+b.dataset.i===S.face));\n"
  " document.querySelectorAll('#shapes button').forEach(b=>b.classList.toggle('on',+b.dataset.i===S.shape));\n"
  " $('todos').replaceChildren(...S.todos.map((t,i)=>{const li=el('li',null,t.d?'done':'');const c=el('button',t.d?'Undo':'Done','x');c.onclick=()=>api('todo?tog='+i);const x=el('button','Remove','x');x.onclick=()=>{editTodo(-1);api('todo?del='+i)};const e=el('button','Edit','x');e.onclick=()=>editTodo(i);const s=el('span',t.t);if(t.w){s.append(el('br'),el('small',(t.r?'Alarm ':'Reminder ')+t.w))}li.append(s,c,e,x);return li}));\n"
  " $('bdays').replaceChildren(...S.bdays.map((b,i)=>{const li=el('li');const x=el('button','Remove','x');x.onclick=()=>api('bday?del='+i);li.append(el('span',b.n+'  |  '+b.d+'/'+b.m),x);return li}));\n"
  " $('rems').replaceChildren(...S.rems.map((r,i)=>{const li=el('li');const x=el('button','Remove','x');x.onclick=()=>api('rem?del='+i);li.append(el('span',pad(r.h)+':'+pad(r.m)+'  '+r.t+(r.w||r.r?'  ('+[r.r?'alarm':'',r.w].filter(x=>x).join(', ')+')':'')),x);return li}));\n"
  "}\n"
  "api('state');setInterval(()=>{if(!sending)api('state')},4000);\n"
  "</script></body></html>\n";

#include "mochi_setup_page.h"   // the Wi-Fi and AI keys page (keep this file next to mochi.ino)

// ---------------------------------------------------------------- web api
String jsonEsc(const String& s) {
  String o;
  for (int i = 0; i < (int)s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += "\\n";
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o;
}
void sendState() {
  Clock c = nowClock();
  long left = mochiTimerEnd ? (long)(mochiTimerEnd - millis()) / 1000 : 0;
  if (left < 0) left = 0;
  char col[8]; snprintf(col, sizeof(col), "%06lX", (unsigned long)(eyeRGB & 0xFFFFFF));
  long age = (bornEpoch && c.ok) ? (long)((nowEpoch() - bornEpoch) / 86400) : -1;
  String j = "{";
  j += "\"emo\":\"" + String(EMO_NAMES[emo]) + "\",";
  j += "\"hunger\":" + String(hunger, 0) + ",\"energy\":" + String(energy, 0) + ",\"happy\":" + String(happiness, 0);
  j += ",\"clean\":" + String(cleanliness, 0) + ",\"bond\":" + String(bond, 0);
  j += ",\"vol\":" + String(volume) + ",\"bri\":" + String(brightness);
  j += ",\"color\":\"" + String(col) + "\",\"shape\":" + String(shapeIdx) + ",\"face\":" + String(faceStyle);
  j += ",\"timer\":" + String(left) + ",\"focus\":" + String(focusOn ? 1 : 0);
  j += ",\"alarmOn\":" + String(alarmOn ? 1 : 0) + ",\"alarmH\":" + String(alarmH) + ",\"alarmM\":" + String(alarmM);
  j += ",\"water\":" + String(waterOn ? 1 : 0) + ",\"stretch\":" + String(stretchOn ? 1 : 0);
  j += ",\"temp\":" + String(tempC, 1) + ",\"batt\":" + String(M5.Power.getBatteryLevel());
  j += ",\"age\":" + String(age);
  j += ",\"time\":\"" + pad2(c.h) + ":" + pad2(c.mi) + "\"";
  j += ",\"music\":" + String(musicOn ? 1 : 0) + ",\"si\":" + String((int)musicStation) + ",\"song\":\"" + (musicStation >= SONG_BASE ? jsonEsc(songName(musicStation - SONG_BASE)) : String("")) + "\",\"title\":\"" + jsonEsc(musicTitle()) + "\",\"stations\":[";
  for (int i = 0; i < NSTATIONS; i++) j += String(i ? "," : "") + "\"" + jsonEsc(STATIONS[i][0]) + "\"";
  j += "]";
  j += ",\"todos\":[";
  for (int i = 0; i < todoN; i++) j += String(i ? "," : "") + "{\"t\":\"" + jsonEsc(todos[i].text) + "\",\"d\":" + (todos[i].done ? "1" : "0") + (todos[i].day ? ",\"w\":\"" + todoWhen(todos[i], false) + "\",\"r\":" + String(todos[i].ring & 1) + ",\"at\":\"" + (todos[i].day == 1 ? "daily " : isoOf(todos[i].day) + "T") + pad2(todos[i].h) + ":" + pad2(todos[i].m) + "\"" : String("")) + "}";
  j += "],\"bdays\":[";
  for (int i = 0; i < bdayN; i++) j += String(i ? "," : "") + "{\"n\":\"" + jsonEsc(bdays[i].name) + "\",\"m\":" + String(bdays[i].m) + ",\"d\":" + String(bdays[i].d) + "}";
  j += "],\"rems\":[";
  for (int i = 0; i < remN; i++) j += String(i ? "," : "") + "{\"h\":" + String(rems[i].h) + ",\"m\":" + String(rems[i].m) + ",\"w\":\"" + dayWord(rems[i].day) + "\",\"r\":" + String(rems[i].ring ? 1 : 0) + ",\"t\":\"" + jsonEsc(rems[i].text) + "\"}";
  j += "]}";
  server.send(200, "application/json", j);
}

void setupServer() {
  server.on("/", []() {
    if (netState == NS_UP && !changingWifi) server.send_P(200, "text/html", APP_HTML);
    else server.send_P(200, "text/html", SETUP_HTML);  // not online yet: the Wi-Fi setup page
  });
  server.on("/app", []() { server.send_P(200, "text/html", APP_HTML); });
  server.on("/setup", []() { server.send_P(200, "text/html", SETUP_HTML); });
  server.on("/api/wifi", []() {
    const char* st = pendAt ? "trying" : netState == NS_UP ? "up" : netState == NS_TRYNEW ? "trying" : netState == NS_JOINING ? "joining" : "setup";
    String j = String("{\"state\":\"") + st + "\",\"ssid\":\"" + jsonEsc(joinSsid) + "\",\"ip\":\"" + (netState == NS_UP ? ipStr : String("")) +
               "\",\"why\":\"" + jsonEsc(netWhy) + "\",\"changing\":" + (changingWifi ? "1" : "0") + "}";
    server.send(200, "application/json", j);
  });
  server.on("/api/scan", []() {
    startScan();
    server.send(200, "application/json", String("{\"busy\":") + (scanBusy ? "1" : "0") + ",\"nets\":" + scanJson + "}");
  });
  server.on("/api/join", HTTP_POST, []() {
    String err = joinCheck(server.arg("s"), server.arg("p"));
    if (err.length()) { server.send(200, "application/json", "{\"ok\":0,\"err\":\"" + jsonEsc(err) + "\"}"); return; }
    joinLater(server.arg("s"), server.arg("p"));
    server.send(200, "application/json", "{\"ok\":1}");
  });
  server.on("/api/keys", []() { server.send(200, "application/json", keysJson()); });
  server.on("/api/keys/save", HTTP_POST, []() {
    if (keyBusy) { server.send(200, "application/json", keysJson("Mochi is checking the keys. Try again in a moment.")); return; }
    if (server.hasArg("clear")) {
      for (int i = 0; i < K_COUNT; i++) if (server.arg("clear") == KEY_NAME[i]) clearKey(i);
      server.send(200, "application/json", keysJson()); return;
    }
    String g = server.arg("g"), m = server.arg("m");
    g.trim(); m.trim();
    String err = g.length() ? keyCheckText(g) : String("");
    if (!err.length() && m.length()) err = keyCheckText(m);
    if (err.length()) { server.send(200, "application/json", keysJson(err)); return; }
    if (g.length()) setKey(K_GROQ, g);
    if (m.length()) setKey(K_GEMINI, m);
    startKeyCheck();
    server.send(200, "application/json", keysJson());
  });
  server.on("/api/keys/check", HTTP_POST, []() { startKeyCheck(); server.send(200, "application/json", keysJson()); });
  server.on("/api/state", []() { sendState(); });
  server.on("/api/music", []() {
    interact();
    if (server.hasArg("stop")) musicStop();
    else if (server.hasArg("next")) { if (musicOn) musicStep(1); else musicDefault(true); }
    else if (server.hasArg("i")) { songSeek = 0; musicPlay(server.arg("i").toInt(), !musicOn); }
    sendState();
  });
  server.on("/api/notes", []() {
    if (server.hasArg("add")) { if (noteAdd(server.arg("add"))) { notesSave(); say("noted!", 1800); talk(SND_OKAY); } }
    if (server.hasArg("del")) noteDel(server.arg("del").toInt());
    if (server.hasArg("name")) { ownerName = cleanText(server.arg("name"), 24); prefs.putString("name", ownerName); }
    if (server.hasArg("keep")) { keepListening = server.arg("keep") == "1"; prefs.putBool("keep", keepListening); }
    if (server.hasArg("study")) { studyOn = server.arg("study") == "1"; if (!studyOn) studyNext = 0; studySave(); }
    if (server.hasArg("sat")) { uint8_t h, m; uint32_t day; if (parseWhen(server.arg("sat"), h, m, day)) { studyH = h; studyM = m; studyOn = true; studySave(); } }
    if (server.hasArg("brief")) { briefOn = server.arg("brief") == "1"; prefs.putBool("brief", briefOn); }
    server.send(200, "application/json", notesJson());
  });
  server.on("/api/songs", []() {
    String err = "";
    if (server.hasArg("scan")) cardAgain();
    if (server.hasArg("play")) { interact(); if (server.arg("play") == "any") songsPlay("", !musicOn); else { songSeek = 0; musicPlay(SONG_BASE + server.arg("play").toInt(), !musicOn); } }
    if (server.hasArg("del")) { musicQuiet(); resumeWhat = -1; if (!songDelete(server.arg("del").toInt())) err = "That song is playing or can't be removed. Try again."; }
    if (server.hasArg("link") && !songFetch(server.arg("link"))) err = !cardOk ? "Mochi has no SD card." : songJobOn ? "One song at a time, please." : "That doesn't look like a link.";
    String j = String("{\"card\":") + (cardOk ? "1" : "0") + ",\"job\":\"" + jsonEsc(songJob) + "\",\"busy\":" + (songJobOn ? "1" : "0") + ",\"err\":\"" + jsonEsc(err) +
               "\",\"now\":" + String(musicOn && musicStation >= SONG_BASE ? musicStation - SONG_BASE : -1) + ",\"songs\":[";
    for (int i = 0; i < songN; i++) j += String(i ? "," : "") + "\"" + jsonEsc(songName(i)) + "\"";
    server.send(200, "application/json", j + "]}");
  });
  server.on("/api/song/put", HTTP_POST, []() {         // one piece of a song from the phone
    String name = cleanFileName(server.arg("n"));
    uint32_t at = server.arg("at").toInt(), total = server.arg("total").toInt();
    bool ok = pieceBuf && pieceN && songPiece(name, at, total, pieceBuf, pieceN);
    interact();
    if (ok) say(at + pieceN >= total ? "new song!" : "getting a song... " + String((int)((uint64_t)(at + pieceN) * 100 / max((uint32_t)1, total))) + "%", 2500);
    if (ok && at + pieceN >= total) { setEmo(E_EXCITED, 1800); if (!musicOn) talk(SND_NICE); }
    if ((!ok || at + pieceN >= total) && pieceBuf) { free(pieceBuf); pieceBuf = nullptr; }
    pieceN = 0;
    server.send(200, "application/json", String("{\"ok\":") + (ok ? "1" : "0") + ",\"at\":" + String(putAt) + ",\"err\":\"" + jsonEsc(putErr) + "\"}");
  }, []() {
    HTTPRaw& r = server.raw();
    if (r.status == RAW_START) { pieceN = 0; if (!pieceBuf) pieceBuf = (uint8_t*)ps_malloc(PIECE); }
    else if (r.status == RAW_WRITE && pieceBuf) { if (pieceN + r.currentSize <= PIECE) { memcpy(pieceBuf + pieceN, r.buf, r.currentSize); pieceN += r.currentSize; } }
    else if (r.status == RAW_ABORTED) pieceN = 0;
  });

  server.on("/api/act", []() {
    String a = server.arg("a");
    interact();
    if (a == "feed") feed();
    else if (a == "clean") wash();
    else if (a == "nap") { view = V_FACE; goSleep(SW_NAP); }
    else if (a == "wake") { if (sleeping) wake(); else goFace(); }
    else if (a == "play") { if (sleeping) wake(); view = V_PLAY; }
    else if (a == "clock") view = V_CLOCK;
    else if (a == "todo") view = V_TODO;
    else if (a == "face") goFace();
    sendState();
  });
  server.on("/api/emo", []() {
    String e = server.arg("e");
    for (int i = 0; i < E_COUNT; i++) {
      if (e == EMO_NAMES[i] && i != E_DOT && i != E_SLEEP) {
        if (sleeping) { sleeping = false; sleepWhy = SW_NONE; }
        view = V_FACE; interact();
        setEmo((Emo)i, 4000);
        emoVoice((Emo)i);
      }
    }
    sendState();
  });
  server.on("/api/set", []() {
    if (server.hasArg("vol")) { volume = constrain(server.arg("vol").toInt(), 0, 255); M5.Speaker.setVolume(volume); talk(SND_HEE); }
    if (server.hasArg("bri")) { brightness = constrain(server.arg("bri").toInt(), 20, 255); M5.Display.setBrightness(brightness); }
    if (server.hasArg("color")) { eyeRGB = strtoul(server.arg("color").c_str(), nullptr, 16) & 0xFFFFFF; C_EYE = rgbTo565(eyeRGB); goFace(); setEmo(E_HAPPY, 1500); }
    if (server.hasArg("face")) { faceStyle = constrain(server.arg("face").toInt(), 0, 2); goFace(); setEmo(E_HAPPY, 1500); }
    if (server.hasArg("shape")) { shapeIdx = constrain(server.arg("shape").toInt(), 0, 4); goFace(); setEmo(E_SURPRISED, 600); }
    if (server.hasArg("water")) { waterOn = server.arg("water").toInt(); lastWater = millis(); }
    if (server.hasArg("stretch")) { stretchOn = server.arg("stretch").toInt(); lastStretch = millis(); }
    saveState();
    sendState();
  });
  server.on("/api/timer", []() {
    if (server.hasArg("cancel")) { mochiTimerEnd = 0; focusOn = false; focusBreak = false; }
    else startTimer(constrain(server.arg("min").toInt(), 1, 180), false);
    sendState();
  });
  server.on("/api/focus", []() { startTimer(25, true); sendState(); });
  server.on("/api/alarm", []() {
    alarmOn = server.arg("on").toInt() == 1;
    if (server.hasArg("h")) alarmH = constrain(server.arg("h").toInt(), 0, 23);
    if (server.hasArg("m")) alarmM = constrain(server.arg("m").toInt(), 0, 59);
    if (!alarmOn && alarmRinging) stopAlarm();
    saveState();
    sendState();
  });
  server.on("/api/todo", []() {
    int at = server.hasArg("edit") ? (int)server.arg("edit").toInt() : -1;
    if (server.hasArg("add")) {
      if (at >= 0 && at < todoN) { String t = cleanText(server.arg("add"), TODO_LEN); if (t.length()) todos[at].text = t; }
      else { int k = todoAdd(server.arg("add"), &at); if (k == 1) { say("added to my list!", 2000); talk(SND_ADDED); } else if (k == 2) say("that's already there", 2500); }
    }
    if (server.hasArg("when") && at >= 0 && at < todoN) todoTime(at, server.arg("when"), server.arg("ring") == "1");
    if (server.hasArg("tog")) {
      int i = server.arg("tog").toInt();
      if (i >= 0 && i < todoN) { todos[i].done = !todos[i].done; if (todos[i].done) { CHIME_THEN(S_DONE, SND_DONE); goFace(); setEmo(E_EXCITED, 1500); } }
    }
    if (server.hasArg("del")) {
      int i = server.arg("del").toInt();
      if (i >= 0 && i < todoN) { for (int k = i; k < todoN - 1; k++) todos[k] = todos[k + 1]; todoN--; }
    }
    saveLists();
    sendState();
  });
  server.on("/api/bday", []() {
    if (server.hasArg("n") && bdayN < MAX_BDAY) {
      String n = cleanText(server.arg("n"), 20);
      int m = server.arg("m").toInt(), d = server.arg("d").toInt();
      if (n.length() && m >= 1 && m <= 12 && d >= 1 && d <= 31) { bdays[bdayN].name = n; bdays[bdayN].m = m; bdays[bdayN].d = d; bdayN++; }
    }
    if (server.hasArg("del")) {
      int i = server.arg("del").toInt();
      if (i >= 0 && i < bdayN) { for (int k = i; k < bdayN - 1; k++) bdays[k] = bdays[k + 1]; bdayN--; }
    }
    saveLists();
    sendState();
  });
  server.on("/api/rem", []() {
    if (server.hasArg("t")) {
      uint8_t h, m; uint32_t day;
      String w = pad2(constrain((int)server.arg("h").toInt(), 0, 23)) + ":" + pad2(constrain((int)server.arg("m").toInt(), 0, 59));
      if (parseWhen(server.arg("daily") == "1" ? "daily " + w : w, h, m, day) && remAdd(server.arg("t"), h, m, day, server.arg("ring") == "1")) say("I'll remind you!", 2000);
    }
    if (server.hasArg("del")) {
      int i = server.arg("del").toInt();
      if (i >= 0 && i < remN) { for (int k = i; k < remN - 1; k++) rems[k] = rems[k + 1]; remN--; }
    }
    saveLists();
    sendState();
  });
  server.on("/api/msg", []() {
    String t = server.arg("t");
    t.replace("\r", " "); t.replace("\n", " "); t.trim();
    if ((int)t.length() > 120) t = t.substring(0, 120);
    if (t.length()) showMessage("message", t, false, S_MSG, 5, SND_MSG);
    sendState();
  });
  server.onNotFound([]() {
    if (apOn) {                                        // phones check for a sign-in page this way: send them to setup
      String h = server.hostHeader(), me = WiFi.softAPIP().toString();
      if (h != me && h != ipStr && h != "mochi.local") {
        server.sendHeader("Location", "http://" + me + "/", true);
        server.send(302, "text/plain", "");
        return;
      }
    }
    server.send(404, "text/plain", "not found");
  });
  server.begin();
}

// =====================================================================
//                               INTRO
// =====================================================================
// ---------------------------------------------------------------- little habits
bool shadesOn(uint32_t now) { return !sleeping && emo == E_IDLE && listenState == LS_IDLE && sunny() && (now / 20000) % 4 == 1; }

// Upside down: "up" is learned while Mochi sits still, so it works however the cube is stood on the desk.
float upX = 0, upY = 0, upZ = 0;
bool upKnown = false, flipped = false;
uint32_t flipSince = 0, flipSaid = 0;
void flipTick(float ax, float ay, float az, uint32_t now) {
  float g = sqrtf(ax * ax + ay * ay + az * az);
  if (g < 0.8f || g > 1.2f) { flipSince = 0; return; }                 // being moved: wait until it settles
  ax /= g; ay /= g; az /= g;
  if (!upKnown) { upX = ax; upY = ay; upZ = az; upKnown = true; return; }
  float d = ax * upX + ay * upY + az * upZ;
  if (d > 0.9f && !flipped) { upX += (ax - upX) * 0.02f; upY += (ay - upY) * 0.02f; upZ += (az - upZ) * 0.02f; }
  bool canTalk = view == V_FACE && scene == SC_NONE && listenState == LS_IDLE && !alarmRinging;
  if (d < -0.6f) {
    if (!flipSince) flipSince = now;
    if (!flipped && since(flipSince) > 900 && canTalk) {
      flipped = true; flipSaid = now; interact();
      if (sleeping) { sleeping = false; sleepWhy = SW_NONE; }
      setEmo(E_SURPRISED, 1600); talk(SND_WHOA); say("I'm upside down!", 2200);
    } else if (flipped && since(flipSaid) > 7000 && canTalk) {
      flipSaid = now; setEmo(E_ANGRY, 1800); talk(SND_HMPH); say("other way up, please", 2200);
    }
  } else {
    flipSince = 0;
    if (flipped && d > 0.5f) { flipped = false; interact(); setEmo(E_HAPPY, 1800); talk(SND_THANKS); say("phew. thank you!", 2000); happiness = clamp100(happiness + 2); }
  }
}

// Good morning: once a day, when light comes back after a night's sleep.
bool sleptNight = false;
void goodMorning(const Clock& c) {
  mornDay = c.d; sleptNight = false;
  if (sleeping) { sleeping = false; sleepWhy = SW_NONE; }
  view = V_FACE; interact(); setEmo(E_EXCITED, 2600); talk(SND_YAWN, SND_HI);
  say(rainy() ? "morning! take an umbrella" : (weatherCode == 0 || weatherCode == 1) ? "good morning! it's sunny" : "good morning!", 3500);
  briefAt = millis() + 2500;
}
// The morning brief, spoken: the day, the weather, your to-dos and what's coming up today.
String briefLine(const Clock& c) {
  String s = "[cheerful] Good morning" + (ownerName.length() ? ", " + ownerName : String("")) + "! It's " + weekday(c) + ".";
  if (tempC > -50) s += " " + String((int)roundf(tempC)) + " degrees outside" + (rainy() ? ", and rainy! Umbrella!" : ".");
  String l = ""; int open = 0, said = 0;
  for (int i = 0; i < todoN; i++) if (!todos[i].done) { open++; if (said < 3 && s.length() + l.length() + todos[i].text.length() < 130) { l += (said ? ", " : "") + todos[i].text; if (todos[i].day == 1 || todos[i].day == dayKey(c.y, c.mo, c.d)) l += " at " + clock12(todos[i].h, todos[i].m); said++; } }
  if (open) s += " " + String(open) + (open == 1 ? " thing" : " things") + " to do" + (l.length() ? ": " + l : String("")) + (open > said && said ? "..." : ".");
  int best = -1;
  for (int i = 0; i < remN; i++) {
    bool today = rems[i].day <= 1 || rems[i].day == dayKey(c.y, c.mo, c.d);
    if (today && rems[i].h * 60 + rems[i].m > c.h * 60 + c.mi && (best < 0 || rems[i].h * 60 + rems[i].m < rems[best].h * 60 + rems[best].m)) best = i;
  }
  if (best >= 0 && s.length() + rems[best].text.length() < 165) s += " And at " + clock12(rems[best].h, rems[best].m) + ", " + rems[best].text + ".";
  if (!open && best < 0) s += " Nothing on your list... yay!";
  return s;
}
void briefTick(uint32_t now, const Clock& c) {
  if (!briefAt || now < briefAt) return;
  if (since(briefAt) > 60000 || !briefOn || !c.ok || !chatCan() || musicOn) { briefAt = 0; return; }
  if (listenState != LS_IDLE || M5.Speaker.isPlaying() || view != V_FACE) return;      // wait for a quiet moment
  briefAt = 0;
  chatSpeak(briefLine(c));
}

// Lonely: after two quiet hours in the daytime Mochi calls out, three times a day at most.
uint32_t lonelyAt = 0;
int lonelyDay = -1, lonelyN = 0;
void lonelyTick(uint32_t now, const Clock& c) {
  if (!c.ok || c.h < 10 || c.h >= 21 || sleeping || musicOn || alarmRinging || mochiTimerEnd || focusOn || listenState != LS_IDLE || scene != SC_NONE) return;
  if (view != V_FACE && view != V_CLOCK) return;
  if (c.d != lonelyDay) { lonelyDay = c.d; lonelyN = 0; }
  if (lonelyN >= 3 || since(lastInteract) < LONELY_MS || (lonelyAt && since(lonelyAt) < LONELY_MS)) return;
  lonelyAt = now; lonelyN++; view = V_FACE; setEmo(E_SAD, 3200); talk(SND_HELLO); say("anyone there?", 3000);
}

void runIntro(uint32_t now) {
  uint32_t t = now - introT0;
  eyeFade = min(1.0f, t / 450.0f);
  static int step = 0;
  if (t < 450) { emo = E_DOT; sGap.x = 0; }
  else if (step == 0) { step = 1; emo = E_SLEEP; }
  if (t > 850 && step == 1) { step = 2; emo = E_IDLE; sH.v += 10; }
  if (t > 1300 && step == 2) { step = 3; blink = 1; }
  if (t > 1650 && step == 3) { step = 4; tLookX = -28; }
  if (t > 2000 && step == 4) { step = 5; tLookX = 28; }
  if (t > 2350 && step == 5) { step = 6; tLookX = 0; tLookY = 0; blink = 1; }
  if (t > 2600 && step == 6) { step = 7; emo = E_HAPPY; talk(SND_HELLO); say("hi!", 1500); }
  if (t > 4000) {
    introDone = true;
    emo = baseEmo(); emoUntil = 0;
    nextLook = now + 1500; nextMicro = now + 8000;
    lastWater = lastStretch = now;
    if (!hadSaved && netState == NS_SETUP) { view = V_PHONE; interact(); }   // first time: show how to get Mochi online
  }
}

// =====================================================================
//                               SETUP
// =====================================================================
void setup() {
  auto cfg = M5.config();
  M5.begin(cfg);
#ifndef MOCHI_SIM
  Serial.setRxBufferSize(2048);                        // long test lines arrive whole
#endif
  Serial.begin(115200);
  Serial.printf("\n[mochi] %s starting\n", MOCHI_VERSION);
#ifndef MOCHI_SIM
  tlsMemInit();
#endif
  if (M5.Display.width() < M5.Display.height())
    M5.Display.setRotation((M5.Display.getRotation() + 1) & 3);
  W = M5.Display.width();
  H = M5.Display.height();

  prefs.begin("mochi", false);
  setClockFromUpload();
  loadState();
  loadKeys();
  ownerName = prefs.getString("name", OWNER_NAME);
  keepListening = prefs.getBool("keep", true);
  briefOn = prefs.getBool("brief", true);
#ifndef MOCHI_SIM
  wireSem = xSemaphoreCreateRecursiveMutex();
#endif

  C_BG     = M5.Display.color565(0, 0, 0);
  C_EYE    = rgbTo565(eyeRGB);
  C_WHITE  = M5.Display.color565(255, 248, 225);
  C_PINK   = M5.Display.color565(255, 120, 150);
  C_HEART  = M5.Display.color565(255, 95, 140);
  C_TONGUE = M5.Display.color565(255, 130, 150);
  C_TEAR   = M5.Display.color565(110, 190, 255);
  C_DIM    = M5.Display.color565(140, 140, 140);
  C_SHADE  = M5.Display.color565(46, 30, 16);
  C_SHINE  = M5.Display.color565(196, 150, 84);
  C_INK    = M5.Display.color565(235, 235, 235);
  C_PANEL  = M5.Display.color565(14, 12, 10);
  C_TRACK  = M5.Display.color565(55, 50, 44);
  C_HAT1   = M5.Display.color565(120, 110, 255);
  C_HAT2   = M5.Display.color565(255, 140, 180);
  C_UMB    = M5.Display.color565(110, 150, 255);
  C_WATER  = M5.Display.color565(150, 205, 255);
  C_FOAM   = M5.Display.color565(225, 235, 245);
  C_NORI   = M5.Display.color565(28, 52, 40);
  C_COOKIE = M5.Display.color565(214, 160, 92);
  C_CHIP   = M5.Display.color565(92, 56, 32);
  C_HP     = M5.Display.color565(255, 150, 190);
  C_HP2    = M5.Display.color565(120, 70, 100);

  M5.Display.fillScreen(C_BG);
  cv.setPsram(true);
  cv.createSprite(W, H);

  M5.Display.setBrightness(brightness);
  M5.Mic.end();
  M5.Speaker.begin();
  M5.Speaker.setVolume(volume);
  musOut.setup();                                      // before the first sound plays
  musOut.setMonitor(musMonitor, nullptr);
  musBufMem = ps_malloc(MUS_BUF);
  musCodecMem = malloc(MUS_CODEC);
  if (musBufMem && musCodecMem) xTaskCreatePinnedToCore(musicTask, "music", 4096, nullptr, 1, nullptr, PRO_CPU_NUM);

  ltrInit();
  randomSeed(esp_random());
  cardMount();
  notesLoad();
  studyLoad();
  wifiStart();
  voiceInit();                                         // loads the speech models in the background

  const Pose& d = POSES[E_DOT];
  springSnap(sW, d.w); springSnap(sH, d.h); springSnap(sRT, d.rt); springSnap(sRB, d.rb);
  springSnap(sLT, 0); springSnap(sTL, 0); springSnap(sY, 0); springSnap(sBlush, 0);
  springSnap(sMouth, 0); springSnap(sGap, 0);

  lastInteract = millis();
  introT0 = millis();
}

// =====================================================================
//                               LOOP
// =====================================================================
#ifndef MOCHI_SIM
// Type in the serial monitor to test without speaking:
//   say how was your day     Mochi answers as if it had heard that (all three Groq steps run)
//   net                      Wi-Fi signal and free memory
//   card / songs [name] / next / stop     the SD card and the songs on it
//   get <link to an .mp3>    download a song to the card (remove <name> takes one away)
//   note a | b | c / notes / forget a     things Mochi remembers
//   lists / brief            to-dos and reminders, the morning brief
//   study 22:00 / off / now  the evening study check-in (unstudy takes back the last entry)
//   look news / look web     answer live questions from headlines only, or with web search first
//   tls small / tls big      where secure connections keep their buffers
void serialTick() {
  static String line;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch != '\n' && ch != '\r') { if (line.length() < 1200) line += ch; continue; }
    line.trim();
    if (line == "net") netReport("now");
    else if (line == "card") { cardAgain(); Serial.printf("[card] %s, %u MB, %d songs, %d notes\n", cardOk ? "ready" : "not found", (unsigned)cardMB, songN, noteN); for (int i = 0; i < songN; i++) Serial.printf("  %d. %s\n", i + 1, songName(i).c_str()); }
    else if (line.startsWith("note ")) {                         // several at once: note one | two | three
      String r = line.substring(5) + "|";
      for (int a = 0, b; (b = r.indexOf('|', a)) >= 0; a = b + 1) noteAdd(r.substring(a, b));
      notesSave(); Serial.printf("[memory] %d notes\n", noteN);
    }
    else if (line == "notes") { for (int i = 0; i < noteN; i++) Serial.printf("  - %s\n", notes[i].c_str()); }
    else if (line.startsWith("name ")) { ownerName = cleanText(line.substring(5), 24); prefs.putString("name", ownerName); Serial.printf("[memory] name: %s\n", ownerName.c_str()); }
    else if (line.startsWith("get ")) Serial.println(songFetch(line.substring(4)) ? "[card] getting it" : "[card] can't get that now");
    else if (line == "songs" || line.startsWith("songs ")) Serial.println(songsPlay(line.substring(5), false) ? "[music] playing" : "[music] nothing found");
    else if (line.startsWith("remove ")) { int i = findByName(line.substring(7), songN, songName); musicQuiet(); Serial.println(i >= 0 && songDelete(i) ? "[card] removed" : "[card] not removed"); }
    else if (line == "music") Serial.printf("[music] %s: %s, %u frames played, loudness %.2f, carries on from %u\n", musicOn ? "on" : "off", musicName(musicStation).c_str(), (unsigned)musOut.getFrames(), (float)musicLevel, (unsigned)songAt.load());
    else if (line.startsWith("forget ")) { int i = noteFind(line.substring(7)); Serial.printf("[memory] %s\n", i < 0 ? "not found" : ("forgot: " + notes[i]).c_str()); noteDel(i); }
    else if (line.startsWith("study")) {                         // study 22:00 / study off / study now / study
      uint8_t h, m; uint32_t day; String w = line.substring(5); w.trim();
      if (w == "off") { studyOn = false; studySave(); } else if (w == "now") { studyOn = true; studyAsked = 0; studyTries = 0; studyNext = minuteNow(nowClock()); }
      else if (parseWhen(w, h, m, day)) { studyOn = true; studyH = h; studyM = m; studySave(); }
      Serial.printf("[study] %s\n", studyJson(nowClock()).c_str());
    }
    else if (line == "unstudy") { if (nightN) nightN--; studyAsked = 0; studySave(); Serial.printf("[study] %s\n", studyJson(nowClock()).c_str()); }
    else if (line == "look news" || line == "look web") { lookWeb = line == "look web"; Serial.printf("[look] web search %s\n", lookWeb ? "first" : "off"); }
    else if (line == "tap") { if (alarmRinging) stopAlarm(); }
    else if (line == "next") musicStep(1);
    else if (line == "stop") { resumeWhat = -1; musicStop(); }
    else if (line == "brief") Serial.println(chatSpeak(briefLine(nowClock())) ? briefLine(nowClock()).c_str() : "[chat] busy");
    else if (line == "lists") {
      for (int i = 0; i < todoN; i++) Serial.printf("  [%c] %s  %s\n", todos[i].done ? 'x' : ' ', todos[i].text.c_str(), todoWhen(todos[i], false).c_str());
      for (int i = 0; i < remN; i++) Serial.printf("  %s%s %s: %s\n", rems[i].ring ? "ALARM " : "", dayWord(rems[i].day).c_str(), clock12(rems[i].h, rems[i].m).c_str(), rems[i].text.c_str());
    }
    else if (line == "tls small" || line == "tls big") { if (!chatTaskRunning && !keyBusy) tlsBig = line == "tls big"; Serial.printf("[net] tls %s\n", tlsBig ? "big" : "small"); }
    else if (line.startsWith("say ")) {
      if (!chatCan() || listenState != LS_IDLE || chatTaskRunning || !introDone || alarmRinging) Serial.println("[chat] can't test now: busy, offline or no key");
      else {
        if (!recBuf) recBuf = (int16_t*)ps_malloc(REC_MAX * sizeof(int16_t));
        if (recBuf) {
          if (sleeping) wake();
          musicHold(); scene = SC_NONE; goFace(); followUp = false; followN = 0;
          recLen = 32000; memset(recBuf, 0, recLen * 2);       // two quiet seconds, so the upload is real too
          chatFallback = -1;
          chatTyped = line.substring(4);
          listenState = LS_CHAT; interact(); chatBegin();
        }
      }
    }
    line = "";
  }
}
#endif
void loop() {
#ifndef MOCHI_SIM
  serialTick();
#endif
  uint32_t frameStart = millis();
  M5.update();
  uint32_t now = millis();
  soundTick(now);
  wifiTick(now);

  if (!introDone) runIntro(now);
  sceneTick(now);
  listenTick(now);
  if (musicFailed.exchange(false)) { goFace(); setEmo(E_SAD, 2200); talk(SND_AWW); say(musicStation >= SONG_BASE ? "I can't play these songs" : "radio is not answering", 2500); }
  if (listenState == LS_IDLE) resumeTick(now);
  groqTick(now);

  // ---- needs ----
  static uint32_t lastNeeds = now;
  float dt = (now - lastNeeds) / 1000.0f;
  lastNeeds = now;
  hunger      = clamp100(hunger - dt * 0.00347f);
  happiness   = clamp100(happiness - dt * 0.00463f);
  cleanliness = clamp100(cleanliness - dt * 0.00116f);
  energy      = clamp100(energy + dt * (sleeping ? 0.0069f : -0.00174f));
  if (since(lastSave) > 60000) saveState();

  // ---- clock checks ----
  static int lastMin = -1;
  Clock c = nowClock();
  if (introDone && c.ok && c.mi != lastMin) { lastMin = c.mi; minuteChecks(c); }
  if (mochiTimerEnd && now >= mochiTimerEnd) timerDone();
  if (introDone) { briefTick(now, c); speakTick(); studyTick(c); }

  // ---- alarm ringing: louder and louder ----
  if (alarmRinging) {
    if (now >= alarmNextRing) {
      uint32_t secs = (since(alarmStart)) / 1000;
      uint8_t v = (uint8_t)min(220, (int)volume + (int)secs * 3);
      M5.Speaker.setVolume(max((uint8_t)40, v));
      static uint8_t ring = 0;
      if (ring++ % 2) PLAY(S_ALARM); else if (alarmText.length()) CHIME_THEN(S_ALARM, SND_HEY); else CHIME_THEN(S_ALARM, SND_WAKEUP);   // chime, then "wake up! wake up!"
      if (secs < 1) ring = 0;
      setEmo((secs / 4) % 2 ? E_SURPRISED : E_EXCITED, 0);
      alarmNextRing = now + 2500;
    }
    if (since(alarmStart) > 5UL * 60000UL) stopAlarm();
  }

  // ---- power button (short press) ----
  if (introDone && M5.BtnPWR.wasClicked()) {
    if (alarmRinging) stopAlarm();
    else if (view == V_MENU) closeMenu();
    else { if (sleeping) { sleeping = false; sleepWhy = SW_NONE; } openMenu(); menuArmed = true; }
    interact();
  }

  // ---- touch ----
  auto t = M5.Touch.getDetail();
  {
    static bool down = false, held = false;
    static int sx = 0, sy = 0;
    static uint32_t st = 0;
    static float moved = 0;
    tapEv = false; holdEv = false;
    fingerX = t.isPressed() ? t.x : -1;
    fingerY = t.isPressed() ? t.y : -1;
    if (t.isPressed()) {
      if (!down) { down = true; held = false; sx = t.x; sy = t.y; st = now; moved = 0; }
      else moved = max(moved, hypotf(t.x - sx, t.y - sy));
      if (!held && moved < 24 && since(st) > 1000) { held = true; holdEv = true; }
    } else if (down) {
      down = false;
      if (!held && moved < 40 && since(st) < 800) { tapEv = true; tapX = sx; tapY = sy; }
    }
    if (tapEv) Serial.printf("tap %d,%d\n", tapX, tapY);
    if (holdEv) Serial.printf("hold %d,%d\n", sx, sy);
  }
  if (introDone) {
    switch (view) {
      case V_FACE:   faceTouch(t, now); break;
      case V_MENU:   menuTouch(t); break;
      case V_CLOCK:  if (holdEv) openMenu(); else if (tapEv) { goFace(); setEmo(E_HAPPY, 1200); boop(); } break;
      case V_TODO:   if (holdEv) openMenu(); else todoTouch(t); break;
      case V_PLAY:   if (holdEv) openMenu(); else playTouch(t); break;
      case V_RPS:    rpsTouch(t); break;
      case V_REFLEX: reflexTouch(t, now); break;
      case V_EIGHT:  if (tapEv && hit(tapX, tapY, 10, 8, 64, 30)) view = V_PLAY; break;
      case V_MSG:    if (holdEv) openMenu(); else if (tapEv) { goFace(); setEmo(E_HAPPY, 1500); } break;
      case V_PHONE:  if (holdEv) openMenu(); else phoneTouch(); break;
    }
    if (t.isPressed()) interact();
  }
  if (view == V_REFLEX && reflexState == 1 && now >= reflexAt) { reflexState = 2; reflexAt = now; talk(SND_GO); }

  // ---- motion ----
  if (M5.Imu.update()) {
    auto d = M5.Imu.getImuData();
    float g = sqrtf(d.accel.x * d.accel.x + d.accel.y * d.accel.y + d.accel.z * d.accel.z);
    shake = shake * 0.88f + fabsf(g - 1.0f);
    tiltX = tiltX * 0.9f + d.accel.x * 0.1f;
    tiltY = tiltY * 0.9f + d.accel.y * 0.1f;
    if (introDone) flipTick(d.accel.x, d.accel.y, d.accel.z, now);
    if (introDone && shake > 2.6f) {
      shake = 0; interact();
      if (view == V_EIGHT) { eightAnswer = EIGHT[random(0, 12)]; talk(SND_WHOA); }
      else if (view == V_FACE) {
        if (alarmRinging) stopAlarm();
        if (sleeping) { sleeping = false; sleepWhy = SW_NONE; }
        setEmo(E_DIZZY, 3500); talk(SND_DIZZY);
      }
    }
  }

  // ---- light + proximity ----
  if (ltrOk && since(lastSensor) > 100) {
    lastSensor = now;
    proxNow = ltrProx();
    lightNow = ltrLight();
    if (proxBase < 0 && now > 3000) { proxBase = proxNow; lightBase = max(lightNow, 4); }
    if (proxBase >= 0 && introDone && view == V_FACE) {
      static uint32_t nearSince = 0;
      if (!isNear && proxNow > proxBase + 40) { isNear = true; nearSince = now; interact(); }
      else if (isNear && proxNow < proxBase + 15) {
        // gone again within half a second: that was a pat, not "listen to me"
        if (nearSince && !alarmRinging && listenState == LS_IDLE && scene == SC_NONE && !musicOn && !sleeping) onPat();
        isNear = false; lastNearEnd = now; nearSince = 0;
      }
      if (isNear && nearSince && since(nearSince) > 500 && !alarmRinging && listenState == LS_IDLE) { nearSince = 0; listenRequest(); }
    }
    bool dark = lightNow < max(2, lightBase / 6);
    if (dark) { if (!darkSince) darkSince = now; brightSince = 0; }
    else { if (!brightSince) brightSince = now; darkSince = 0; }
    if (introDone && !sleeping && !alarmRinging && !musicOn && (view == V_FACE || view == V_CLOCK) && dark && !isNear &&
        darkSince && since(darkSince) > 20000 && since(lastInteract) > 60000)
      goSleep(SW_DARK);
    if (sleeping && sleepWhy == SW_DARK && brightSince && since(brightSince) > 3000 && !isNight()) wake();
  }

  // ---- sleep / wake / clock by schedule ----
  if (introDone && !alarmRinging && !musicOn) {
    if (!sleeping && (view == V_FACE || view == V_CLOCK) && isNight() && since(lastInteract) > 180000) goSleep(SW_NIGHT);
    if (!sleeping && view == V_FACE && energy < 8 && since(lastInteract) > 60000) goSleep(SW_NAP);
    if (sleeping && sleepWhy == SW_NAP && energy >= 98) wake();
    if (sleeping && sleepWhy == SW_NIGHT) sleptNight = true;
    if (sleptNight && !isNight()) {                      // wait for light in the room, so a dark bedroom stays quiet
      bool light = !ltrOk || (brightSince && since(brightSince) > 3000);
      if (c.h >= 11) sleptNight = false;
      else if (c.ok && light && mornDay != c.d && (view == V_FACE || view == V_CLOCK)) goodMorning(c);
    }
    if (sleeping && sleepWhy == SW_NIGHT && c.h >= 11 && c.h < 23) wake();
    lonelyTick(now, c);
    if (!sleeping && view == V_FACE && since(lastInteract) > 180000 && !mochiTimerEnd && !(lonelyAt && since(lonelyAt) < 10000)) view = V_CLOCK;
    bool settingUp = view == V_PHONE && (netState != NS_UP || changingWifi) && since(lastInteract) < 600000;   // give Wi-Fi setup time
    if (view != V_FACE && view != V_CLOCK && view != V_MSG && !settingUp && since(lastInteract) > 90000) goFace();
  }

  if (musicOn && view == V_CLOCK) view = V_FACE;     // music: show the face with headphones

  // ---- emotion timeline + idle life ----
  if (introDone && !alarmRinging && scene == SC_NONE && listenState == LS_IDLE) {
    if (emoUntil && now > emoUntil) { emoUntil = 0; emo = baseEmo(); }
    if (!emoUntil) { Emo b = baseEmo(); if (b != emo) setEmo(b, 0); }
    if (musicOn && !emoUntil && view == V_FACE && now > nextMicro) {     // singing along now and then
      if (musicLevel > 0.03f && random(0, 3) == 0) { setEmo(E_VIBE, 2200); talk(SND_LALA); }
      nextMicro = now + random(20000, 45000);
    }
    if (!musicOn && !sleeping && !emoUntil && view == V_FACE && now > nextMicro) {
      int r = random(0, 12);
      if (r < 3) { tLookX = random(-34, 34); tLookY = random(-14, 14); nextLook = now + 2200; }
      else if (r == 3) { blink = 1; nextBlink = now + 180; }
      else if (r == 4) { setEmo(E_CURIOUS, 1600); if (random(0, 2)) talk(SND_HMM); }
      else if (r == 5) { if (energy < 60) { setEmo(E_YAWN, 1400); talk(SND_YAWN); } else { setEmo(E_WINK, 900); talk(SND_TEEHEE); } }
      else if (r == 6 && happiness > 60) { setEmo(E_HAPPY, 1400); talk(SND_HAPPY); }
      else if (r == 7) { setEmo(E_SHY, 1500); talk(SND_EEP); }
      else if (r == 8 && since(lastInteract) > 60000) { setEmo(E_PLAYALONE, 5000); talk(SND_GIGGLE); }
      else if (r == 9) { setEmo(E_SMUG, 1200); talk(SND_HEHHEH); }
      nextMicro = now + random(7000, 17000);
    }
  }

  // ---- blink + look ----
  if (!sleeping && now > nextBlink && emo != E_LOVE && emo != E_DIZZY) {
    blink = 1;
    nextBlink = now + random(2200, 5500);
    if (random(0, 4) == 0) nextBlink = now + 220;
  }
  blink = max(0.0f, blink - 0.22f);
  if (introDone && now > nextLook && emo != E_PLAYALONE) {
    float sc = (emo == E_SLEEPY || emo == E_BORED || emo == E_FOCUS) ? 0.4f : 1.0f;
    tLookX = random(-30, 31) * sc;
    tLookY = random(-12, 13) * sc;
    nextLook = now + random(900, 3600);
  }
  float gx = tLookX, gy = tLookY;
  if (emo == E_SHY)   { gx = -26; gy = 16; }
  if (emo == E_BORED) { gx = 30;  gy = 6; }
  if (emo == E_FOCUS) { gy = 10; }
  if (scene == SC_EAT) { gx = 0; gy = 16; }            // looking down at the food
  if (scene == SC_BATH) { gx = sinf(now / 300.0f) * 14; gy = -4; }
  if (scene == SC_DANCE) { gx = sinf(now / 250.0f) * 34; gy = -6; }
  if (listenState != LS_IDLE) { gx = 0; gy = -4; }
  if (sleeping)       { gx = 0;   gy = 0; }
  gx += -tiltX * 30; gy += tiltY * 18;
  lookX += (gx - lookX) * 0.3f;
  lookY += (gy - lookY) * 0.3f;

  // ---- springs ----
  const Pose& p = POSES[emo];
  const Shape& sh = SHAPES[shapeIdx];
  springTo(sW, p.w * S * sh.wm);
  springTo(sH, p.h * S * sh.hm);
  springTo(sRT, p.rt * S * sh.rm);
  springTo(sRB, (p.rb < p.rt ? p.rb * S : p.rb * S * sh.rm));   // keep the happy squish flat
  springTo(sLT, p.lt); springTo(sTL, p.tl); springTo(sY, p.y * S);
  springTo(sBlush, p.blush, 0.12f, 0.7f); springTo(sMouth, p.mouth);
  springTo(sGap, emo == E_DOT ? 0 : 150, 0.18f, 0.7f);

  // ---- draw ----
  switch (view) {
    case V_FACE:   drawFace(now); break;
    case V_MENU:   drawMenu(); break;
    case V_CLOCK:  drawClock(now); break;
    case V_TODO:   drawTodo(); break;
    case V_PLAY:   drawPlay(); break;
    case V_RPS:    drawRps(now); break;
    case V_REFLEX: drawReflex(now); break;
    case V_EIGHT:  drawEight(now); break;
    case V_MSG:    drawMsg(now); break;
    case V_PHONE:  drawPhone(now); break;
  }
  if (DEBUG_INFO) {
    cv.setFont(&fonts::Font0);
    cv.setTextColor(C_DIM);
    String dbg = String(MOCHI_VERSION) + " " + String((int)frameMs) + "ms touch:" + String((int)M5.Touch.getCount());
    if (fingerX >= 0) dbg += " " + String(fingerX) + "," + String(fingerY);
    cv.drawString(dbg.c_str(), 3, 3);
  }
  if (DEBUG_INFO && fingerX >= 0) {                     // show where Mochi feels your finger
    cv.drawCircle(fingerX, fingerY, 16, C_DIM);
    cv.drawCircle(fingerX, fingerY, 17, C_DIM);
  }
  if (!introDone) {
    cv.setFont(&fonts::Font2);
    cv.setTextColor(lerp565(C_BG, C_DIM, eyeFade));
    cv.drawCentreString(MOCHI_VERSION, W / 2, H - 20);
  }
  { WireLock l; cv.pushSprite(0, 0); }                 // the card shares these wires

  frameMs = frameMs * 0.95f + (millis() - frameStart) * 0.05f;
  uint32_t spent = millis() - frameStart;
  if (spent < 33) delay(33 - spent);
}
