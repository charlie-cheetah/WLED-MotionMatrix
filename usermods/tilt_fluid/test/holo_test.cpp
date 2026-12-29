// Checks of the holographic foil: the bands slide the right way and as far as announced however the panel is held, turning
// it back brings the picture back, a panel at rest does not flicker, nothing jumps when the counters start over, every
// pattern uses the whole panel, all sizes, broken input does no harm.
#include "../holo_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
using namespace tiltholo;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static const float FPS = 1 / 43.0f;

struct V { float x, y, z; };
static V cross(V a, V b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }

struct Rig {
  int w, h, pattern; std::vector<uint8_t> state; std::vector<uint32_t> lut; Holo s; Params p; V g{0, 1, 0};
  Rig(int w_, int h_, int pat = BANDS) : w(w_), h(h_), pattern(pat), state(Holo::stateSize(w_, h_), 0xA5), lut(256) {   // exact size, so that ASan sees overruns
    for (int i = 0; i < 256; i++) { const int t = i < 128 ? 2 * i : 511 - 2 * i; lut[i] = t << 16 | (255 - t) << 8 | 60; }   // its end meets its start
    p.drift = 0; p.glitter = 0;
  }
  bool attach() { return s.attach(state.data(), w, h, pattern, 0, 5); }
  void step(float dt = FPS) { p.dt = dt * p.speed; attach(); s.step(p); }
  // the panel is turned about its own axes (rad/s) for a while; the sensor shows it
  void turn(V r, float secs, bool gyro, float noise = 0) {
    for (float t = 0; t < secs - 1e-4f; t += FPS) {
      const V d = cross(r, g);
      g = { g.x - d.x * FPS, g.y - d.y * FPS, g.z - d.z * FPS };
      const float n = 1 / sqrtf(g.x * g.x + g.y * g.y + g.z * g.z); g = { g.x * n, g.y * n, g.z * n };
      p.gx = g.x + rf(-noise, noise); p.gy = g.y + rf(-noise, noise); p.gz = g.z + rf(-noise, noise);
      p.wx = gyro ? r.x + rf(-noise, noise) : 0; p.wy = gyro ? r.y + rf(-noise, noise) : 0; p.wz = gyro ? r.z + rf(-noise, noise) : 0;
      step();
    }
  }
  void rest(float secs, bool gyro = true, float noise = 0) { turn({0, 0, 0}, secs, gyro, noise); }
  float slidX() const { return int32_t(s.hd->slideX) / 65536.0f; }
  float slidY() const { return int32_t(s.hd->slideY) / 65536.0f; }
  std::vector<uint32_t> draw() const { std::vector<uint32_t> o(w * h); for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) o[y * w + x] = s.pixel(x, y, lut.data()); return o; }
};

static int differ(const std::vector<uint32_t> &a, const std::vector<uint32_t> &b) {
  int most = 0;
  for (size_t i = 0; i < a.size(); i++) for (int n = 0; n < 17; n += 8) most = std::max(most, abs(int(a[i] >> n & 255) - int(b[i] >> n & 255)));
  return most;
}

static void anything() {
  for (auto &z : { std::pair<int,int>{3,64}, {64,3}, {0,0}, {256,64} }) CHECK(!Holo::stateSize(z.first, z.second), "%dx%d is not for this", z.first, z.second);
  static const int sizes[][2] = { {64,64}, {64,32}, {32,64}, {4,4}, {4,255}, {16,16}, {128,64}, {255,255}, {33,17}, {255,8} };
  for (auto &z : sizes) for (int pat = 0; pat < PATTERNS; pat++) {
    Rig r(z[0], z[1], pat);
    CHECK(r.attach(), "not fresh");
    for (int i = 0; i < 600; i++) {
      auto odd = [&](float a, float b, int n) { return i % n == 0 ? (i & 1 ? NAN : i & 2 ? INFINITY : -INFINITY) : rf(a, b); };
      if (i % 200 == 150) r.s.again(0);
      r.attach();
      r.p.dt = odd(-0.1f, 0.3f, 13); r.p.speed = odd(-0.1f, 2, 19); r.p.gx = odd(-1, 1, 7); r.p.gy = odd(-1, 1, 11); r.p.gz = odd(-1, 1, 17);
      r.p.wx = odd(-20, 20, 41); r.p.wy = odd(-20, 20, 43); r.p.wz = odd(-20, 20, 47);
      r.p.force = odd(-1, 4, 23); r.p.bands = odd(-1, 8, 29); r.p.drift = odd(-1, 3, 31); r.p.glitter = odd(-0.5f, 1.5f, 37); r.p.demo = i / 100 % 2;
      r.s.step(r.p);
      const auto &d = *r.s.hd;
      const float n = d.sx * d.sx + d.sy * d.sy + d.sz * d.sz;
      CHECK(!d.awake || (n > 0.98f && n < 1.02f), "%dx%d: gravity lost at %d", z[0], z[1], i);
      CHECK(d.turn >= 0 && d.turn < 6.3f && d.wave >= 0 && d.wave < 6.3f && d.show >= 0 && d.show < 63 && fabsf(d.restX) <= 1 && fabsf(d.restY) <= 1, "%dx%d: insane at %d", z[0], z[1], i);
      if (i % 60 == 0) r.draw();
    }
  }
  Rig odd(64, 64, 99); odd.attach(); odd.step(); odd.draw();
}

