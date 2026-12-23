// Mochi's AI chat (keep this file next to mochi.ino)
//
//  Hover a hand near Mochi (or menu > Talk) and speak. Known commands ("time to eat") still run
//  offline. Anything else goes to Groq when Mochi is online and has a Groq key:
//    1. your words are recorded on the cube and turned into text (Whisper)
//    2. a small AI model writes Mochi's reply as one short spoken line, with a feeling in
//       [brackets], fillers, stretched words and pauses ("[curious] Hmmmm... how was your day??"),
//       plus how Mochi's mood and needs change
//    3. Groq's expressive voice (Orpheus) speaks it, and the cube makes the voice smaller and
//       higher without changing its timing, so the pauses and stretches stay where they were
//  Free Groq accounts get about 100 replies a day. Mochi says so when it runs out.
#pragma once

enum ChatState { CH_IDLE, CH_WORKING, CH_READY, CH_SPEAKING, CH_FAIL };
std::atomic<int> chatState{CH_IDLE};
std::atomic<uint32_t> chatGen{0};
uint32_t chatT0 = 0, chatSpeakAt = 0, chatSpeakMs = 0;
bool chatTaskRunning = false;

// what the chat task hands back to the main loop
String chatHeard, chatSay, chatMoodName, chatAction;
int chatDelta[4] = {0, 0, 0, 0};           // happy, full, energy, clean
int16_t* chatPcm = nullptr;
size_t chatPcmLen = 0;
uint32_t chatRate = 24000;
String chatTyped;                          // "say ..." from the serial monitor, for testing without speaking
int chatFailCode = 0;                      // HTTP code or -1 no internet, -2 nothing heard, -3 reply unreadable, -4 no memory

// the last few lines, so Mochi remembers what you were talking about
const int CHAT_HIST = 3;
String histUser[CHAT_HIST], histMochi[CHAT_HIST];
int histN = 0;
uint32_t histAt = 0;

bool chatCan() { return wifiUp && groqKey().length() > 0; }

// ---------------------------------------------------------------- small JSON helpers
// find "key": "value" (or a number) after position `from`; handles \" \\ \n \uXXXX
bool jsonString(const String& src, const char* key, String& out, int from = 0) {
  String k = String("\"") + key + "\"";
  int i = src.indexOf(k, from);
  if (i < 0) return false;
  i += k.length();
  while (i < (int)src.length() && (src[i] == ' ' || src[i] == '\n' || src[i] == '\r' || src[i] == '\t')) i++;
  if (i >= (int)src.length() || src[i] != ':') return false;
  i++;
  while (i < (int)src.length() && (src[i] == ' ' || src[i] == '\n' || src[i] == '\r' || src[i] == '\t')) i++;
  if (i >= (int)src.length() || src[i] != '"') return false;
  i++;
  out = "";
  while (i < (int)src.length() && src[i] != '"') {
    char c = src[i++];
    if (c == '\\' && i < (int)src.length()) {
      char e = src[i++];
      if (e == 'n') out += ' ';
      else if (e == 't') out += ' ';
      else if (e == 'u' && i + 4 <= (int)src.length()) {
        long u = strtol(src.substring(i, i + 4).c_str(), nullptr, 16);
        i += 4;
        if (u == 0x2019 || u == 0x2018) out += '\'';
        else if (u == 0x201C || u == 0x201D) out += '"';
        else if (u == 0x2026) out += "...";
        else if (u == 0x2014 || u == 0x2013) out += ", ";
        else if (u < 0x80) out += (char)u;
      } else out += e;
    } else out += c;
  }
  return true;
}
bool jsonNumber(const String& src, const char* key, int& out) {
  String k = String("\"") + key + "\"";
  int i = src.indexOf(k);
  if (i < 0) return false;
  i = src.indexOf(':', i + k.length());
  if (i < 0) return false;
  i++;
  while (i < (int)src.length() && (src[i] == ' ' || src[i] == '"')) i++;
  if (i >= (int)src.length() || !(isdigit((unsigned char)src[i]) || src[i] == '-' || src[i] == '+')) return false;
  out = src.substring(i).toInt();
  return true;
}

