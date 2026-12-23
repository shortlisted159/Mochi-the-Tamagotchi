// Mochi's SD card (keep this file next to mochi.ino)
//
//  What lives on the card:
//    any .mp3, in any folder      your songs ("play my songs")
//    /mochi/memory.txt            what you asked Mochi to remember, as plain text
//    /mochi/voice/                spoken lines Mochi has already made, so it doesn't make them twice
//  Everything still works without a card, except songs.
//
//  The card and the screen share the same wires inside the cube, so only one may use them at a time:
//  WireLock is held while drawing and while touching the card.
#pragma once

#ifndef MOCHI_SIM
SemaphoreHandle_t wireSem = nullptr;
struct WireLock {
  WireLock() { if (wireSem) xSemaphoreTakeRecursive(wireSem, portMAX_DELAY); }
  ~WireLock() { if (wireSem) xSemaphoreGiveRecursive(wireSem); }
};
#else
struct WireLock { WireLock() {} ~WireLock() {} };
#endif

bool cardOk = false;
uint32_t cardMB = 0;

// ---------------------------------------------------------------- songs
const int MAX_SONGS = 300, SONG_PATH = 160;
const int SONG_BASE = 1000;                  // musicStation 0.. = radio stations, 1000.. = songs from the card
char (*songPath)[SONG_PATH] = nullptr;       // in the big memory
uint16_t songOrder[MAX_SONGS];               // shuffled
int songN = 0, songSkipped = 0;
std::atomic<uint32_t> songSeek{0};           // start the next song this far in (to carry on after a chat)
std::atomic<uint32_t> songAt{0};             // where the last song was when it stopped

bool isMp3(const String& p) {
  String l = p; l.toLowerCase();
  return l.endsWith(".mp3");
}
String fileOf(const String& p) { int s = p.lastIndexOf('/'); return s < 0 ? p : p.substring(s + 1); }
String songName(int i) {                     // "/songs/My_song.mp3" -> "My song"
  if (i < 0 || i >= songN || !songPath) return "";
  WireLock l;
  String n = fileOf(String(songPath[i]));
  if (n.length() > 4) n = n.substring(0, n.length() - 4);
  n.replace("_", " ");
  return n;
}
void songShuffle() {
  for (int i = 0; i < songN; i++) songOrder[i] = i;
  for (int i = songN - 1; i > 0; i--) { int k = random(0, i + 1); uint16_t t = songOrder[i]; songOrder[i] = songOrder[k]; songOrder[k] = t; }
}
int songAfter(int i, int d) {                // the next or previous one in the shuffled order
  WireLock l;
  if (songN < 1) return -1;
  for (int k = 0; k < songN; k++) if (songOrder[k] == i) return songOrder[(k + d + songN) % songN];
  return songOrder[0];
}
bool songAdd(const String& path) {
  if (!songPath || songN >= MAX_SONGS || path.length() >= SONG_PATH) { songSkipped++; return false; }
  for (int i = 0; i < songN; i++) if (path == songPath[i]) return true;
  strlcpy(songPath[songN], path.c_str(), SONG_PATH);
  songOrder[songN] = songN;
  songN++;
  return true;
}
void songsIn(const String& dir, int depth) {
  File d = SD.open(dir.c_str());
  if (!d || !d.isDirectory()) return;
  for (;;) {
    bool isDir = false;
    String p = d.getNextFileName(&isDir);
    if (!p.length()) break;
    String n = fileOf(p);
    if (!n.length() || n[0] == '.') continue;                     // hidden files, and the "._song.mp3" copies a Mac leaves behind
    if (isDir) { if (depth < 3 && p != "/mochi" && n != "System Volume Information") songsIn(p, depth + 1); }
    else if (isMp3(n)) songAdd(p);
  }
  d.close();
}
void songsScan() {
  if (!songPath) songPath = (char (*)[SONG_PATH])ps_malloc((size_t)MAX_SONGS * SONG_PATH);
  WireLock l;
  songN = 0; songSkipped = 0;
  if (!cardOk || !songPath) return;
  songsIn("/", 0);
  songShuffle();
}