// A real foil: tilting by a small angle moves the bands by 2 * EYE * angle panels. Right edge away from the viewer = to the left
static void directions() {
  const float w = 0.5f, secs = 0.5f, want = 2 * EYE * 2.0f * w * secs;   // in bands
  struct { const char *what; V g, r; bool needsGyro; float x, y; } all[] = {
    { "flat, left edge goes away",         {0, 0, 1},  {0, w, 0},  false,  1, 0 },
    { "flat, right edge goes away",        {0, 0, 1},  {0, -w, 0}, false, -1, 0 },
    { "flat, lower edge goes away",        {0, 0, 1},  {w, 0, 0},  false,  0, -1 },
    { "upright, lower edge goes away",     {0, 1, 0},  {w, 0, 0},  false,  0, -1 },
    { "upright, upper edge goes away",     {0, 1, 0},  {-w, 0, 0}, false,  0, 1 },
    { "upright, left edge goes away",      {0, 1, 0},  {0, w, 0},  true,   1, 0 },
    { "upright, right edge goes away",     {0, 1, 0},  {0, -w, 0}, true,  -1, 0 },
    { "on its side, lower edge goes away", {1, 0, 0},  {w, 0, 0},  true,   0, -1 },
    { "leaning, left edge goes away",      {0, 0.7071f, 0.7071f}, {0, w, 0}, true, 1, 0 },
    { "upside down, left edge goes away",  {0, -1, 0}, {0, w, 0},  true,   1, 0 },
  };
  for (auto &t : all) for (int gyro = 0; gyro < 2; gyro++) for (int size = 0; size < 2; size++) {
    if (t.needsGyro && !gyro) continue;
    Rig r(size ? 64 : 128, size ? 64 : 32);
    r.g = t.g; r.rest(0.5f, gyro);
    const float x = r.slidX(), y = r.slidY();
    r.turn(t.r, secs, gyro); r.rest(1.5f, gyro);
    const float dx = r.slidX() - x, dy = r.slidY() - y;
    if (size) printf("%-34s %s  slid %+.2f %+.2f, wanted %+.2f %+.2f\n", t.what, gyro ? "gyro" : "acc ", dx, dy, t.x * want, t.y * want);
    CHECK(fabsf(dx - t.x * want) < 0.12f * want && fabsf(dy - t.y * want) < 0.12f * want, "%s", t.what);
  }
  // and the picture follows: a pixel of the bands moves with the slide
  Rig r(64, 64);
  r.rest(0.5f);
  const auto before = r.draw();
  r.s.hd->slideX += 65536 * 2 * 8 / 64;   // 8 pixels to the right at 2 bands
  r.p.force = 1; r.step();
  const auto after = r.draw();
  int same = 0, all2 = 0;
  for (int y = 0; y < 64; y++) for (int x = 8; x < 64; x++) {
    const uint32_t a = before[y * 64 + x - 8], b = after[y * 64 + x];
    // the glare and the bend do not move along, so compare which colour is stronger
    const int ka = int(a >> 16 & 255) - int(a >> 8 & 255), kb = int(b >> 16 & 255) - int(b >> 8 & 255);
    all2++; same += (ka > 0) == (kb > 0);
  }
  printf("bands moved 8 pixels: %d %% of the pixels agree\n", same * 100 / all2);
  CHECK(same * 100 / all2 > 80, "the picture does not follow the slide");
}

