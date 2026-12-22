// =====================================================================
//  Mochi's face, version 4   (keep this file next to mochi.ino)
//
//  Three looks, picked on the phone (Look > Face) and remembered:
//    0 kitten : amber eyes with big dark pupils on black
//    1 bun    : a cream mochi with small dark eyes and rosy cheeks
//    2 classic: the old v3 face
//
//  For the live chat:
//    setEmo(E_THINK, 0)   while waiting for the answer
//    setEmo(E_TALK, 0)    while the answer plays
//    chatMouth = 0..1     loudness of the audio playing now (moves the mouth);
//                         set it back to -1 when the audio ends.
//    Mochi's own voice lines move the mouth by themselves.
// =====================================================================
#pragma once
#pragma GCC push_options
#pragma GCC optimize("O3")       // drawing is the slow part, so build this file for speed

volatile float chatMouth = -1;

enum FMouth { FM_CAT, FM_SMILE, FM_OPEN, FM_O, FM_POUT, FM_FLAT, FM_WAVY, FM_CHOMP, FM_SMIRK, FM_DOT };
enum FClosed { FC_NONE, FC_SLEEP, FC_ARCH, FC_SQUEEZE };
enum FBrow { FB_NONE, FB_WORRY, FB_CROSS, FB_UP, FB_ONE };
// w,h: eye size (1 = normal). lid: top lid 0..1. tilt: + cross, - worried. cheek: lower lid pushed up by a smile.
// pup: pupil size. y: face up/down. blush 0..1. open: how open the mouth is.
struct FPose { float w, h, lid, tilt, cheek, pup, y, blush, open; uint8_t mouth, closed, brow; };

const FPose FPOSES[E_COUNT] = {
  /* IDLE      */ {1,    1,    0,    0,   0,    1,    0,  .45, 0,   FM_CAT,    FC_NONE,    FB_NONE},
  /* HAPPY     */ {1.06, .96,  0,    0,   .30,  1.05,-4,  1,   .75, FM_OPEN,   FC_NONE,    FB_NONE},
  /* EXCITED   */ {1.12, 1.12, 0,    0,   .06,  1.2, -6,  .9,  1,   FM_OPEN,   FC_NONE,    FB_UP},
  /* LOVE      */ {1.08, 1.08, 0,    0,   .10,  1.15,-3,  1,   .7,  FM_OPEN,   FC_NONE,    FB_NONE},
  /* LAUGH     */ {1,    1,    0,    0,   0,    1,   -5,  1,   1.1, FM_OPEN,   FC_SQUEEZE, FB_NONE},
  /* CURIOUS   */ {1.04, 1.06, 0,    0,   0,    1.12,-5,  .4,  .4,  FM_O,      FC_NONE,    FB_ONE},
  /* SURPRISED */ {1.08, 1.16, 0,    0,   0,    .62, -7,  .4,  1,   FM_O,      FC_NONE,    FB_UP},
  /* SHY       */ {.94,  .94,  .12,  -.5, .16,  1.1,  6,  1.3, 0,   FM_CAT,    FC_NONE,    FB_WORRY},
  /* BORED     */ {1.02, .94,  .46,  0,   0,    .95,  4,  .3,  0,   FM_FLAT,   FC_NONE,    FB_NONE},
  /* SAD       */ {1,    .98,  .16,  -.9, 0,    1.16, 6,  .5,  0,   FM_POUT,   FC_NONE,    FB_WORRY},
  /* ANGRY     */ {1,    .9,   .26,  1,   .10,  .85,  2,  1,   0,   FM_POUT,   FC_NONE,    FB_CROSS},
  /* SLEEPY    */ {1.02, .9,   .58,  -.2, 0,    1,    7,  .5,  0,   FM_CAT,    FC_NONE,    FB_NONE},
  /* SLEEP     */ {1,    1,    0,    0,   0,    1,    8,  .7,  .3,  FM_O,      FC_SLEEP,   FB_NONE},
  /* DIZZY     */ {1,    1,    0,    0,   0,    1,    0,  .5,  0,   FM_WAVY,   FC_NONE,    FB_WORRY},
  /* HUNGRY    */ {1.08, 1.08, 0,    -.6, 0,    1.22, 3,  .6,  .5,  FM_OPEN,   FC_NONE,    FB_WORRY},
  /* WINK      */ {1.04, 1,    0,    0,   .16,  1.05,-3,  1,   .6,  FM_OPEN,   FC_NONE,    FB_NONE},
  /* EAT       */ {1,    1,    0,    0,   0,    1,   -2,  1,   1,   FM_CHOMP,  FC_ARCH,    FB_NONE},
  /* YAWN      */ {1,    1,    0,    0,   0,    1,    2,  .5,  1.5, FM_O,      FC_SQUEEZE, FB_NONE},
  /* DOT       */ {.12,  .1,   0,    0,   0,    1,    0,  0,   0,   FM_DOT,    FC_NONE,    FB_NONE},
  /* SMUG      */ {1.03, .92,  .40,  .15, .14,  1,    0,  .8,  0,   FM_SMIRK,  FC_NONE,    FB_ONE},
  /* SCARED    */ {.92,  1.02, 0,    -.4, 0,    .5,   0,  .2,  0,   FM_WAVY,   FC_NONE,    FB_WORRY},
  /* CRYING    */ {1.04, 1,    .14,  -1,  .14,  1.2,  5,  .9,  .7,  FM_WAVY,   FC_NONE,    FB_WORRY},
  /* CONFUSED  */ {1,    1,    0,    0,   0,    .95,  0,  .3,  0,   FM_WAVY,   FC_NONE,    FB_ONE},
  /* FOCUS     */ {1,    .92,  .24,  .35, .10,  .95,  2,  .4,  0,   FM_FLAT,   FC_NONE,    FB_NONE},
  /* PLAYALONE */ {1.04, 1.04, 0,    0,   0,    1.1,  0,  .8,  .5,  FM_OPEN,   FC_NONE,    FB_NONE},
  /* BATH      */ {1,    1,    0,    0,   0,    1,   -2,  1.1, 0,   FM_CAT,    FC_ARCH,    FB_NONE},
  /* VIBE      */ {1,    1,    0,    0,   0,    1,   -2,  .9,  0,   FM_SMILE,  FC_ARCH,    FB_NONE},
  /* LISTEN    */ {1.06, 1.08, 0,    0,   0,    1.18,-14, .6,  0,   FM_SMILE,  FC_NONE,    FB_UP},
  /* THINK     */ {1,    .98,  .10,  0,   0,    .95, -2,  .5,  0,   FM_DOT,    FC_NONE,    FB_ONE},
  /* TALK      */ {1.03, 1.02, 0,    0,   .07,  1.06,-3,  .8,  .3,  FM_OPEN,   FC_NONE,    FB_NONE},
};