// ---------------------------------------------------------------- the card itself
bool cardMount() {
  WireLock l;
#ifndef MOCHI_SIM
  if (cardOk) SD.end();
  cardOk = false;
  int cs = M5.getPin(m5::pin_name_t::sd_spi_ss);
  if (cs < 0) cs = 4;
  SPI.begin(M5.getPin(m5::pin_name_t::sd_spi_sclk), M5.getPin(m5::pin_name_t::sd_spi_miso), M5.getPin(m5::pin_name_t::sd_spi_mosi), cs);
  cardOk = SD.begin(cs, SPI, 25000000) || SD.begin(cs, SPI, 8000000);
#else
  cardOk = SD.begin();
#endif
  if (cardOk) {
    cardMB = (uint32_t)(SD.cardSize() / (1024 * 1024));
    if (!SD.exists("/mochi")) SD.mkdir("/mochi");
    if (!SD.exists("/mochi/voice")) SD.mkdir("/mochi/voice");
    if (!SD.exists("/songs")) SD.mkdir("/songs");
    if (!SD.exists("/mochi/memory.txt") && SD.exists("/mochi/memory.new")) SD.rename("/mochi/memory.new", "/mochi/memory.txt");   // the power went out mid-save
  }
  songsScan();
  Serial.printf("[card] %s, %u MB, %d songs\n", cardOk ? "ready" : "not found", (unsigned)cardMB, songN);
  return cardOk;
}

// a song on the card, as the MP3 player wants it
class SongFile : public AudioFileSource {
  File f;
  uint32_t size = 0, pos = 0;
 public:
  SongFile(const char* path, uint32_t at) {
    WireLock l;
    f = SD.open(path);
    if (!f) return;
    size = f.size();
    uint8_t h[10];
    uint32_t start = 0;
    if (f.read(h, 10) == 10 && h[0] == 'I' && h[1] == 'D' && h[2] == '3')       // skip the tag (it can hold a big cover picture)
      start = 10 + (((uint32_t)(h[6] & 127) << 21) | ((uint32_t)(h[7] & 127) << 14) | ((uint32_t)(h[8] & 127) << 7) | (h[9] & 127));
    if (start >= size) start = 0;
    pos = at > start && at < size ? at : start;
    f.seek(pos);
  }
  ~SongFile() override { close(); }
  uint32_t read(void* data, uint32_t len) override {
    uint32_t got = 0;
    while (got < len) {                                            // small bites, so the face keeps moving
      WireLock l;
      if (!f) break;
      uint32_t want = min((uint32_t)4096, len - got);
      int n = f.read((uint8_t*)data + got, want);
      if (n <= 0) break;
      got += n;
      if ((uint32_t)n < want) break;
    }
    pos += got;
    return got;
  }
  uint32_t readNonBlock(void* data, uint32_t len) override { return read(data, len); }
  bool seek(int32_t p, int dir) override {
    WireLock l;
    if (!f) return false;
    uint32_t to = dir == SEEK_SET ? p : dir == SEEK_CUR ? pos + p : size + p;
    if (!f.seek(to)) return false;
    pos = to;
    return true;
  }
  bool close() override { WireLock l; if (f) f.close(); f = File(); return true; }
  bool isOpen() override { return (bool)f; }
  uint32_t getSize() override { return size; }
  uint32_t getPos() override { return pos; }
};