// ---------------------------------------------------------------- how a reply should sound
// Orpheus reads [feelings] in brackets, "..." as a pause and commas as breaths. This keeps the
// line inside its 200-character limit, tidies punctuation and adds a feeling if the AI forgot one.
const char* moodDirection(const String& mood) {
  if (mood == "excited") return "[excited]";
  if (mood == "love") return "[warm]";
  if (mood == "laugh") return "[giggling]";
  if (mood == "curious") return "[curious]";
  if (mood == "surprised") return "[gasp]";
  if (mood == "shy") return "[shy]";
  if (mood == "smug") return "[playful]";
  if (mood == "sad" || mood == "crying") return "[sad]";
  if (mood == "angry") return "[grumpy]";
  if (mood == "scared") return "[whisper]";
  if (mood == "sleepy") return "[sleepy]";
  if (mood == "confused") return "[puzzled]";
  if (mood == "bored") return "[bored]";
  return "[cheerful]";
}
String shapeSpeech(const String& in, const String& mood) {
  String s;
  for (unsigned i = 0; i < in.length(); i++) {
    char c = in[i];
    if ((uint8_t)c >= 0x80) continue;                       // emoji and other symbols the voice would spell out
    if (c == '*' || c == '_' || c == '#' || c == '~' || c == '`') continue;
    if (c == '\n' || c == '\t' || c == '\r') c = ' ';
    s += c;
  }
  String o;                                                  // tidy runs: at most two ? or !, "..." for longer dots, single spaces
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    int n = o.length();
    if (c == ' ' && (n == 0 || o[n - 1] == ' ')) continue;
    if ((c == '?' || c == '!') && n >= 2 && (o[n - 1] == '?' || o[n - 1] == '!') && (o[n - 2] == '?' || o[n - 2] == '!')) continue;
    if (c == '.' && n >= 3 && o[n - 1] == '.' && o[n - 2] == '.' && o[n - 3] == '.') continue;
    o += c;
  }
  o.trim();
  if (!o.startsWith("[")) o = String(moodDirection(mood)) + " " + o;
  if (o.length() > 196) {                                    // cut at the last sentence end that fits, else at a space
    int cut = -1;
    for (int i = 195; i > 40; i--) if (o[i] == '.' || o[i] == '!' || o[i] == '?') { cut = i + 1; break; }
    if (cut < 0) { cut = o.lastIndexOf(' ', 195); if (cut < 0) cut = 195; }
    o = o.substring(0, cut);
    o.trim();
  }
  return o;
}