// ---------------------------------------------------------------- smooth pixels
struct RGBf { float r, g, b; };
inline RGBf mix(const RGBf& a, const RGBf& b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
inline float sat(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
RGBf rgbf(uint32_t c) { return {(float)((c >> 16) & 255), (float)((c >> 8) & 255), (float)(c & 255)}; }
RGBf from565(uint16_t c) { return {((c >> 11) & 31) * 8.226f, ((c >> 5) & 63) * 4.048f, (c & 31) * 8.226f}; }
uint16_t to565(const RGBf& c) { return M5.Display.color565((uint8_t)c.r, (uint8_t)c.g, (uint8_t)c.b); }

uint16_t* fbuf = nullptr;
#ifdef MOCHI_SIM
inline uint16_t fswap(uint16_t v) { return v; }
#else
inline uint16_t fswap(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }   // the screen buffer keeps its bytes swapped
#endif
// mix color c over the pixel; a = how much of it is covered (this is what makes edges smooth)
inline void fpx(int x, int y, const RGBf& c, float a) {
  if (a <= 0.01f || x < 0 || y < 0 || x >= W || y >= H) return;
  uint16_t* p = fbuf + y * W + x;
  float r = c.r, g = c.g, b = c.b;
  if (a < 0.99f) {
    uint16_t o = fswap(*p);
    r = (o >> 11) * 8.226f + (r - (o >> 11) * 8.226f) * a;
    g = ((o >> 5) & 63) * 4.048f + (g - ((o >> 5) & 63) * 4.048f) * a;
    b = (o & 31) * 8.226f + (b - (o & 31) * 8.226f) * a;
  }
  float d = ((x ^ y) & 1) ? 1.6f : -1.6f;              // a light checker hides color steps in gradients
  int R = (int)(r + d + 4) >> 3, G = (int)(g + d * 0.5f + 2) >> 2, B = (int)(b + d + 4) >> 3;
  if (R < 0) R = 0; if (R > 31) R = 31;
  if (G < 0) G = 0; if (G > 63) G = 63;
  if (B < 0) B = 0; if (B > 31) B = 31;
  *p = fswap((uint16_t)((R << 11) | (G << 5) | B));
}
void fEllipse(float cx, float cy, float a, float b, const RGBf& c, float alpha) {
  if (a < 0.4f || b < 0.4f) return;
  float m = min(a, b);
  for (int y = (int)(cy - b - 1); y <= (int)(cy + b + 1); y++)
    for (int x = (int)(cx - a - 1); x <= (int)(cx + a + 1); x++) {
      float u = (x - cx) / a, v = (y - cy) / b;
      float q = u * u + v * v;
      if (q > 1.8f && m > 4) continue;
      if (q < 0.6f && m > 6) { fpx(x, y, c, alpha); continue; }
      fpx(x, y, c, alpha * sat((1 - sqrtf(q)) * m + 0.5f));
    }
}
void fCheek(float cx, float cy, float a, float b, const RGBf& c, float alpha) {   // soft rosy glow
  for (int y = (int)(cy - b); y <= (int)(cy + b); y++)
    for (int x = (int)(cx - a); x <= (int)(cx + a); x++) {
      float u = (x - cx) / a, v = (y - cy) / b, q = 1 - u * u - v * v;
      if (q > 0) fpx(x, y, c, alpha * sat(q * 1.5f));
    }
}
// a smooth round-ended line through up to 16 points
void fLine(const float* px, const float* py, int n, float r, const RGBf& c, float alpha) {
  float x0 = 999, y0 = 999, x1 = -999, y1 = -999;
  for (int i = 0; i < n; i++) { x0 = min(x0, px[i]); x1 = max(x1, px[i]); y0 = min(y0, py[i]); y1 = max(y1, py[i]); }
  for (int y = (int)(y0 - r - 1); y <= (int)(y1 + r + 1); y++)
    for (int x = (int)(x0 - r - 1); x <= (int)(x1 + r + 1); x++) {
      float best = 1e9f;
      for (int i = 0; i + 1 < n; i++) {
        float dx = px[i + 1] - px[i], dy = py[i + 1] - py[i], ex = x - px[i], ey = y - py[i];
        float t = sat((ex * dx + ey * dy) / (dx * dx + dy * dy + 0.0001f));
        ex -= dx * t; ey -= dy * t;
        best = min(best, ex * ex + ey * ey);
      }
      if (best < (r + 1) * (r + 1)) fpx(x, y, c, alpha * sat(r + 0.5f - sqrtf(best)));
    }
}
// a curve: w = half width, sag = how far the middle hangs down (minus = arches up)
void fCurve(float cx, float cy, float w, float sag, float r, const RGBf& c, float slant = 0, float alpha = 1) {
  float px[9], py[9];
  for (int i = 0; i < 9; i++) { float u = (i - 4) / 4.0f; px[i] = cx + u * w; py[i] = cy + sag * (1 - u * u) + slant * u; }
  fLine(px, py, 9, r, c, alpha);
}
bool inHeart(float u, float v) { v = -v * 1.12f + 0.18f; u *= 1.16f; float a = u * u + v * v - 1; return a * a * a - u * u * v * v * v < 0; }
bool inSpark(float u, float v) { return sqrtf(fabsf(u)) + sqrtf(fabsf(v)) < 1; }
bool inDrop(float u, float v) { if (v > 0.25f) { float d = (v - 0.25f) / 0.75f; return u * u + d * d * 0.98f < 0.98f; } float k = (v + 1) / 1.25f; return fabsf(u) < k * k * 0.98f; }
template <class F> void fShape(float cx, float cy, float a, float b, F in, const RGBf& c, float alpha) {
  for (int y = (int)(cy - b - 1); y <= (int)(cy + b + 1); y++)
    for (int x = (int)(cx - a - 1); x <= (int)(cx + a + 1); x++) {
      int n = 0;
      for (int k = 0; k < 4; k++) n += in((x - cx + ((k & 1) ? 0.25f : -0.25f)) / a, (y - cy + ((k & 2) ? 0.25f : -0.25f)) / b);
      if (n) fpx(x, y, c, alpha * n * 0.25f);
    }
}

// ---------------------------------------------------------------- the face
struct FaceState { Spring w, h, lid, tilt, cheek, pup, y, blush, open, brow, lookx, looky; float mouthNow; Emo last; uint32_t changed; uint8_t mt; bool ready; };
FaceState fst = {};

float mouthLevel() {                                   // 0..1 while Mochi makes a sound, -1 when quiet
  if (chatMouth >= 0) return sat(chatMouth);
  uint32_t t = since(speakAt);
  if (!speakBuf || t >= speakMs) return -1;
  int i0 = (int)((uint64_t)t * SR / 1000), pk = 0;
  if (i0 < speakFrom) return -1;                       // a chime plays first: mouth stays shut
  for (int i = i0; i < i0 + 640 && i < (int)speakLen; i += 8) pk = max(pk, abs((int)speakBuf[i]));
  return sat(pk / 11000.0f);
}

struct EyeLook { RGBf top, bottom, ink, shine, line; float pupil; };

void fEye(float cx, float cy, int side, const FPose& p, const EyeLook& L, float a, float b, uint32_t now) {
  float round = shapeIdx == 4 ? 0.95f : (shapeIdx == 1 || shapeIdx == 2) ? 0.0f : 0.62f;
  float lid = fst.lid.x, tilt = fst.tilt.x, ck = fst.cheek.x;
  if (emo == E_SMUG && side > 0) lid *= 0.55f;
  int closed = p.closed;
  if (emo == E_WINK && side > 0) closed = FC_ARCH;
  float lineR = max(2.6f, faceStyle == 1 ? 3.6f : 4.0f);
  float shut = max(a, 26.0f);
  if (blink > 0.55f && closed == FC_NONE && emo != E_DOT) { fCurve(cx, cy + b * 0.25f, shut * 0.86f, 5, lineR, L.line); return; }
  if (closed == FC_SLEEP) { fCurve(cx, cy + 6, shut * 0.8f, 10, lineR, L.line); return; }
  if (closed == FC_ARCH) { fCurve(cx, cy + 9, shut * 0.8f, -shut * 0.62f, lineR + 0.6f, L.line); return; }
  if (closed == FC_SQUEEZE) {                          // > <
    float k = shut * 0.62f, px[3] = {cx + side * k, cx - side * k, cx + side * k}, py[3] = {cy - k * 0.72f, cy, cy + k * 0.72f};
    fLine(px, py, 3, lineR + 0.4f, L.line, 1); return;
  }
  b *= 1 - blink * 0.85f;
  float s2 = round * round;
  float ox = fst.lookx.x * 0.34f, oy = fst.looky.x * 0.5f;   // pupils travel further than the face does: gives depth
  float pr = L.pupil * fst.pup.x;
  float pa = a * pr, pb = b * pr;
  ox = max(-(a - pa) * 0.75f - 3, min((a - pa) * 0.75f + 3, ox));
  oy = max(-(b - pb) * 0.75f - 3, min((b - pb) * 0.75f + 3, oy));
  bool spiral = p.closed == FC_NONE && emo == E_DIZZY;
  float pshow = 1;
  for (int y = (int)(cy - b - 1); y <= (int)(cy + b + 1); y++) {
    float v = (y - cy) / b, v2 = v * v;
    for (int x = (int)(cx - a - 1); x <= (int)(cx + a + 1); x++) {
      float u = (x - cx) / a, u2 = u * u;
      float q = u2 + v2 - s2 * u2 * v2;
      if (q > 1.25f && a > 12) continue;
      float cov = 1;
      if (q > 0.85f) {
        float gx = 2 * u * (1 - s2 * v2) / a, gy = 2 * v * (1 - s2 * u2) / b;
        cov = sat((1 - q) / (sqrtf(gx * gx + gy * gy) + 0.0001f) + 0.5f);
      }
      if (lid > 0.01f || fabsf(tilt) > 0.02f)          // soft curved lid instead of a straight cut
        cov *= sat(y - (cy - b + 2 * b * lid - side * u * tilt * b * 0.30f + (u2 - 0.5f) * b * 0.16f) + 0.5f);
      if (ck > 0.01f) cov *= sat((cy + b - 2 * b * ck * (1 - 0.55f * u2)) - y + 0.5f);   // smiling cheek pushes up
      if (cov <= 0) continue;
      float t = sat((v + 1) * 0.5f);
      RGBf c = mix(L.top, L.bottom, t * t);
      if (L.pupil > 0) {
        float du = (x - cx - ox) / pa, dv = (y - cy - oy) / pb;
        float d2 = du * du + dv * dv;
        float in = d2 < 0.8f ? 1 : d2 > 1.3f ? 0 : sat((1 - sqrtf(d2)) * min(pa, pb) + 0.5f);
        if (in > 0) {
          RGBf ink = mix(L.ink, L.bottom, sat((dv - 0.15f) * 0.62f) * sat(1.25f - fabsf(du)) * 0.8f);   // warm glow low in the pupil
          c = mix(c, ink, in * pshow);
        }
      }
      if (spiral) {
        float dx = x - cx, dy = y - cy, r = sqrtf(dx * dx + dy * dy), an = atan2f(dy, dx) * side - now / 160.0f;
        float w = r / 15.0f - an / 6.2832f; w -= floorf(w);
        c = mix(L.pupil > 0 ? L.top : L.ink, L.pupil > 0 ? L.ink : L.shine, sat((0.21f - fabsf(w - 0.5f)) * 15 + 0.5f));
      }
      fpx(x, y, c, cov);
    }
  }
  if (spiral || a < 12) return;
  // shine: one big, one small, one tiny. They wobble when the eyes are wet.
  bool wet = emo == E_SAD || emo == E_CRYING || emo == E_HUNGRY;
  float wob = wet ? sinf(now / 95.0f) * 1.6f : 0;
  float topY = cy - b + 2 * b * lid, vis = cy + b - 2 * b * ck - topY;
  if (vis < b * 0.5f) return;
  float sx = cx + ox * 0.6f, hy = topY + max(vis * 0.27f, a * 0.27f), k = 1.0f;
  if (emo == E_LOVE) {                                 // hearts inside the eyes
    float pu = 1 + sinf(now / 130.0f) * 0.08f;
    fShape(cx + ox * 0.5f, cy - b * ck * 0.8f, a * 0.62f * pu, a * 0.62f * pu, inHeart, rgbf(0xFF5F8C), 1);
    k = 0.6f;
  }
  if (emo == E_EXCITED) {
    float tw = 1 + sinf(now / 110.0f + side) * 0.14f;
    fShape(sx - a * 0.22f, hy + 2, a * 0.50f * tw, a * 0.56f * tw, inSpark, L.shine, 1);
    fEllipse(sx - a * 0.22f, hy + 2, a * 0.13f, a * 0.13f, L.shine, 1);
  } else fEllipse(sx - a * 0.28f + wob, hy, a * 0.26f * k, a * 0.29f * k, L.shine, 1);
  if (vis > b * 1.0f && emo != E_LOVE) {
    fEllipse(sx + a * 0.30f - wob, topY + vis * 0.68f, a * 0.13f * k, a * 0.14f * k, L.shine, 0.92f);
    if (wet) fEllipse(sx - a * 0.20f + wob, topY + vis * 0.78f, a * 0.18f, a * 0.09f, L.shine, 0.55f);
  }
}

void fBrow(float cx, float topY, int side, uint8_t kind, const RGBf& c, float show) {
  if (kind == FB_NONE || show < 0.05f) return;
  float w = 11, y = max(9.0f, topY - 11), sl = 0, up = -4;
  if (kind == FB_WORRY) { sl = side * 5; }             // inner ends up
  if (kind == FB_CROSS) { sl = -side * 5; up = -2; y = max(9.0f, topY + 4); }
  if (kind == FB_UP) { y -= 4; up = -5; }
  if (kind == FB_ONE) { if (side < 0) return; y -= 4; sl = -2; }
  fCurve(cx, y + 3, w, up, 2.6f, c, sl, show);
}

void fMouth(float x, float y, const FPose& p, uint32_t now, const RGBf& line, const RGBf& hole, const RGBf& tongue, float lvl) {
  float r = faceStyle == 1 ? 2.3f : 2.7f;
  uint8_t mt = p.mouth;
  float open = fst.open.x;
  if (lvl >= 0 && !sleeping && mt != FM_CHOMP) {       // talking: the mouth follows the sound
    fst.mouthNow += (lvl - fst.mouthNow) * 0.6f;
    if (mt != FM_O) mt = FM_OPEN;
    open = 0.16f + fst.mouthNow * 0.95f;
  } else fst.mouthNow *= 0.5f;
  switch (mt) {
    case FM_CAT:                                       // the little "w" cat mouth
      { float px[13], py[13];
        for (int i = 0; i < 13; i++) { float t = i / 12.0f; px[i] = x + (t - 0.5f) * 30; py[i] = y + fabsf(sinf(t * 6.2832f)) * 7.0f; }
        fLine(px, py, 13, r, line, 1); } break;
    case FM_SMILE: fCurve(x, y, 12, 7, r, line); break;
    case FM_OPEN: {                                    // a round-bottomed happy mouth with a tongue
      float w = 10 + 7 * min(1.0f, open), h = max(2.0f, 21 * open);
      for (int yy = (int)(y - 4); yy <= (int)(y + h + 2); yy++)
        for (int xx = (int)(x - w - 1); xx <= (int)(x + w + 1); xx++) {
          float u = (xx - x) / w, u2 = u * u;
          if (u2 >= 1) continue;
          float top = y + 2.5f * (1 - u2) - 1, bot = y + h * sqrtf(1 - u2);
          float cov = sat(yy - top + 0.5f) * sat(bot - yy + 0.5f);
          if (cov <= 0) continue;
          float tu = (xx - x) / (w * 0.66f), tv = (yy - (y + h * 0.98f)) / (h * 0.46f + 0.1f);
          fpx(xx, yy, mix(hole, tongue, h > 7 ? sat((1 - sqrtf(tu * tu + tv * tv)) * 6 + 0.5f) : 0), cov);
        }
      fCurve(x, y - 1, w, 2.5f, r * 0.8f, line);
    } break;
    case FM_O: { float o = max(0.25f, open); fEllipse(x, y + 5, 5.0f + 5.5f * o, 5.0f + 8 * o, line, 1); fEllipse(x, y + 5, 2.6f + 5.5f * o, 2.6f + 8 * o, hole, 1);
                 if (o > 0.8f) fEllipse(x, y + 5 + 5.0f * o, 4.0f * o, 3.0f * o, tongue, 1); } break;
    case FM_POUT: fCurve(x, y + 7, 8, -5, r, line); break;
    case FM_FLAT: fCurve(x, y + 3, 8, 0, r, line); break;
    case FM_WAVY: { float px[13], py[13];
        for (int i = 0; i < 13; i++) { px[i] = x - 15 + i * 2.5f; py[i] = y + 3 + sinf(i * 1.05f + now / 150.0f) * 2.8f; }
        fLine(px, py, 13, r, line, 1); } break;
    case FM_CHOMP: { float c = fabsf(sinf(now / 110.0f));
        if (c > 0.45f) { fEllipse(x, y + 4, 11, 4 + 7 * c, hole, 1); fEllipse(x, y + 5 + 5 * c, 7, 3.5f * c, tongue, 1); }
        else fCurve(x, y + 2, 9, 4, r, line); } break;
    case FM_SMIRK: { float px[9], py[9]; for (int i = 0; i < 9; i++) { float t = i / 8.0f; px[i] = x - 9 + t * 22; py[i] = y + 5 - t * t * 9 + sinf(t * 3.14f) * 3; } fLine(px, py, 9, r, line, 1); } break;
    case FM_DOT: fEllipse(x + (emo == E_THINK ? 5 : 0), y + 3, 3.4f, 3.0f, line, emo == E_DOT ? 0 : 1); break;
  }
}

void drawFaceNew(uint32_t now) {
  const FPose& p = FPOSES[emo];
  bool bun = faceStyle == 1;
  if (!fst.ready || emo != fst.last) {                   // a quick squish hides the switch between feelings
    if (fst.ready && emo != E_SLEEP && fst.last != E_DOT) { blink = max(blink, 0.8f); fst.h.v -= 0.05f; fst.w.v += 0.05f; }
    fst.last = emo; fst.changed = now; fst.brow.x = 0;
  }
  const Shape& sh = SHAPES[shapeIdx];
  if (!fst.ready) { fst.w.x = p.w; fst.h.x = p.h; fst.pup.x = 1; fst.ready = true; }
  springTo(fst.w, p.w * sh.wm); springTo(fst.h, p.h * sh.hm);
  springTo(fst.lid, p.lid, 0.3f, 0.6f); springTo(fst.tilt, p.tilt); springTo(fst.cheek, p.cheek);
  springTo(fst.pup, p.pup, 0.16f, 0.7f); springTo(fst.y, p.y); springTo(fst.blush, p.blush, 0.12f, 0.7f);
  springTo(fst.open, p.open, 0.3f, 0.62f); springTo(fst.brow, 1, 0.3f, 0.6f);
  float gx = lookX, gy = lookY;
  if (emo == E_THINK) { gx = 26; gy = -16; }
  springTo(fst.lookx, gx, 0.35f, 0.6f); springTo(fst.looky, gy, 0.35f, 0.6f);

  // ---- colors: everything on the face screen follows these ----
  uint16_t oldBG = C_BG, oldEye = C_EYE;
  RGBf eye = rgbf(eyeRGB), black = {0, 0, 0}, skin = black, ink = {44, 24, 20};
  static float night = 0;
  night += ((sleeping ? 1.0f : 0.0f) - night) * 0.08f;
  EyeLook L;
  RGBf line, hole, tongue = {255, 128, 148}, blushC;
  if (bun) {
    skin = mix({255, 236, 208}, {48, 38, 56}, night);
    RGBf l2 = mix(ink, {236, 208, 190}, night);
    skin = mix(black, skin, eyeFade); line = mix(skin, l2, eyeFade);
    L = {ink, mix(ink, eye, 0.42f), ink, {255, 255, 255}, line, 0};
    hole = {140, 44, 52}; blushC = mix({255, 128, 138}, {170, 84, 110}, night);
    C_BG = to565(skin); C_EYE = to565(l2);
  } else {
    RGBf deep = {eye.r * 0.86f, eye.g * 0.66f, eye.b * 0.42f};
    L = {mix(black, deep, eyeFade), mix(black, mix(eye, {255, 244, 206}, 0.35f), eyeFade), {24, 13, 12}, {255, 252, 244}, mix(black, eye, eyeFade), emo == E_DOT ? 0.0f : 0.74f};
    line = L.line; hole = {126, 34, 44}; blushC = {255, 104, 128};
  }
  cv.fillSprite(C_BG);
  fbuf = (uint16_t*)cv.getBuffer();

  // ---- movement ----
  float breath = sinf(now / (emo == E_SLEEP ? 1500.0f : 900.0f)) * (emo == E_SLEEP ? 3.5f : 2.0f);
  float bounce = 0;
  if (emo == E_EXCITED || emo == E_LOVE) bounce = -fabsf(sinf(now / 170.0f)) * 9;
  if (emo == E_LAUGH) bounce = -fabsf(sinf(now / 75.0f)) * 5;
  float sway = 0, shx = emo == E_SCARED ? random(-20, 21) / 10.0f : 0;
  if (alarmRinging) shx = random(-30, 31) / 10.0f;
  if (scene == SC_BATH) { uint32_t st = since(sceneT0); if (st > 4000 && st < 4700) shx = sinf(st / 18.0f) * 10; }
  if (musicOn) { musicBob += (min(1.0f, (float)musicLevel) * 16 - musicBob) * 0.35f; bounce -= musicBob + fabsf(sinf(now / 260.0f)) * 3; }
  if (scene == SC_DANCE) bounce -= fabsf(sinf(now / 150.0f)) * 14;
  if (emo == E_SHY) sway = sinf(now / 260.0f) * 3;
  float lvl = mouthLevel();
  if (lvl > 0) bounce -= lvl * 3;                      // nods a little while talking
  float squash = 1 + breath * 0.004f - bounce * 0.004f;

  float cx = W / 2 + lookX * 0.62f + shx + sway, cy = (bun ? 118 : 106) + fst.y.x + breath + bounce + lookY * 0.7f;
  float gap = (bun ? 142 : 144) * (sGap.x / 150.0f);
  float a = (bun ? 25 : 43) * fst.w.x, b = (bun ? 32 : 46) * fst.h.x * squash;
  float turn = max(-0.09f, min(0.09f, lookX * 0.003f));  // the eye it looks toward gets a bit smaller, like a turning head
  float eL = cx - gap / 2, eR = cx + gap / 2;
  if (scene == SC_EAT) drawFood();

  // ---- cheeks ----
  if (fst.blush.x > 0.03f && introDone) {
    float al = min(1.0f, fst.blush.x) * (bun ? 0.85f : 0.62f), k = 0.9f + 0.12f * fst.blush.x;
    float off = bun ? 20 : 30, by = cy + (bun ? 41 : 50);
    fCheek(eL - off, by, 27 * k, 15 * k, blushC, al); fCheek(eR + off, by, 27 * k, 15 * k, blushC, al);
    if (emo == E_SHY || emo == E_LOVE)
      for (int s = -1; s <= 1; s += 2) for (int i = -1; i <= 1; i++) {
        float bx = (s < 0 ? eL - off : eR + off) + i * 8, px[2] = {bx + 2, bx - 2}, py[2] = {by - 4, by + 4};
        fLine(px, py, 2, 1.3f, bun ? RGBf{226, 78, 100} : RGBf{255, 168, 180}, 0.9f);
      }
  }
  // ---- eyes ----
  float aL = a * (1 + turn), aR = a * (1 - turn), bL = b * (1 + turn), bR = b * (1 - turn);
  if (emo == E_CURIOUS || emo == E_CONFUSED) { aL *= 1.08f; bL *= 1.08f; aR *= 0.9f; bR *= 0.9f; }
  fEye(eL, cy, -1, p, L, aL, bL, now);
  fEye(eR, cy, 1, p, L, aR, bR, now);
  if (introDone) { fBrow(eL, cy - bL, -1, p.brow, line, sat(fst.brow.x)); fBrow(eR, cy - bR, 1, p.brow, line, sat(fst.brow.x)); }
  if (emo == E_CRYING)
    for (int s = -1; s <= 1; s += 2) {
      float ph = fmodf(now / 1200.0f + (s > 0 ? 0.5f : 0), 1.0f);
      fShape((s < 0 ? eL : eR) + s * a * 0.45f, cy + b * 0.72f + ph * ph * 62, 7 * min(1.0f, ph * 5), 10 * min(1.0f, ph * 5), inDrop, rgbf(bun ? 0x5AAAF0 : 0x82C8FF), sat((1 - ph) * 4));
    }
  // ---- mouth, snugly between the eyes ----
  float mx = W / 2 + (cx - W / 2) * 1.12f + lookX * 0.08f, my = cy + (bun ? 24 : 42);
  if (introDone && emo != E_LISTEN) fMouth(mx, my, p, now, line, hole, tongue, lvl);

  // ---- extras ----
  if (emo == E_SLEEP) {                                // a snooze bubble that grows and shrinks
    float r = 7 + (sinf(now / 1500.0f) + 1) * 6;
    RGBf bc = rgbf(0xA8D8FF);
    fEllipse(mx + 13 + r * 0.8f, my - 2 - r * 0.5f, r, r, bc, 0.42f);
    fEllipse(mx + 13 + r * 0.45f, my - 2 - r * 0.9f, r * 0.22f, r * 0.22f, {255, 255, 255}, 0.9f);
  }
  if (emo == E_THINK)                                  // three little thought dots
    for (int i = 0; i < 3; i++) {
      float j = max(0.0f, sinf(now / 190.0f - i * 0.9f));
      fEllipse(W - 66 + i * 17, 26 - j * 6, 4.5f + j * 1.5f, 4.5f + j * 1.5f, line, 0.45f + 0.55f * j);
    }
  if (emo == E_ANGRY) {                                // little puffs of steam
    float ph = fmodf(now / 700.0f, 1.0f);
    for (int s = -1; s <= 1; s += 2) fEllipse(cx + s * (gap / 2 + a + 8 + ph * 10), cy - b - 4 - ph * 12, 5 + ph * 5, 4 + ph * 4, {214, 206, 204}, (1 - ph) * 0.8f);
  }
  if (emo == E_LOVE)                                   // small hearts drifting up
    for (int i = 0; i < 4; i++) {
      float ph = fmodf(now / 1900.0f + i * 0.25f, 1.0f), r = 6 + (i % 2) * 3;
      fShape((i % 2 ? W - 24 - i * 4 : 20 + i * 6) + sinf(ph * 7 + i) * 6, H - 30 - ph * 180, r, r, inHeart, rgbf(0xFF6F98), sat(ph * 6) * sat((1 - ph) * 3));
    }
  if (emo == E_EXCITED) {
    const int pt[4][2] = {{22, 34}, {W - 24, 30}, {30, H - 34}, {W - 32, H - 38}};
    for (int i = 0; i < 4; i++) { float r = 6 + fabsf(sinf(now / 220.0f + i)) * 8; fShape(pt[i][0], pt[i][1], r, r, inSpark, bun ? RGBf{255, 168, 60} : rgbf(eyeRGB), 1); }
  }
  int topY = (int)(cy - b) - 8, icy = (int)cy, lx = (int)(cx - W / 2);
  uint16_t ec = C_EYE;
  if (scene == SC_BATH) drawBath(icy, lx);
  if (scene == SC_DANCE) drawDance(now, icy);
  if (musicOn) { drawHeadphones((int)cx, icy, (int)gap); drawNotes(now, icy); }
  if (introDone && !musicOn) {
    if (!sleeping && isBirthdayToday(nullptr)) drawPartyHat((int)cx, max(50, topY + 14));
    else if (rainy() && (now / 20000) % 3 == 0 && !sleeping) drawUmbrella((int)eR + 30, max(60, topY + 10));
    else if (shadesOn(now)) drawShades((int)eL, (int)eR, icy + (bun ? 8 : 12), bun ? 86 : 100, bun ? 46 : 60);
  }
  if (emo == E_SLEEP) {
    cv.setFont(&fonts::FreeSerifBold12pt7b);
    float z = fmodf(now / 900.0f, 3.0f);
    const char* zs[3] = {"z", "z", "Z"};
    for (int i = 0; i < 3; i++) { cv.setTextColor(lerp565(C_BG, ec, max(0.0f, 1.0f - fabsf(z - i)))); cv.drawString(zs[i], W - 62 + i * 15, 52 - i * 18); }
  }
  if (emo == E_CONFUSED) {
    cv.setFont(&fonts::FreeSerifBold18pt7b); cv.setTextColor(ec);
    cv.drawString("?", W - 40, 12 + (int)(sinf(now / 200.0f) * 3));
  }
  if (emo == E_PLAYALONE) {
    float bx = W / 2 + sinf(now / 420.0f) * gap * 0.55f, byy = topY - 6 - fabsf(sinf(now / 210.0f)) * 34;
    fEllipse(bx, max(10.0f, byy), 9, 9, rgbf(0xFF5F8C), 1); fEllipse(bx - 3, max(10.0f, byy) - 3, 2.6f, 2.6f, {255, 230, 236}, 1);
    tLookX = (bx - W / 2) * 0.25f; tLookY = -10;
  }
  if (emo == E_HUNGRY) say("feed me?", 600);
  if (alarmRinging) say("wake up!", 600);
  drawListening(now, icy);
  C_BG = oldBG;
  if (!bun) C_EYE = oldEye;
  drawTimerPill(now);
  if (bun) C_BG = to565(skin);
  drawBubble(now);
  C_BG = oldBG; C_EYE = oldEye;
  drawMusicBar();
}
#pragma GCC pop_options
