// Checks of the ink: the water flows along the glass and never through it, ink sinks to the side that is down, water stays
// behind when the panel is turned, both ways round the same, whirls die away and ink fades, the picture never goes empty or
// full, also in slow motion, panels from tiny to large, slider extremes, broken input. Build also with ASan and UBSan.
// Argument: seed.
#include "../ink_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
using namespace tiltink;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static uint32_t lut[256];

struct Rig {
  int w, h; uint32_t *state, *work, *lines; size_t words, words2; Ink j; Params p;   // exact size, so that ASan sees overruns
  Rig(int w_ = 64, int h_ = 64) : w(w_), h(h_), words(Ink::waterSize(w_, h_) / 4), words2(Ink::linesSize(w_) / 4) {
    CHECK(Ink::stateSize(w, h) % 4 == 0 && Ink::waterSize(w, h) % 4 == 0 && Ink::linesSize(w) % 4 == 0, "%dx%d: odd size", w, h);
    state = (uint32_t *)malloc(Ink::stateSize(w, h)); work = (uint32_t *)malloc(words * 4); lines = (uint32_t *)malloc(words2 * 4);
    for (size_t i = 0; i < Ink::stateSize(w, h) / 4; i++) state[i] = 0xA5A5A5A5;
    p.colors = lut; p.force = 170.0f * (w > h ? w : h) / 64; p.ink = 0.5f; p.fade = 8; p.feels = true;
    attach();
  }
  ~Rig() { free(state); free(work); free(lines); }
  Rig(const Rig &) = delete;
  bool attach() { return j.attach((uint8_t *)state, (uint8_t *)work, (uint8_t *)lines, w, h, 5); }
  void frame() {
    for (size_t i = 0; i < words; i++) work[i] = 0x7FC00000;   // NaN: nothing may be left over from the frame before
    for (size_t i = 0; i < words2; i++) lines[i] = rand();
    CHECK(!attach(), "state lost");
    j.step(p);
  }
  void run(float secs) { for (float t = 0; t < secs; t += p.real) frame(); }
  float spin() { float s = 0; for (unsigned y = 1; y + 1 < j.ny(); y++) for (unsigned x = 1; x + 1 < j.nx(); x++) s += j.spinAt(x, y); return s / ((j.nx() - 2) * (j.ny() - 2)); }
  float speed() { float s = 0; for (unsigned y = 0; y < j.ny(); y++) for (unsigned x = 0; x < j.nx(); x++) s = fmaxf(s, hypotf(j.flowX(x, y), j.flowY(x, y))); return s; }
  // mean brightness 0..1 and the middle of all ink, -1..1
  float light(float &mx, float &my) {
    double s = 0, a = 0, b = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { const auto q = j.pixel(x, y); const int m = std::max(q.r, std::max(q.g, q.b)); s += m; a += m * (2.0 * (x + 0.5) / w - 1); b += m * (2.0 * (y + 0.5) / h - 1); }
    mx = s ? a / s : 0; my = s ? b / s : 0;
    return s / (255.0 * w * h);
  }
  void sound(const char *what) {
    for (unsigned y = 0; y < j.ny(); y++) for (unsigned x = 0; x < j.nx(); x++) {
      if (!(fabsf(j.spinAt(x, y)) <= MAX_SPIN && fabsf(j.flowX(x, y)) < 1e5f && fabsf(j.flowY(x, y)) < 1e5f)) { CHECK(false, "%s %dx%d: broken flow", what, w, h); return; }
      if ((x == 0 || x + 1 == j.nx()) && j.flowX(x, y) != 0) { CHECK(false, "%s: through the glass at the side", what); return; }
      if ((y == 0 || y + 1 == j.ny()) && j.flowY(x, y) != 0) { CHECK(false, "%s: through the glass at the top", what); return; }
    }
  }
};