// ---------------------------------------------------------------- new songs: from the phone, in pieces, or from a link
// The phone sends 64 KB at a time, so Mochi's face keeps moving in between and a lost piece can be sent again.
const size_t PIECE = 64 * 1024;
uint8_t* pieceBuf = nullptr;
size_t pieceN = 0;
String putName, putErr;
uint32_t putAt = 0;                          // how much of the file is safely on the card
String cleanFileName(String n) {
  n = fileOf(n);
  String o;
  for (unsigned i = 0; i < n.length(); i++) {
    char c = n[i];
    if ((uint8_t)c < 32 || c == '"' || c == '*' || c == ':' || c == '<' || c == '>' || c == '?' || c == '\\' || c == '|' || c == '/') continue;
    o += c;
  }
  o.trim();
  while (o.length() && o[0] == '.') o = o.substring(1);
  if (o.length() > 100) { int cut = 96; while (cut > 0 && ((uint8_t)o[cut] & 0xC0) == 0x80) cut--; o = o.substring(0, cut) + ".mp3"; }   // never cut a letter in half
  return o;
}
bool looksMp3(const uint8_t* b, size_t n) {
  if (n < 4) return false;
  if (b[0] == 'I' && b[1] == 'D' && b[2] == '3') return true;
  for (size_t i = 0; i + 1 < n && i < 4096; i++) if (b[i] == 0xFF && (b[i + 1] & 0xE6) == 0xE2) return true;   // a layer 3 frame
  return false;
}
// write one piece; at the end the finished song gets its real name
bool songPiece(const String& name, uint32_t at, uint32_t total, const uint8_t* b, size_t n) {
  putErr = "";
  if (!cardOk) { putErr = "Mochi has no SD card."; return false; }
  if (!isMp3(name)) { putErr = "Only .mp3 files work."; return false; }
  if (songN >= MAX_SONGS) { putErr = "Mochi's song list is full."; return false; }
  WireLock l;
  if (at == 0) {
    if (!looksMp3(b, n)) { putErr = "This file isn't really an MP3."; return false; }
    if (SD.totalBytes() - SD.usedBytes() < (uint64_t)total + 1000000) { putErr = "The SD card is full."; return false; }
    putName = name; putAt = 0;
  } else if (name != putName || at != putAt) { putErr = "again"; return false; }
  File f = SD.open("/songs/.part", at == 0 ? FILE_WRITE : FILE_APPEND);
  if (!f) { putErr = "The SD card can't be written."; return false; }
  size_t w = f.write(b, n);
  f.close();
  if (w != n) { putErr = "The SD card can't be written."; putAt = 0; return false; }
  putAt = at + n;
  if (putAt >= total) {
    String path = "/songs/" + name;
    if (SD.exists(path.c_str())) SD.remove(path.c_str());
    if (!SD.rename("/songs/.part", path.c_str())) { putErr = "The SD card can't be written."; return false; }
    songAdd(path);
    putName = ""; putAt = 0;
    Serial.printf("[card] new song: %s\n", path.c_str());
  }
  return true;
}
bool songDelete(int i) {
  WireLock l;
  if (i < 0 || i >= songN || !cardOk) return false;
  if (!SD.remove(songPath[i])) return false;
  songsScan();
  return true;
}

