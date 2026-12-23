// What Mochi remembers, and finding things by name (keep this file next to mochi.ino)
//
//  "Remember that ..." adds a note, "forget that ..." takes it away. The notes are kept as plain text
//  on the SD card (/mochi/memory.txt, one per line, you can edit it on a computer), or inside the cube
//  when there is no card. When you chat, they go to Groq together with your question.
#pragma once

const int MAX_NOTES = 40, NOTE_LEN = 120;
String notes[MAX_NOTES];
int noteN = 0;
String ownerName;                            // what Mochi calls you
bool keepListening = true;                   // after a reply, listen again without a new hover
bool briefOn = true;                         // say the weather and your day in the morning

String jsonEsc(const String& s);

// ---------------------------------------------------------------- finding things by name
// Speech-to-text can be a little off, so words only need to be close: "tick off milks" finds "milk".
int wordDist(const String& a, const String& b) {                 // how many letters differ
  int n = min(24, (int)a.length()), m = min(24, (int)b.length());
  int row[25];
  for (int j = 0; j <= m; j++) row[j] = j;
  for (int i = 1; i <= n; i++) {
    int diag = row[0]; row[0] = i;
    for (int j = 1; j <= m; j++) {
      int up = row[j];
      row[j] = min(min(row[j] + 1, row[j - 1] + 1), diag + (a[i - 1] == b[j - 1] ? 0 : 1));
      diag = up;
    }
  }
  return row[m];
}
int splitWords(const String& s, String* w, int maxW, bool skipSmall) {
  static const char* const SMALL[] = {"the", "a", "an", "to", "my", "of", "that", "is", "and", "for", "please", "song", "called", "by", "off", "from", "list", "i", "in", "on", "with", "do"};
  int n = 0;
  String cur;
  for (int i = 0; i <= (int)s.length(); i++) {
    char c = i < (int)s.length() ? s[i] : ' ';
    if (isalnum((unsigned char)c) || (uint8_t)c >= 0x80) { cur += (char)tolower((unsigned char)c); continue; }
    if (c == '\'') continue;
    if (cur.length()) {
      bool small = false;
      if (skipSmall) for (auto x : SMALL) if (cur == x) small = true;
      if (!small && n < maxW) w[n++] = cur;
      cur = "";
    }
  }
  return n;
}
float matchScore(const String& want, const String& have) {       // 0..1: how much of what you said is in there
  String a[8], b[24];
  int n = splitWords(want, a, 8, true), m = splitWords(have, b, 24, false);
  if (!n) n = splitWords(want, a, 8, false);
  if (!n || !m) return 0;
  float sum = 0;
  for (int i = 0; i < n; i++) {
    float best = 0;
    for (int j = 0; j < m; j++) {
      int L = max((int)a[i].length(), (int)b[j].length());
      float v = 1.0f - (float)wordDist(a[i], b[j]) / L;
      if (v > best) best = v;
    }
    if (best >= 0.6f) sum += best;
  }
  return sum / n - 0.002f * m;                                   // a shorter name wins when two fit equally well
}
template <class F> int findByName(const String& want, int n, F get) {
  int best = -1; float bs = 0.55f;
  for (int i = 0; i < n; i++) { float v = matchScore(want, get(i)); if (v > bs) { bs = v; best = i; } }
  return best;
}

// ---------------------------------------------------------------- notes
bool noteAdd(const String& raw) {
  String t = cleanText(raw, NOTE_LEN);
  if (!t.length()) return false;
  String l = t; l.toLowerCase();
  for (int i = 0; i < noteN; i++) { String k = notes[i]; k.toLowerCase(); if (k == l) return true; }
  if (noteN >= MAX_NOTES) return false;
  notes[noteN++] = t;
  return true;
}
void notesFrom(const String& s) {
  int start = 0;
  while (start < (int)s.length()) {
    int nl = s.indexOf('\n', start); if (nl < 0) nl = s.length();
    String line = s.substring(start, nl); start = nl + 1;
    line.trim();
    if (line.startsWith("- ")) line = line.substring(2);
    if (line.length() && line[0] != '#') noteAdd(line);
  }
}
void notesSave() {
  bool onCard = false;
  if (cardOk) {
    WireLock l;
    File f = SD.open("/mochi/memory.new", FILE_WRITE);
    if (f) {
      String s = "# What Mochi remembers. One thing per line. You can edit this file.\n";
      for (int i = 0; i < noteN; i++) s += notes[i] + "\n";
      onCard = f.write((const uint8_t*)s.c_str(), s.length()) == s.length();
      f.close();
      if (onCard) { SD.remove("/mochi/memory.txt"); onCard = SD.rename("/mochi/memory.new", "/mochi/memory.txt"); }
    }
  }
  if (onCard) { prefs.remove("notes"); return; }
  String s;                                                      // no card: the cube's own small storage
  for (int i = 0; i < noteN && s.length() < 1800; i++) s += notes[i] + "\n";
  prefs.putString("notes", s);
}
void notesLoad() {
  noteN = 0;
  if (cardOk) {
    String s;
    { WireLock l;
      File f = SD.open("/mochi/memory.txt");
      if (f) {
        char b[257];
        for (int n; s.length() < 8000 && (n = f.read((uint8_t*)b, 256)) > 0;) { b[n] = 0; s += b; }
        f.close();
      } }
    notesFrom(s);
  }
  String inside = prefs.getString("notes", "");
  if (inside.length()) { notesFrom(inside); if (cardOk) notesSave(); }   // things remembered while there was no card
}
int noteFind(const String& what) { return findByName(what, noteN, [](int i) { return notes[i]; }); }
void noteDel(int i) { if (i < 0 || i >= noteN) return; for (int k = i; k < noteN - 1; k++) notes[k] = notes[k + 1]; noteN--; notes[noteN] = ""; notesSave(); }
String notesJson() {
  String j = "{\"name\":\"" + jsonEsc(ownerName) + "\",\"keep\":" + (keepListening ? "1" : "0") + ",\"brief\":" + (briefOn ? "1" : "0") +
             ",\"card\":" + (cardOk ? "1" : "0") + ",\"max\":" + String(MAX_NOTES) + ",\"notes\":[";
  for (int i = 0; i < noteN; i++) j += String(i ? "," : "") + "\"" + jsonEsc(notes[i]) + "\"";
  return j + "]}";
}