int main(int argc, char **argv) {
  srand(argc > 1 ? atoi(argv[1]) : 1);
  for (int i = 0; i < 256; i++) { const int k = i * 6 / 256; lut[i] = (k == 5 || k == 0 || k == 1 ? 0xFF0000 : 0) | (k > 0 && k < 4 ? 0xFF00 : 0) | (k > 2 ? 0xFF : 0); }

  // one drop of ink sinks towards every side
  for (int side = 0; side < 4; side++) {
    Rig r;
    r.p.gx = side == 1 ? 1 : side == 3 ? -1 : 0; r.p.gy = side == 0 ? 1 : side == 2 ? -1 : 0;
    r.p.ink = 0; r.p.fade = 1000;
    r.run(0.2f);
    for (int y = 28; y < 36; y++) for (int x = 28; x < 36; x++) r.j.raw()[(y * 192) + 3 * x] = FULL;
    float x, y; r.run(1.5f); r.light(x, y);
    const float along = x * r.p.gx + y * r.p.gy, across = x * r.p.gy + y * r.p.gx;
    printf("side %d: sinks %.2f, aside %.2f\n", side, along, across);
    CHECK(along > 0.25f, "ink does not sink, side %d", side);
    CHECK(fabsf(across) < 0.08f, "ink drifts, side %d", side);
    r.sound("sink");
  }
  // turned like a plate: the water stays behind, with -2 times the turning, and comes to rest later. The same both ways round,
  // and without a gyroscope on an upright panel, where gravity shows the turn
  for (int kind = 0; kind < 3; kind++) {
    Rig r; r.p.ink = 0; r.p.gx = 0; r.p.gy = kind == 2; r.p.feels = kind < 2; r.p.swirl = 1;
    r.run(0.5f);
    const float w = kind == 1 ? -3 : 3; float ang = 0;
    float most = 0;
    for (int i = 0; i < 26; i++) { ang += w * r.p.real; if (kind == 2) { r.p.gx = sinf(ang); r.p.gy = cosf(ang); } else r.p.turn = w; r.frame(); if (fabsf(r.spin()) > fabsf(most)) most = r.spin(); }
    printf("turned %.0f rad/s, kind %d: water spins %.2f\n", w, kind, most);
    CHECK(most / w < -1.4f && most / w > -2.1f, "water does not stay behind, kind %d", kind);
    r.p.turn = 0; r.run(1); CHECK(fabsf(r.spin()) < 0.6f, "still spins %.2f after the panel stopped", r.spin());
    r.sound("turn");
  }
  // whirls die away and ink fades
  { Rig r; r.p.gy = 0; r.run(5); r.j.stir(1); r.p.ink = 0; r.frame(); const float a = r.speed(); float x, y; const float l = r.light(x, y); r.run(40); CHECK(r.speed() < a * 0.05f && r.light(x, y) < l * 0.02f, "does not come to rest: %.1f of %.1f, light %.3f of %.3f", r.speed(), a, r.light(x, y), l); }
  // something to see at any time, never all full, at every frame rate, speed, and position
  for (int kind = 0; kind < 6; kind++) {
    Rig r; r.p.real = kind == 1 ? 0.04f : 0.023f; r.p.dt = r.p.real * (kind == 2 ? 0.2f : kind == 3 ? 2 : 1);
    r.p.gy = kind == 4 ? 0 : 1; if (kind == 5) { r.p.ink = 1; r.p.fade = 27; }
    float x, y, lo = 1, hi = 0, mean = 0; int n = 0;
    r.run(kind == 2 ? 20 : 6);
    for (int s = 0; s < 120; s++, n++) { r.run(1); const float l = r.light(x, y); lo = fminf(lo, l); hi = fmaxf(hi, l); mean += l; }
    printf("kind %d: light %.3f to %.3f, mean %.3f\n", kind, lo, hi, mean / n);
    CHECK(lo > 0.02f && hi < 0.75f, "too dark or too full, kind %d", kind);
    r.sound("long");
  }
  // sizes, slider extremes, broken input
  const int sizes[][2] = { {2, 2}, {3, 5}, {8, 8}, {16, 16}, {32, 8}, {64, 32}, {32, 64}, {64, 64}, {73, 41}, {128, 64}, {255, 255} };
  for (auto &s : sizes) {
    Rig r(s[0], s[1]);
    for (int i = 0; i < (s[0] > 200 ? 150 : 1500); i++) {
      if (i % 25 == 0) {
        auto pick = [](float top) { const int k = rand() % 4; return k == 0 ? 0.0f : k == 1 ? top : rf(0, top); };
        r.p.ink = pick(1); r.p.swirl = pick(1); r.p.fade = 1.5f + pick(26); r.p.force = pick(340) * (s[0] > s[1] ? s[0] : s[1]) / 64; r.p.dt = r.p.real * rf(0.2f, 2);
        r.p.feels = rand() & 1; r.p.gx = rf(-1, 1); r.p.gy = rf(-1, 1); r.p.turn = rf(-15, 15); r.p.jolt = rand() % 4 ? 0 : rf(0, 3);
        if (i > 700) { float *v[] = { &r.p.gx, &r.p.gy, &r.p.turn, &r.p.jolt, &r.p.dt, &r.p.ink, &r.p.fade, &r.p.force }; const float b[] = { NAN, INFINITY, -INFINITY, 1e30f }; *v[rand() % 8] = b[rand() % 4]; }
      }
      r.frame();
      r.p.real = 0.023f;
    }
    r.sound("extremes");
    for (int y = 0; y < s[1]; y++) for (int x = 0; x < s[0]; x++) r.j.pixel(x, y);
    // and it recovers
    r.p = Params(); r.p.colors = lut; r.p.feels = true; r.run(6); float x, y; CHECK(r.light(x, y) > 0.005f, "%dx%d stays dark", s[0], s[1]);
  }
  printf(bad ? "%d BAD\n" : "ok\n", bad);
  return bad != 0;
}