String songJob;                              // what the phone shows while Mochi downloads a song from a link
volatile bool songJobOn = false;
#ifndef MOCHI_SIM
String jobUrl;
void songFetchTask(void* arg) {
  (void)arg;
  String url = jobUrl, name = url, err = "";
  int q = name.indexOf('?'); if (q > 0) name = name.substring(0, q);
  name = fileOf(name);
  name.replace("%20", " "); name.replace("+", " ");
  if (!isMp3(name)) name += ".mp3";
  name = cleanFileName(name);
  bool tls = url.startsWith("https://");
  NetworkClientSecure* cs = nullptr;
  NetworkClient* cp = nullptr;
  if (tls) { cs = new NetworkClientSecure(); cs->useBuiltinCACertBundle(); } else cp = new NetworkClient();
  {
    HTTPClient h;
    h.setTimeout(15000); h.setConnectTimeout(8000);
    h.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    uint8_t* buf = (uint8_t*)ps_malloc(PIECE);
    if (!buf) err = "Not enough memory right now.";
    else if (!h.begin(tls ? *(NetworkClient*)cs : *cp, url)) err = "That link doesn't work.";
    else {
      int code = h.GET(), len = h.getSize();
      if (code < 0) err = "Mochi can't reach that site from your Wi-Fi.";
      else if (code != 200) err = "That link doesn't work (" + String(code) + ").";
      else if (len <= 0 || len > 60 * 1024 * 1024) err = "That link isn't a song file.";
      else {
        NetworkClient* st = h.getStreamPtr();
        uint32_t at = 0; size_t n = 0;
        uint32_t quiet = millis();
        while (at + n < (uint32_t)len) {
          int a = st->available();
          if (a > 0) {
            int r = st->read(buf + n, min((size_t)a, PIECE - n));
            if (r > 0) { n += r; quiet = millis(); }
          } else { if (millis() - quiet > 15000 || !st->connected()) { err = "The download stopped halfway."; break; } vTaskDelay(2); }
          if (n == PIECE || at + n == (uint32_t)len) {
            if (!songPiece(name, at, len, buf, n)) { err = putErr; break; }
            at += n; n = 0;
            songJob = "Getting " + name + ": " + String((int)((uint64_t)at * 100 / len)) + "%";
          }
        }
      }
      h.end();
    }
    if (buf) free(buf);
  }
  delete cs; delete cp;
  songJob = err.length() ? err : "Added " + name;
  Serial.printf("[card] %s\n", songJob.c_str());
  songJobOn = false;
  vTaskDelete(NULL);
}
bool songFetch(const String& url) {
  if (songJobOn || !cardOk || !wifiUp || !(url.startsWith("http://") || url.startsWith("https://"))) return false;
  songJobOn = true; jobUrl = url; songJob = "Starting...";
  if (xTaskCreatePinnedToCore(songFetchTask, "getsong", 10240, nullptr, 1, nullptr, 0) != pdPASS) { songJobOn = false; songJob = "Not enough memory right now."; return false; }
  return true;
}
#else
bool songFetch(const String& url) { songJob = "Starting..."; return cardOk && url.startsWith("http"); }
#endif

// ---------------------------------------------------------------- spoken lines kept on the card
uint32_t lineKey(const String& s) { uint32_t h = 2166136261u; for (unsigned i = 0; i < s.length(); i++) h = (h ^ (uint8_t)s[i]) * 16777619u; return h; }
String linePath(const String& s) { char b[40]; snprintf(b, sizeof(b), "/mochi/voice/%08lx.pcm", (unsigned long)lineKey(s)); return String(b); }
bool lineLoad(const String& s, int16_t** pcm, size_t* n, uint32_t* rate) {
  if (!cardOk) return false;
  File f;
  uint32_t h[3] = {0, 0, 0};
  { WireLock l;
    String p = linePath(s);
    if (!SD.exists(p.c_str())) return false;
    f = SD.open(p.c_str());
    if (!f || f.read((uint8_t*)h, 12) != 12 || h[0] != 0x3143564D || h[2] == 0 || h[2] > 2000000 || f.size() != 12 + h[2] * 2) { if (f) f.close(); return false; } }
  int16_t* b = (int16_t*)ps_malloc(h[2] * 2);
  size_t got = 0, want = h[2] * 2;
  while (b && got < want) {
    WireLock l;
    int r = f.read((uint8_t*)b + got, min((size_t)8192, want - got));
    if (r <= 0) break;
    got += r;
  }
  { WireLock l; f.close(); }
  if (!b || got != want) { if (b) free(b); return false; }
  *pcm = b; *n = h[2]; *rate = h[1];
  return true;
}
void lineSave(const String& s, const int16_t* pcm, size_t n, uint32_t rate) {
  if (!cardOk || !n) return;
  File f;
  uint32_t h[3] = {0x3143564D, rate, (uint32_t)n};
  { WireLock l; f = SD.open(linePath(s).c_str(), FILE_WRITE); if (!f) return; f.write((const uint8_t*)h, 12); }
  for (size_t at = 0; at < n * 2;) {
    WireLock l;
    size_t k = min((size_t)8192, n * 2 - at);
    if (f.write((const uint8_t*)pcm + at, k) != k) break;          // a half-written file is noticed by its size and made again
    at += k;
  }
  WireLock l;
  f.close();
}