// there and back again: the same picture. At rest with noise: no flicker
static void calm() {
  for (int pat = 0; pat < PATTERNS; pat++) for (int gyro = 0; gyro < 2; gyro++) {
    Rig r(64, 64, pat);
    r.p.glitter = 0.4f;
    r.rest(1, gyro);
    const float x = r.slidX(), y = r.slidY();
    for (int i = 0; i < 20; i++) { r.turn({0.8f, 0, 0}, 0.4f, gyro); r.turn({-0.8f, 0, 0}, 0.4f, gyro); }
    r.rest(1.5f, gyro);
    CHECK(fabsf(r.slidX() - x) < 0.08f && fabsf(r.slidY() - y) < 0.08f, "pattern %d: does not come back, %f %f", pat, r.slidX() - x, r.slidY() - y);
    // 0.003 g and rad/s of noise, about three times what is left behind the filter of the chip
    r.rest(2, gyro, 0.003f);
    const float x2 = r.slidX(), y2 = r.slidY();
    float far = 0; long jumps = 0, count = 0;
    auto was = r.draw();
    for (int i = 0; i < 400; i++) {
      r.rest(FPS, gyro, 0.003f);
      far = std::max(far, std::max(fabsf(r.slidX() - x2), fabsf(r.slidY() - y2)));
      const auto is = r.draw();
      for (size_t k = 0; k < is.size(); k++) { count++; jumps += abs(int(is[k] >> 8 & 255) - int(was[k] >> 8 & 255)) > 24; }
      was = is;
    }
    printf("pattern %d %s: noise moves the bands by %.3f, %.4f %% of the pixels jump\n", pat, gyro ? "gyro" : "acc ", far, 100.0 * jumps / count);
    CHECK(far < 0.05f, "noise is seen");
    CHECK(jumps * 1000 < count, "flicker");
  }
}

// the counters start over somewhere: no jump there. Fast or slow drift goes by at the promised speed
static void endless() {
  for (int pat = 0; pat < PATTERNS; pat++) {
    Rig r(64, 64, pat);
    r.p.glitter = 1;
    r.rest(0.5f);
    r.s.hd->slideX = 0u - 40; r.s.hd->slideY = 0u - 40;
    r.step(); const auto a = r.draw();
    r.s.hd->slideX += 80; r.s.hd->slideY += 80;
    r.step(); const auto b = r.draw();
    CHECK(r.s.hd->slideX < 1000, "it did not start over");
    CHECK(differ(a, b) < 40, "pattern %d jumps by %d", pat, differ(a, b));   // one step of a colour table at most
  }
  for (float speed : { 0.2f, 1.0f, 2.0f }) {
    Rig r(64, 64);
    r.rest(0.5f); r.p.speed = speed; r.p.drift = speed;
    float way = 0;
    for (int i = 0; i < 430; i++) { const float x = r.slidX(), y = r.slidY(); r.rest(FPS); way += hypotf(r.slidX() - x, r.slidY() - y); }
    printf("drift %.1f: %.2f bands in 10 s, wanted %.2f\n", speed, way, 10 * DRIFT * speed);
    CHECK(fabsf(way - 10 * DRIFT * speed) < 0.03f + 0.03f * way, "drift");
  }
}

// every pattern shows all colours, differs from the others, and another piece of foil is another one
static void patterns() {
  for (int pat = 0; pat < PATTERNS; pat++) {
    Rig r(64, 64, pat);
    r.rest(0.5f);
    const auto a = r.draw();
    bool reds[8] = {};
    for (uint32_t c : a) reds[c >> 21 & 7] = true;
    int n = 0; for (bool b : reds) n += b;
    CHECK(n >= 6, "pattern %d has few colours", pat);
    std::vector<int> used(FACETS);
    for (int i = 0; i < 64 * 64; i++) used[r.state[sizeof(Holo::Header) + i] & (FACETS - 1)]++;
    int facets = 0; for (int u : used) facets += u > 0;
    printf("pattern %d: %d facets\n", pat, facets);
    CHECK(pat == BANDS ? facets == 1 : facets >= 25, "facets");
    r.s.again(0); r.step();
    if (pat != BANDS) CHECK(differ(a, r.draw()) > 60, "pattern %d: the new foil is the old one", pat);
  }
  // the ends of the silver band meet
  std::vector<uint32_t> lut(256);
  for (int i = 0; i < 256; i++) lut[i] = i << 16 | (255 - i);
  Holo::silver(lut.data());
  CHECK(differ({ lut[0] }, { lut[255] }) < 4, "the band has a seam");
  for (int i = 1; i < 256; i++) CHECK(differ({ lut[i - 1] }, { lut[i] }) < 24, "step in the band at %d", i);
}

int main() {
  anything(); directions(); calm(); endless(); patterns();
  printf(bad ? "%d BAD\n" : "all right\n", bad);
  return bad != 0;
}