// ---------------------------------------------------------------- to-dos by name
bool todoAdd(const String& raw) {
  String t = cleanText(raw, TODO_LEN);
  if (!t.length() || todoN >= MAX_TODO) return false;
  todos[todoN].text = t; todos[todoN].done = false; todoN++;
  return true;
}
void todoDel(int i) { if (i < 0 || i >= todoN) return; for (int k = i; k < todoN - 1; k++) todos[k] = todos[k + 1]; todoN--; }
int todoFind(const String& what, bool openFirst) {
  int best = -1; float bs = 0.55f;
  for (int i = 0; i < todoN; i++) { float v = matchScore(what, todos[i].text) + (openFirst && !todos[i].done ? 0.05f : 0); if (v > bs) { bs = v; best = i; } }
  return best;
}

// ---------------------------------------------------------------- when: "2026-12-24 09:00", "daily 09:00", "+20" (minutes) or "17:30"
// Reminder day: 0 = the next time the clock shows it, 1 = every day, else 20261224.
uint32_t dayKey(int y, int m, int d) { return (uint32_t)y * 10000 + m * 100 + d; }
bool parseWhen(const String& s, uint8_t& h, uint8_t& m, uint32_t& day) {
  Clock c = nowClock();
  int p = s.indexOf('+');
  if (p == 0) {
    int mins = s.substring(1).toInt();
    if (mins < 1 || mins > 7 * 1440 || !c.ok) return false;
    long total = daysFromCivil(c.y, c.mo, c.d) * 1440L + c.h * 60 + c.mi + mins;
    int y, mo, d; civilFromDays(total / 1440, y, mo, d);
    h = total % 1440 / 60; m = total % 60; day = dayKey(y, mo, d);
    return true;
  }
  int k = s.lastIndexOf(':', s.length());
  if (k < 1) return false;
  int a = k; while (a > 0 && isdigit((unsigned char)s[a - 1]) && k - a < 2) a--;
  int hh = s.substring(a, k).toInt(), mm = s.substring(k + 1).toInt();
  if (a == k || hh > 23 || mm > 59 || mm < 0) return false;
  h = hh; m = mm;
  if (s.indexOf("daily") >= 0 || s.indexOf("every") >= 0) { day = 1; return true; }
  int d1 = s.indexOf('-');
  if (d1 >= 4 && (int)s.length() > d1 + 5) {
    int y = s.substring(d1 - 4, d1).toInt(), mo = s.substring(d1 + 1, d1 + 3).toInt(), d = s.substring(d1 + 4, d1 + 6).toInt();
    if (y < 2025 || mo < 1 || mo > 12 || d < 1 || d > 31) return false;
    day = dayKey(y, mo, d);
    if (c.ok && (day < dayKey(c.y, c.mo, c.d) || (day == dayKey(c.y, c.mo, c.d) && hh * 60 + mm <= c.h * 60 + c.mi))) {   // already past: the next time it comes
      if (day < dayKey(c.y, c.mo, c.d)) return false;
      civilFromDays(daysFromCivil(c.y, c.mo, c.d) + 1, y, mo, d); day = dayKey(y, mo, d);
    }
    return true;
  }
  day = 0;
  if (c.ok) {                                                    // no day given: today, or tomorrow if that time has passed
    int y, mo, d;
    civilFromDays(daysFromCivil(c.y, c.mo, c.d) + (hh * 60 + mm <= c.h * 60 + c.mi ? 1 : 0), y, mo, d);
    day = dayKey(y, mo, d);
  }
  return true;
}
String clock12(int h, int m) { return String(h % 12 ? h % 12 : 12) + ":" + pad2(m) + (h < 12 ? " am" : " pm"); }
String dayWord(uint32_t day) {                                   // "today", "tomorrow", "every day" or "24/12"
  if (day == 0) return "";
  if (day == 1) return "every day";
  Clock c = nowClock();
  if (day == dayKey(c.y, c.mo, c.d)) return "today";
  int y, m, d; civilFromDays(daysFromCivil(c.y, c.mo, c.d) + 1, y, m, d);
  if (day == dayKey(y, m, d)) return "tomorrow";
  return String((int)(day % 100)) + "/" + String((int)(day / 100 % 100));
}
bool remAdd(const String& raw, uint8_t h, uint8_t m, uint32_t day) {
  String t = cleanText(raw, 60);
  if (!t.length() || remN >= MAX_REM) return false;
  rems[remN].h = h; rems[remN].m = m; rems[remN].day = day; rems[remN].text = t; remN++;
  return true;
}
void remDel(int i) { if (i < 0 || i >= remN) return; for (int k = i; k < remN - 1; k++) rems[k] = rems[k + 1]; remN--; }