// ---------------------------------------------------------------- what Mochi knows when it answers
String needWord(float v, const char* hi, const char* mid, const char* lo, const char* vlo) {
  return v > 70 ? hi : v > 40 ? mid : v > 20 ? lo : vlo;
}
String chatContext() {
  Clock c = nowClock();
  const char* part = c.h < 5 ? "the middle of the night" : c.h < 12 ? "morning" : c.h < 17 ? "afternoon" : c.h < 21 ? "evening" : "night";
  char hm[8]; snprintf(hm, sizeof(hm), "%02d:%02d", c.h, c.mi);
  String s = "";
  if (c.ok) {                                                // the date, so Mochi can answer "what day is it?"
    static const char* const WD[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char* const MO[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    static const int8_t T[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    int y = c.y - (c.mo < 3 ? 1 : 0), mo = constrain(c.mo, 1, 12);
    s += String("Today is ") + WD[(y + y / 4 - y / 100 + y / 400 + T[mo - 1] + c.d) % 7] + ", " + String(c.d) + " " + MO[mo - 1] + " " + String(c.y) + ". ";
  }
  s += String("It is ") + part + ", " + hm + ". You feel " + EMO_NAMES[emo] + ". ";
  s += "Tummy: " + needWord(hunger, "full", "fine", "hungry", "starving") + ". ";
  s += "Energy: " + needWord(energy, "lots", "okay", "low", "exhausted") + ". ";
  s += "Happiness: " + needWord(happiness, "very happy", "okay", "a bit sad", "very sad") + ". ";
  s += "Cleanliness: " + needWord(cleanliness, "squeaky clean", "fine", "a bit grubby", "very dirty") + ". ";
  s += "Bond with your human: " + needWord(bond, "best friends", "close", "getting to know each other", "new friends") + ". ";
  if (musicOn) s += "Music is playing. ";
  if (tempC > -50) s += "Outside: " + String((int)roundf(tempC)) + " C" + (rainy() ? ", raining" : "") + ". ";
  if (isBirthdayToday(nullptr)) s += "Today is someone's birthday! ";
  return s;
}
String chatSystemPrompt() {
  String who = strlen(OWNER_NAME) ? String(OWNER_NAME) : String("your human");
  String p =
    "You are Mochi, a tiny, sweet desk pet who lives in a little cube on " + who + "'s desk. "
    "You are curious, a bit dramatic, loyal and playful. You sulk when ignored but always forgive. "
    "You love snacks, baths, music and being patted. You never say you are an AI or a robot assistant. "
    "Right now: " + chatContext() +
    "\nReply to what you hear with ONE short spoken line, like a small, cute creature talking: simple words, "
    "warm and playful, at most two short sentences, under 150 characters. Ask a little question back sometimes.\n"
    "Make it sound alive when spoken aloud:\n"
    "- Start with one feeling in square brackets, like [cheerful], [excited], [curious], [warm], [playful], [sleepy], [sad], [whisper], [giggling] or [singsong]. You may add one more before a later part.\n"
    "- Use natural sounds and stretched words where they fit: hmmm, ooh, aww, yaaay, sooo, heehee, oh nooo, mmm.\n"
    "- Use ... for a thinking pause and commas for small breaths. End questions with ?, or ?? when extra curious or excited.\n"
    "- No emojis, no lists, nothing in asterisks.\n"
    "- Let your needs show: hungry, sleepy or grubby Mochi says so.\n"
    "- If they ask the day, date, time or weather, say the real answer from above, clearly and first. If you don't know something, say so.\n"
    "Answer only with JSON: {\"say\": the line, \"mood\": one of happy, excited, love, laugh, curious, surprised, shy, smug, sad, crying, angry, scared, sleepy, confused, bored, idle, "
    "\"happy\": -10 to 10, \"full\": -10 to 10, \"energy\": -10 to 10, \"clean\": -10 to 10, "
    "\"action\": one of none, feed, bath, sleep, dance, music, stop_music, clock, timer_N where N is minutes}.\n"
    "happy goes up when they are kind, play or praise you, and down when they are mean. Use an action only when they clearly ask for it; "
    "feed and bath also make you happy, so give them a happy reply.\n"
    "Example: {\"say\":\"[curious] Hmmmm... how was your day??\",\"mood\":\"curious\",\"happy\":2,\"full\":0,\"energy\":0,\"clean\":0,\"action\":\"none\"}";
  return p;
}
String chatRequestJson(const String& heard, const char* model) {
  String j = String("{\"model\":\"") + model + "\",\"temperature\":0.9,\"max_completion_tokens\":700,"
             "\"reasoning_effort\":\"low\",\"include_reasoning\":false,\"response_format\":{\"type\":\"json_object\"},\"messages\":[";
  j += "{\"role\":\"system\",\"content\":\"" + jsonEsc(chatSystemPrompt()) + "\"}";
  bool fresh = since(histAt) < 600000;                       // forget the conversation after 10 quiet minutes
  for (int i = 0; fresh && i < histN; i++) {
    j += ",{\"role\":\"user\",\"content\":\"" + jsonEsc(histUser[i]) + "\"}";
    j += ",{\"role\":\"assistant\",\"content\":\"" + jsonEsc(histMochi[i]) + "\"}";
  }
  j += ",{\"role\":\"user\",\"content\":\"" + jsonEsc(heard) + "\"}]}";
  return j;
}
void remember(const String& heard, const String& reply) {
  if (since(histAt) >= 600000) histN = 0;
  if (histN == CHAT_HIST) { for (int i = 1; i < CHAT_HIST; i++) { histUser[i - 1] = histUser[i]; histMochi[i - 1] = histMochi[i]; } histN--; }
  histUser[histN] = heard; histMochi[histN] = reply; histN++;
  histAt = millis();
}
// read the AI's JSON reply into chatSay / chatMoodName / chatDelta / chatAction
bool parseReply(const String& content) {
  String say;
  if (!jsonString(content, "say", say) || !say.length()) return false;
  String mood = "happy", action = "none";
  jsonString(content, "mood", mood);
  jsonString(content, "action", action);
  const char* keys[4] = {"happy", "full", "energy", "clean"};
  for (int i = 0; i < 4; i++) { int v = 0; if (jsonNumber(content, keys[i], v)) chatDelta[i] = constrain(v, -10, 10); else chatDelta[i] = 0; }
  mood.toLowerCase(); action.toLowerCase();
  chatMoodName = mood; chatAction = action;
  chatSay = shapeSpeech(say, mood);
  return true;
}

// ---------------------------------------------------------------- making the voice smaller (timing kept)
// WSOLA: stretches the sound longer by `f` without changing its pitch, picking each slice where it
// lines up best with the last one. Played back `f` times faster, the voice comes out higher and
// smaller, and every pause and stretched "hmmmm" lasts as long as before.
size_t stretchKeepPitch(const int16_t* x, size_t n, float f, int16_t* y, size_t ymax, int sr) {
  const int Wn = sr * 30 / 1000, Hs = Wn / 2, Ha = max(1, (int)(Hs / f)), D = sr * 8 / 1000;
  if (n < (size_t)(Wn + 2 * D) || !y) { size_t m = min(n, ymax); if (y) memcpy(y, x, m * 2); return m; }
  float* win = (float*)malloc(Wn * sizeof(float));
  float* acc = (float*)ps_malloc((ymax + Wn) * sizeof(float));
  if (!win || !acc) { if (win) free(win); if (acc) free(acc); size_t m = min(n, ymax); memcpy(y, x, m * 2); return m; }
  for (int i = 0; i < Wn; i++) win[i] = 0.5f - 0.5f * cosf(2 * (float)M_PI * i / Wn);   // periodic Hann: halves overlap to 1
  memset(acc, 0, (ymax + Wn) * sizeof(float));
  long prev = 0;
  size_t out = 0;
  // the search runs in the fast memory with whole numbers: a coarse look every 6 samples, then a fine one around the best
  const int L = 2 * D + 2 + Wn;
  int16_t* seg = (int16_t*)malloc(L * 2);
  int16_t* ref = (int16_t*)malloc((Wn / 4 + 1) * 2);
  if (!seg || !ref) { free(seg); free(ref); free(win); free(acc); size_t m = min(n, ymax); memcpy(y, x, m * 2); return m; }
  for (long k = 0;; k++) {
    if (k % 24 == 23) vTaskDelay(1);                         // let the rest of the cube breathe (a safety timer restarts it otherwise)
    long s = k * Hs, a = k * Ha, pos = 0;
    if (a + Wn + D >= (long)n || s + Wn >= (long)ymax) break;
    if (k > 0) {                                             // best match to how the last slice would have continued
      long tgt = prev + Hs, lo = max(0L, a - D), hi = min((long)n - Wn - 1, a + D);
      int len = (int)(hi - lo) + Wn, span = (int)(hi - lo), best = min((int)(a - lo), span), nr = 0;
      memcpy(seg, x + lo, len * 2);
      for (int i = 0; i < Wn; i += 4) ref[nr++] = x[tgt + i];
      int32_t bestC = INT32_MIN;
      auto match = [&](int p) {
        int32_t c = 0;
        const int16_t* q = seg + p;
        for (int i = 0; i < nr; i++, q += 4) c += ((int32_t)*q * ref[i]) >> 8;
        if (c > bestC) { bestC = c; best = p; }
      };
      for (int p = 0; p <= span; p += 6) match(p);
      int mid = best;
      for (int p = max(0, mid - 5); p <= min(span, mid + 5); p++) if (p != mid) match(p);
      pos = lo + best;
    }
    for (int i = 0; i < Wn; i++) acc[s + i] += x[pos + i] * win[i];
    prev = pos;
    out = s + Wn;
  }
  for (size_t i = 0; i < out; i++) { float v = acc[i]; y[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
  free(seg); free(ref); free(win); free(acc);
  return out;
}
// read a WAV file: finds the format and the samples (16-bit mono or stereo)
bool readWav(const uint8_t* b, size_t n, const int16_t** pcm, size_t* count, uint32_t* rate) {
  if (n < 44 || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return false;
  size_t i = 12; uint16_t ch = 1, bits = 16; *rate = 24000;
  while (i + 8 <= n) {
    uint32_t sz = b[i + 4] | (b[i + 5] << 8) | (b[i + 6] << 16) | ((uint32_t)b[i + 7] << 24);
    if (!memcmp(b + i, "fmt ", 4) && i + 24 <= n) {
      ch = b[i + 10] | (b[i + 11] << 8);
      *rate = b[i + 12] | (b[i + 13] << 8) | (b[i + 14] << 16) | ((uint32_t)b[i + 15] << 24);
      bits = b[i + 22] | (b[i + 23] << 8);
    } else if (!memcmp(b + i, "data", 4)) {
      size_t start = i + 8, len = (sz == 0 || sz == 0xFFFFFFFF || start + sz > n) ? n - start : sz;
      if (bits != 16 || ch < 1) return false;
      *pcm = (const int16_t*)(b + start);
      *count = len / 2 / ch;
      if (ch == 2) { int16_t* p = (int16_t*)(b + start); for (size_t k = 0; k < *count; k++) p[k] = p[2 * k]; }
      return true;
    }
    i += 8 + sz + (sz & 1);
  }
  return false;
}

// ---------------------------------------------------------------- talking to Groq
#ifndef MOCHI_SIM
struct PsramSink : public Stream {                           // collects a download into the big memory
  uint8_t* b = nullptr; size_t n = 0, cap = 0;
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* d, size_t len) override {
    if (n + len > cap) { size_t nc = max(cap * 2, n + len + 65536); uint8_t* nb = (uint8_t*)ps_realloc(b, nc); if (!nb) return 0; b = nb; cap = nc; }
    memcpy(b + n, d, len); n += len; return len;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
};
// Secure connections need about 45 KB each. Mochi's ears already fill most of the small fast memory,
// so these buffers go to the big memory (PSRAM) first.
bool tlsBig = true;
void* tlsCalloc(size_t n, size_t sz) {
  size_t b = n * sz;
  bool big = tlsBig && b >= 512;
  void* p = heap_caps_calloc(1, b, (big ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL) | MALLOC_CAP_8BIT);
  if (!p && tlsBig) p = heap_caps_calloc(1, b, (big ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM) | MALLOC_CAP_8BIT);
  return p;
}
void tlsMemInit() { mbedtls_platform_set_calloc_free(tlsCalloc, heap_caps_free); }
void netReport(const char* what) {
  Serial.printf("[net] %s: Wi-Fi %s, signal %d, fast memory %u KB (biggest piece %u KB), big memory %u KB\n", what,
                WiFi.status() == WL_CONNECTED ? "up" : "down", (int)WiFi.RSSI(),
                (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
                (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024),
                (unsigned)(ESP.getFreePsram() / 1024));
}
// POST to Groq. Text answers go to *text, audio answers to *bin (big memory, caller frees)
const int CHAT_NEEDS_TERMS = -20;
int groqPostOnce(const char* path, const char* ctype, const uint8_t* body, size_t len, String* text, uint8_t** bin, size_t* binLen, bool& again) {
  NetworkClientSecure c;
  c.useBuiltinCACertBundle();
  HTTPClient h;
  h.setTimeout(25000);
  h.setConnectTimeout(8000);
  if (!h.begin(c, String("https://api.groq.com/openai/v1/") + path)) return -1;
  h.addHeader("Authorization", "Bearer " + groqKey());
  h.addHeader("Content-Type", ctype);
  int code = h.POST((uint8_t*)body, len);
  if (code == 200 && bin) {
    PsramSink sink;
    h.writeToStream(&sink);
    *bin = sink.b; *binLen = sink.n;
  } else if (code > 0) {
    String s = h.getString();
    if (code == 200 && text) *text = s;
    else {
      Serial.printf("[chat] %s: HTTP %d %s\n", path, code, s.substring(0, 300).c_str());
      if (code == 400 && s.indexOf("terms") >= 0) code = CHAT_NEEDS_TERMS;    // the voice's terms aren't accepted yet
    }
  }
  if (code < 0 && code != CHAT_NEEDS_TERMS) {
    char why[100] = "";
    int e = c.lastError(why, sizeof(why));
    Serial.printf("[chat] %s: %s (%d), secure connection: %d %s\n", path, HTTPClient::errorToString(code).c_str(), code, e, why);
    netReport("at that moment");
    again = code == HTTPC_ERROR_CONNECTION_REFUSED || code == HTTPC_ERROR_SEND_HEADER_FAILED || code == HTTPC_ERROR_SEND_PAYLOAD_FAILED;
  }
  h.end();
  return code < 0 && code != CHAT_NEEDS_TERMS ? -1 : code;
}
int groqPost(const char* path, const char* ctype, const uint8_t* body, size_t len, String* text, uint8_t** bin, size_t* binLen) {
  uint32_t t0 = millis();
  bool again = false;
  int code = groqPostOnce(path, ctype, body, len, text, bin, binLen, again);
  if (again) { vTaskDelay(pdMS_TO_TICKS(400)); code = groqPostOnce(path, ctype, body, len, text, bin, binLen, again); }   // one more try
  Serial.printf("[chat] %s took %u ms\n", path, (unsigned)(millis() - t0));
  return code;
}
#else
int groqPost(const char* path, const char* ctype, const uint8_t* body, size_t len, String* text, uint8_t** bin, size_t* binLen);   // the simulator answers
#endif

int transcribe(const int16_t* pcm, size_t n, String& out) {
  const char* B = "MochiChatBoundary7f3a";
  String head;
  const char* fields[4][2] = {{"model", "whisper-large-v3-turbo"}, {"language", "en"}, {"response_format", "json"}, {"prompt", "Mochi, the little desk pet."}};
  for (auto& f : fields) head += String("--") + B + "\r\nContent-Disposition: form-data; name=\"" + f[0] + "\"\r\n\r\n" + f[1] + "\r\n";
  head += String("--") + B + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"speech.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
  String tail = String("\r\n--") + B + "--\r\n";
  size_t dataBytes = n * 2, total = head.length() + 44 + dataBytes + tail.length();
  uint8_t* body = (uint8_t*)ps_malloc(total);
  if (!body) return -4;
  uint8_t* p = body;
  memcpy(p, head.c_str(), head.length()); p += head.length();
  uint32_t sr = 16000, br = sr * 2, riff = 36 + dataBytes, db = dataBytes;
  uint8_t wh[44] = {'R','I','F','F', 0,0,0,0, 'W','A','V','E', 'f','m','t',' ', 16,0,0,0, 1,0, 1,0, 0,0,0,0, 0,0,0,0, 2,0, 16,0, 'd','a','t','a', 0,0,0,0};
  memcpy(wh + 4, &riff, 4); memcpy(wh + 24, &sr, 4); memcpy(wh + 28, &br, 4); memcpy(wh + 40, &db, 4);
  memcpy(p, wh, 44); p += 44;
  memcpy(p, pcm, dataBytes); p += dataBytes;
  memcpy(p, tail.c_str(), tail.length());
  String ctype = String("multipart/form-data; boundary=") + B, resp;
  int code = groqPost("audio/transcriptions", ctype.c_str(), body, total, &resp, nullptr, nullptr);
  free(body);
  if (code == 200 && !jsonString(resp, "text", out)) code = -3;
  out.trim();
  return code;
}

void chatTask(void* arg) {
  uint32_t gen = (uint32_t)(uintptr_t)arg;
  int code = 0;
  String heard, content;
  uint8_t* wav = nullptr; size_t wavLen = 0;
  // 1. your words -> text
  code = transcribe(recBuf, recLen, heard);
  Serial.printf("[chat] heard (%d): %s\n", code, heard.c_str());
  if (chatTyped.length()) { heard = chatTyped; chatTyped = ""; if (code == -3) code = 200; }   // a line typed in the serial monitor
  String low = heard; low.toLowerCase();
  if (code == 200 && (heard.length() < 2 || low == "you" || low == "thank you." || low.startsWith("thanks for watching"))) code = -2;   // Whisper's guesses for silence
  // 2. text -> Mochi's reply (a second free model if the first is out for today)
  if (code == 200) {
    String req = chatRequestJson(heard, "openai/gpt-oss-20b");
    code = groqPost("chat/completions", "application/json", (const uint8_t*)req.c_str(), req.length(), &content, nullptr, nullptr);
    if (code == 429) {
      req = chatRequestJson(heard, "openai/gpt-oss-120b");
      code = groqPost("chat/completions", "application/json", (const uint8_t*)req.c_str(), req.length(), &content, nullptr, nullptr);
    }
    String msg;
    if (code == 200) { if (!jsonString(content, "content", msg) || !parseReply(msg)) code = -3; }
    if (code == 200) Serial.printf("[chat] says: %s  (mood %s, action %s)\n", chatSay.c_str(), chatMoodName.c_str(), chatAction.c_str());
  }
  // 3. reply -> voice, then smaller and higher with the timing kept
  if (code == 200) {
    String req = String("{\"model\":\"canopylabs/orpheus-v1-english\",\"voice\":\"") + CHAT_VOICE + "\",\"input\":\"" + jsonEsc(chatSay) + "\",\"response_format\":\"wav\"}";
    code = groqPost("audio/speech", "application/json", (const uint8_t*)req.c_str(), req.length(), nullptr, &wav, &wavLen);
  }
  if (code == 200) {
    const int16_t* pcm = nullptr; size_t cnt = 0; uint32_t rate = 24000;
    if (!wav || !readWav(wav, wavLen, &pcm, &cnt, &rate)) code = -3;
    else {
      size_t cap = (size_t)(cnt * CHAT_PITCH) + rate / 10;
      int16_t* out = (int16_t*)ps_malloc(cap * 2);
      if (!out) code = -4;
      else {
        uint32_t t0 = millis();
        size_t m = stretchKeepPitch(pcm, cnt, CHAT_PITCH, out, cap, (int)rate);
        Serial.printf("[chat] voice: %u ms of sound, shaped in %u ms\n", (unsigned)(cnt * 1000 / rate), (unsigned)(millis() - t0));
        int pk = 1;
        for (size_t i = 0; i < m; i++) pk = max(pk, abs((int)out[i]));
        float g = min(3.0f, 26000.0f / pk);                  // even loudness, like Mochi's own lines
        for (size_t i = 0; i < m; i++) out[i] = (int16_t)(out[i] * g);
        if (gen == chatGen.load()) { chatPcm = out; chatPcmLen = m; chatRate = rate; }
        else free(out);
      }
    }
  }
  if (wav) free(wav);
  if (gen == chatGen.load()) {
    if (code == 200) { remember(heard, chatSay); chatHeard = heard; chatState = CH_READY; }
    else { chatFailCode = code; chatState = CH_FAIL; }
  }
  chatTaskRunning = false;
  vTaskDelete(NULL);
}

// ---------------------------------------------------------------- on the cube: thinking, talking, acting
void chatBegin() {
  if (chatTaskRunning) { setEmo(E_CONFUSED, 1200); talk(SND_HMM); listenState = LS_IDLE; return; }
  chatGen++;
  chatState = CH_WORKING; chatT0 = millis();
  chatPcm = nullptr; chatPcmLen = 0;
  setEmo(E_THINK, 0);
  talk(random(0, 3) ? SND_HMM : SND_THINK);                 // fills the wait
  chatTaskRunning = true;
  if (xTaskCreatePinnedToCore(chatTask, "chat", 16384, (void*)(uintptr_t)chatGen.load(), 1, nullptr, 0) != pdPASS) {
    chatTaskRunning = false; chatFailCode = -4; chatState = CH_FAIL;
  }
}
Emo emoByName(const String& n) {
  for (int i = 0; i < E_COUNT; i++) if (n == EMO_NAMES[i]) return (Emo)i;
  if (n == "crying") return E_CRYING;
  return E_HAPPY;
}
void chatAct(const String& a) {
  if (a == "feed") feed();
  else if (a == "bath") wash();
  else if (a == "sleep") goSleep(SW_NAP);
  else if (a == "dance") startScene(SC_DANCE);
  else if (a == "music") musicPlay(musicStation, false);
  else if (a == "stop_music") musicStop();
  else if (a == "clock") view = V_CLOCK;
  else if (a.startsWith("timer_")) { int m = a.substring(6).toInt(); if (m > 0 && m <= 180) startTimer(m, false); }
}
void chatFinish() {
  chatMouth = -1;
  if (chatPcm) { free(chatPcm); chatPcm = nullptr; }
  chatState = CH_IDLE;
  listenState = LS_IDLE;
}
void chatFailSay() {
  int c = chatFailCode;
  emoUntil = 0;
  if (c == -2) { setEmo(E_CONFUSED, 1800); talk(SND_DIDNTGET); }
  else if (c == 429) { setEmo(E_SLEEPY, 2500); talk(SND_YAWN); say("all talked out for now", 2500); }
  else if (c == -20) { setEmo(E_SHY, 4000); talk(SND_DUNNO); say("accept Groq voice terms", 4000); }
  else if (c == 401 || c == 403) { setEmo(E_SAD, 2500); talk(SND_DUNNO); say("my Groq key isn't working", 2500); }
  else if (c == -1 || c >= 500 || c == 0) {
    setEmo(E_SAD, 2500);
    if (wifiUp) { talk(SND_DUNNO); say("couldn't reach Groq", 2500); }
    else { talk(SND_NOWIFI); say("can't reach the internet", 2500); }
  }
  else { setEmo(E_CONFUSED, 2000); talk(SND_DUNNO); }
  Serial.printf("[chat] didn't work (%d)\n", c);
}
void chatTick(uint32_t now) {
  int st = chatState.load();
  if (st == CH_WORKING) {
    if (since(chatT0) > 30000) { chatGen++; chatFailCode = -1; chatFailSay(); chatFinish(); }   // took too long
    return;
  }
  if (st == CH_FAIL) {
    if (M5.Speaker.isPlaying()) return;                     // let "hmm" finish first
    chatFailSay(); chatFinish(); return;
  }
  if (st == CH_READY) {
    if (M5.Speaker.isPlaying()) return;
    happiness = clamp100(happiness + chatDelta[0] + 1);     // talking to Mochi always helps a little
    hunger = clamp100(hunger + chatDelta[1]);
    energy = clamp100(energy + chatDelta[2]);
    cleanliness = clamp100(cleanliness + chatDelta[3]);
    bond = clamp100(bond + 0.5f);
    if (volume) M5.Speaker.playRaw(chatPcm, chatPcmLen, (uint32_t)(chatRate * CHAT_PITCH), false, 1, 0, true);
    chatSpeakAt = now; chatSpeakMs = (uint32_t)((uint64_t)chatPcmLen * 1000 / (chatRate * CHAT_PITCH));
    setEmo(E_TALK, 0);
    chatState = CH_SPEAKING;
    return;
  }
  if (st == CH_SPEAKING) {
    uint32_t t = since(chatSpeakAt);
    if (t < chatSpeakMs) {                                   // the mouth follows the voice
      size_t i0 = (size_t)((uint64_t)t * chatRate * CHAT_PITCH / 1000), pk = 0;
      for (size_t i = i0; i < i0 + 900 && i < chatPcmLen; i += 6) pk = max(pk, (size_t)abs((int)chatPcm[i]));
      chatMouth = min(1.0f, pk / 14000.0f);
      return;
    }
    if (M5.Speaker.isPlaying()) return;
    String act = chatAction;
    Emo mood = emoByName(chatMoodName);
    chatFinish();
    setEmo(mood, 2600);
    if (act.length() && act != "none") chatAct(act);
  }
}
void chatCancel() {                                          // a tap stops Mochi mid-thought or mid-sentence
  chatGen++;
  if (chatState.load() == CH_SPEAKING) M5.Speaker.stop(0);
  chatFinish();
  setEmo(E_IDLE, 300);
}
