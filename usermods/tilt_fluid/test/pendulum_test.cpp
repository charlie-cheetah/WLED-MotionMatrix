// Checks of the double pendulum: the equations keep the energy, it swings as fast as a real one of this size, falls to the
// side that is down, pushes put energy in, friction takes it out, turned in the hand the arms stay behind in the room while
// the line stays on its LEDs, the clockwork never lets it stop, it stays chaotic when left alone, the line has no gaps and fades to real black, all sizes, broken input.
#include "../pendulum_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <chrono>
using namespace tiltpendulum;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static uint32_t lut[256];

struct Rig {
  int w, h; std::vector<uint32_t> state; std::vector<uint8_t> pic; Pendulum m; Params p; uint32_t seed;
  Rig(int w_ = 64, int h_ = 64, uint32_t s = 5) : w(w_), h(h_), state(sizeof(Pendulum::Header) / 4, 0xA5A5A5A5), pic(Pendulum::pictureSize(w_, h_), 0x5A), seed(s) { p.colors = lut; attach(); }   // exact size, so that ASan sees overruns
  void attach() { m.attach((uint8_t *)state.data(), w, h, 0, 0, seed); }
  void step(float dt = 1 / 43.0f) { p.dt = dt * p.speed; attach(); m.step(p); }
  void run(float secs, float dt = 1 / 43.0f) { for (float t = 0; t < secs - 1e-4f; t += dt) step(dt); }
  void down(float angle, float g = 1) { p.gx = sinf(angle) * g; p.gy = cosf(angle) * g; }   // 0 = upright, the panel turned clockwise by it
  void draw() { m.render(p, pic.data()); }
  int bright(int x, int y) const { const uint8_t *q = m.pixel(x, y); return std::max(q[0], std::max(q[1], q[2])); }
  int near(float x, float y) const { int b = 0; for (int j = int(y) - 1; j <= int(y) + 1; j++) for (int i = int(x) - 1; i <= int(x) + 1; i++) if (i >= 0 && j >= 0 && i < w && j < h) b = std::max(b, bright(i, j)); return b; }
  void still(float a1, float a2) { m.hd->begun = 1; m.hd->a1 = a1; m.hd->a2 = a2; m.hd->w1 = m.hd->w2 = 0; }
};

static void anything() {
  for (auto &z : { std::pair<int,int>{3,64}, {64,3}, {0,0}, {256,64} }) CHECK(!Pendulum::fits(z.first, z.second) && !Pendulum::stateSize(z.first, z.second), "%dx%d is not for this", z.first, z.second);
  static const int sizes[][2] = { {64,64}, {64,32}, {32,64}, {4,4}, {4,255}, {16,16}, {128,64}, {255,255}, {33,17}, {255,8} };
  for (auto &z : sizes) for (int broken = 0; broken < 2; broken++) {
    Rig r(z[0], z[1]);
    char name[40]; snprintf(name, sizeof(name), "%dx%d %s", z[0], z[1], broken ? "broken" : "extremes");
    for (int i = 0; i < 2500; i++) {
      auto odd = [&](float a, float b, int n) { return broken && i % n == 0 ? (i & 1 ? NAN : i & 2 ? INFINITY : -INFINITY) : rand() % 3 ? rf(a, b) : rand() % 2 ? a : b; };
      if (i % 40 == 0 || broken) {
        r.p.gx = odd(-2, 2, 7); r.p.gy = odd(-2, 2, 11); r.p.pushX = odd(-4, 4, 13); r.p.pushY = odd(-4, 4, 17); r.p.turn = odd(-20, 20, 19);
        r.p.force = odd(-0.2f, 2.2f, 23); r.p.rub = odd(-0.2f, 1.2f, 29); r.p.trail = odd(-0.2f, 1.2f, 31); r.p.glow = odd(-0.2f, 1.2f, 37);
        r.p.arms = rand() % 3 ? rand() % 300 / 255.0f : 0; r.p.armColor = rand() % 3 ? rand() & 0xFFFFFF : 0; r.p.alive = rand() % 2; r.p.demo = rand() % 2;
      }
      r.p.dt = odd(0.0005f, 0.08f, 41); r.p.speed = odd(0.2f, 2, 43);
      r.attach(); r.m.step(r.p);
      if (i % 5 == 0) r.draw();
      if (i % 200 == 199) r.m.again(0);
      const auto &q = *r.m.hd;
      CHECK(fabsf(q.a1) < 7 && fabsf(q.a2) < 7 && fabsf(q.w1) <= MOST && fabsf(q.w2) <= MOST && q.count <= POINTS && q.first < POINTS && q.hue >= 0 && q.hue < 256 && q.clock < 65536, "%s: insane", name);
      if (bad > 20) return;
    }
    r.p = Params(); r.p.colors = lut; r.p.alive = true; r.run(20); r.draw();
    float x, y; r.m.tip(x, y);
    CHECK(x >= 0 && y >= 0 && x < z[0] && y < z[1] && r.near(x, y) > 200, "%s: the light is not seen", name);
    CHECK(r.m.hd->energy > 0.2f && r.m.hd->energy < 3, "%s: energy %f", name, r.m.hd->energy);
  }
}

// without friction, hand and clockwork the energy stays. This also proves the equations, because it is worked out in another way
static void laws() {
  for (float dt : { 1 / 12.5f, 1 / 43.0f, 1 / 125.0f }) for (float a : { 0.5f, 1.5f, 2.6f }) {
    Rig r; r.p.rub = 0; r.p.alive = false; r.still(a, a + 0.3f); r.down(0.4f);
    r.step(dt); const float e = r.m.hd->energy; float most = 0;
    for (float t = 0; t < 60; t += dt) { r.step(dt); if (r.m.hd->energy < 1.1f) most = std::max(most, fabsf(r.m.hd->energy - e)); }
    CHECK(most < 0.02f, "energy %.3f changes by %.4f in a minute at %.0f fps", e, most, 1 / dt);
  }
  // small swings, both arms: the slow one has the period that the textbook says
  Rig r; r.p.rub = 0; r.p.alive = false;
  const float a = WEIGHT * ARM1 * ARM2 - ARM1 * ARM2, b = -WEIGHT * PULL * (ARM1 + ARM2), c = WEIGHT * PULL * PULL;
  const float w = sqrtf((-b - sqrtf(b * b - 4 * a * c)) / (2 * a));
  r.still(0.03f, 0.03f * WEIGHT * (PULL - ARM1 * w * w) / (ARM2 * w * w));
  int passes = 0; float was = 1, first = 0, last = 0;
  for (float t = 0; t < 40; t += 0.004f) { r.step(0.004f); if (was > 0 && r.m.hd->a1 <= 0) { if (!passes++) first = t; last = t; } was = r.m.hd->a1; }
  const float period = (last - first) / (passes - 1);
  printf("small swings: period %.3f s, by the book %.3f s\n", period, 6.2832f / w);
  CHECK(fabsf(period * w / 6.2832f - 1) < 0.01f, "wrong period");
  const float metres = (31 - 0.022f * 64) * 0.005f;
  printf("both arms together %.1f cm, 1 g is %.2f m/s^2\n", metres * 100, PULL * metres);
  CHECK(fabsf(PULL * metres - 9.81f) < 0.1f, "not the real gravity"); CHECK(ARM1 > 1.5f * ARM2, "arms too much alike");
}

// with friction it comes to rest on the side that is down, whichever that is
static void rest() {
  for (int d = 0; d < 8; d++) {
    Rig r; r.p.arms = 0; r.p.alive = false; r.p.rub = 0.8f; r.down(d * 0.7854f); r.run(40);
    float x, y; r.m.tip(x, y);
    const float along = ((x - 32) * r.p.gx + (y - 32) * r.p.gy), aside = fabsf((x - 32) * r.p.gy - (y - 32) * r.p.gx);
    CHECK(along > 28 && aside < 1, "side %d: rests at %.1f, %.1f", d * 45, x, y);
    r.draw(); int lit = 0; for (int j = 0; j < 64; j++) for (int i = 0; i < 64; i++) lit += r.bright(i, j) > 0;
    CHECK(lit > 5 && lit < 40, "at rest %d pixels shine", lit);   // only the light, the line is gone
    CHECK(r.m.hd->energy < 0.001f, "it does not rest");
  }
  float half[2]; int n = 0;
  for (float rub : { 0.3f, 0.6f }) { Rig r; r.p.alive = false; r.p.rub = rub; r.step(); const float e = r.m.hd->energy; float t = 0; while (r.m.hd->energy > e / 2 && t < 600) { r.step(); t += 1 / 43.0f; } half[n++] = t; }
  printf("friction: half of the energy is gone after %.0f s (default), %.0f s (60 %%)\n", half[0], half[1]);
  CHECK(half[0] > 12 && half[0] < 60 && half[1] < half[0] / 2, "friction");
}

// the hand, compared with what a real one does
static void hand() {
  for (float speed : { 0.3f, 1.0f, 2.0f }) {
    Rig r; r.p.speed = speed; r.still(0, 0); r.p.pushX = 1; r.run(0.1f); r.p.pushX = 0; r.step();
    printf("speed %.1f: a shove of 1 g for 0.1 s gives %.2f of the energy to stand on its head\n", speed, r.m.hd->energy);
    CHECK(r.m.hd->a1 > 0, "pushed the wrong way"); CHECK(r.m.hd->energy > 0.04f, "a shove is not felt");
  }
  // a very short push moves only the point it hangs on: the tip gets just the speed of the push, whatever the arms do
  { Rig r; r.p.rub = 0; r.still(0, 0); r.p.pushX = 1; r.step(0.002f); const float v = ARM1 * r.m.hd->w1 + ARM2 * r.m.hd->w2; CHECK(fabsf(v / (PULL * 0.002f) - 1) < 0.02f, "a push of %.4f gives %.4f", PULL * 0.002f, v); }
  // hanging still, turned like a wheel by 90 degrees in half a second, both ways: it goes on hanging down
  for (int dir = -1; dir <= 1; dir += 2) {
    Rig q; q.still(0, 0); float most = 0;
    for (int i = 1; i <= 65; i++) { const float a = dir * 1.5708f * std::min(1.0f, i / 22.0f); q.p.turn = i <= 22 ? dir * 1.5708f * 43 / 22 : 0; q.down(a); q.step(); most = std::max(most, std::max(fabsf(q.m.hd->a1 - a), fabsf(q.m.hd->a2 - a))); }
    printf("turned by 90 degrees: it swings by at most %.1f degrees\n", most * 57.3f); CHECK(most < 0.1f, "it does not go on hanging down: %f", most);
  }
  // lying flat and still, turned like a plate: the arms stay in the room, only the bearing drags a little
  { Rig f; f.p.gy = 0; f.still(1, 2); f.p.turn = 3.1416f; f.run(0.5f); CHECK(fabsf(f.m.hd->a1 - 1 - 1.5708f) < 0.15f && fabsf(f.m.hd->a2 - 2 - 1.5708f) < 0.15f, "dragged along: %f %f", f.m.hd->a1 - 1, f.m.hd->a2 - 2); CHECK(f.m.hd->w1 < 0, "friction pulls the wrong way");
    f.p.rub = 1; f.p.turn = 1; f.run(20); CHECK(fabsf(f.m.hd->w1 + 1) < 0.05f && fabsf(f.m.hd->w2 + 1) < 0.05f, "with much friction it turns along in the end: %f %f", f.m.hd->w1, f.m.hd->w2); }
  // swung in the hand in time with it, it goes over the top
  double sum = 0; float top = 0; long n = 0;
  for (uint32_t seed = 1; seed < 20; seed++) {
    Rig r(64, 64, seed); r.still(0.1f * seed / 20, 0);
    for (float t = 0; t < 20; t += 1 / 43.0f) { r.p.pushX = r.m.hd->a1 < 0 && r.m.hd->w1 > 0 ? 0.5f : r.m.hd->a1 > 0 && r.m.hd->w1 < 0 ? -0.5f : 0; r.step(); if (t > 5) { sum += r.m.hd->energy; n++; top = std::max(top, r.m.hd->energy); } }
  }
  printf("pushed in time with 0.5 g: energy %.2f, highest %.2f\n", sum / n, top); CHECK(sum / n > 0.6 && top > 1, "the hand does not pump"); CHECK(top < 6, "too wild");
}

// left alone for minutes it goes on, and never the same way
static void alone() {
  for (int flat = 0; flat < 2; flat++) for (uint32_t seed = 1; seed < 6; seed++) {
    Rig r(64, 64, seed); r.p.alive = true; if (flat) r.p.gy = 0; r.run(300);
    Rig q(64, 64, seed); q.p = r.p; q.state = r.state; q.attach(); q.m.hd->a2 += 0.001f;
    std::vector<char> seen(32 * 32); float slow = 9, apart = 0, x, y, u, v;
    for (int i = 0; i < 43 * 120; i++) { r.step(); q.step(); r.m.tip(x, y); q.m.tip(u, v); seen[int(y) / 2 * 32 + int(x) / 2] = 1; slow = std::min(slow, r.m.hd->energy); apart = std::max(apart, hypotf(x - u, y - v)); }
    const long cells = std::count(seen.begin(), seen.end(), 1);
    CHECK(slow > 0.15f, "it stops: %f", slow); CHECK(cells > (flat ? 450 : 350), "always the same: %ld", cells); CHECK(flat || apart > 15, "seed %u: not chaotic, %f", seed, apart);   // flat it changes all the time, but not always chaotically
  }
  Rig r; r.p.alive = true; r.still(0, 0); r.run(40); CHECK(r.m.hd->energy > 0.3f, "the clockwork does not start it: %f", r.m.hd->energy);
  Rig d; d.p.rub = 0.5f; d.p.alive = false; double e = 0; for (int i = 0; i < 43 * 120; i++) { d.p.gx = d.p.gy = 0; d.m.autopilot(d.p); d.step(); if (i > 43 * 60) e += d.m.hd->energy / (43 * 60); }
  printf("demo with friction: energy %.2f\n", e); CHECK(e > 0.05, "the demo does not push");
}

// however the panel is turned, what is drawn stays on its LEDs
static void painted() {
  for (int flat = 0; flat < 2; flat++) for (int dir = -1; dir <= 1; dir += 2) {
    Rig r; r.p.trail = 1; r.p.arms = 0; if (flat) r.p.gy = 0; r.step(); r.m.again(0); r.run(3); r.draw();
    std::vector<uint8_t> was = r.pic; r.p.turn = dir * 6.2832f;
    for (int i = 0; i < 10; i++) { if (!flat) r.down(dir * 1.5708f * (i + 1) / 10); r.step(0.025f); }   // a quarter turn
    r.draw(); long lit = 0, kept = 0; float tx, ty; r.m.tip(tx, ty);
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { const uint8_t *q = &was[(y * 64 + x) * 3]; if (std::max(q[0], std::max(q[1], q[2])) < 90) continue; lit++; kept += r.bright(x, y) > 30; }
    CHECK(lit > 60 && kept > lit * 0.93, "%s, %d: %ld of %ld stay on their LEDs", flat ? "flat" : "upright", dir, kept, lit);   // the light itself has moved on
  }
}

// black is off, the line is bright and has no gaps, and it goes on getting darker until it is gone
static void black() {
  Rig r; r.p.arms = 0; r.p.alive = true; r.run(3); long off = 0, faint = 0, all = 0, gaps = 0, points = 0;
  for (int i = 0; i < 43 * 60; i++) {
    r.step(); if (i % 9) continue;
    r.draw(); const auto &q = *r.m.hd;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { const int m = r.bright(x, y); all++; off += !m; faint += m && m < 24; }
    CHECK(q.count < POINTS, "the list is full");
    float x0, y0; r.m.tip(x0, y0); int steps = 0;
    for (int k = q.count - 1; k >= 0 && k > q.count - 60; k--, steps++) {
      const auto &a = q.p[(q.first + k) % POINTS]; const float x = 32 + a.x / 30000.0f * (31 - 0.022f * 64), y = 32 + a.y / 30000.0f * (31 - 0.022f * 64);
      if (uint16_t(uint16_t(q.clock) - a.t) > Pendulum::life(r.p.trail) / 2) break;
      CHECK(hypotf(x - x0, y - y0) < 4, "points too far apart: %f", hypotf(x - x0, y - y0));
      for (float f = 0; f < 1; f += 0.25f) { points++; gaps += r.bright(int(x + (x0 - x) * f), int(y + (y0 - y) * f)) < 90; }
      x0 = x; y0 = y;
    }
  }
  printf("black: %.0f %% of the panel, fainter than 24 of 255: %.1f %%, gaps %ld of %ld\n", 100.0 * off / all, 100.0 * faint / all, gaps, points);
  CHECK(off * 100 > all * 70, "not black enough"); CHECK(faint * 100 < all * 4, "faint light"); CHECK(gaps * 1000 < points, "gaps in the line");
  // the longest line at the highest speed: still no hard end when the list is full
  Rig f; f.p.trail = 1; f.p.rub = 0; f.run(4); for (int i = 0; i < 43 * 20; i++) { if (i % 30 == 0) f.m.again(0); f.step(); }
  printf("longest line: %d points\n", f.m.hd->count);
}

// the arms: seen in every frame from the middle to the light, always dark, and nothing else changes
static void arms() {
  Rig r; r.p.alive = true; r.run(3); std::vector<uint8_t> with; long dark = 0, n = 0, on = 0, wrong = 0; double least = 1e9, most = 0;
  for (int i = 0; i < 43 * 40; i++) {
    r.step(); if (i % 5) continue;
    r.p.arms = 40 / 255.0f; r.draw(); with = r.pic; r.p.arms = 0; r.draw();
    const float k = 31 - 0.022f * 64, ex = 32 + k * ARM1 * sinf(r.m.hd->a1), ey = 32 + k * ARM1 * cosf(r.m.hd->a1); float tx, ty; r.m.tip(tx, ty);
    double light = 0; long own = 0;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
      const uint8_t *a = &with[(y * 64 + x) * 3], *b = r.m.pixel(x, y); if (a[0] == b[0] && a[1] == b[1] && a[2] == b[2]) continue;
      auto away = [&](float ax, float ay, float bx, float by) { const float dx = bx - ax, dy = by - ay, t = std::min(1.0f, std::max(0.0f, ((x + 0.5f - ax) * dx + (y + 0.5f - ay) * dy) / (dx * dx + dy * dy))); return hypotf(x + 0.5f - ax - t * dx, y + 0.5f - ay - t * dy); };
      wrong += std::min(away(32, 32, ex, ey), away(ex, ey, tx, ty)) > 1.7f; on++;
      if (!b[0] && !b[1] && !b[2]) { dark += a[2] <= 60; n++; own++; light += pow(a[1] / 255.0, 2.2) * 255; }
    }
    if (own > 40) { least = std::min(least, light / own); most = std::max(most, light / own); }
    // along both arms something always shines
    for (int s = 0; s <= 40; s++) { const float f = s / 20.0f; const float x = f < 1 ? 32 + (ex - 32) * f : ex + (tx - ex) * (f - 1), y = f < 1 ? 32 + (ey - 32) * f : ey + (ty - ey) * (f - 1); int b = 0; for (int j = int(y - 0.5f); j <= int(y + 0.5f); j++) for (int c = int(x - 0.5f); c <= int(x + 0.5f); c++) b = std::max<int>(b, with[(j * 64 + c) * 3 + 2]); CHECK(b >= 30, "a gap in the arms: %d", b); if (bad > 20) return; }
  }
  printf("arms: %.0f pixels, an LED of them gives %.1f to %.1f of 255 on average\n", double(on) / (43 * 8), least, most);
  CHECK(!wrong, "arms in the wrong place: %ld", wrong); CHECK(dark == n && n > 1000, "arms too bright"); CHECK(least > 1.5 && most < 6 && most < 1.6 * least, "they flicker");
}

// the slider for the arms: 0 = not a trace of them, every step above it shows them whole, and they only ever get brighter
static void faded() {
  const int sizes[][2] = { { 64, 64 }, { 16, 16 }, { 32, 64 }, { 128, 64 } };
  const uint32_t colors[] = { 0, 0xFFFFFF, 0xFF0000, 0x0000FF, 0x203000 };
  for (auto &z : sizes) for (uint32_t color : colors) for (int pose = 0; pose < 6; pose++) {
    const int w = z[0], h = z[1];
    Rig r(w, h, pose + 1); r.p.alive = true; r.p.trail = 0; r.run(2 + pose); r.p.armColor = color;
    const float u = std::min(w, h), k = std::max(1.0f, 0.478f * u - 1), mx = 0.5f * w, my = 0.5f * h, ex = mx + k * ARM1 * sinf(r.m.hd->a1), ey = my + k * ARM1 * cosf(r.m.hd->a1); float tx, ty; r.m.tip(tx, ty);
    auto seen = [&](int v) { return v < 15 ? 0.0 : round(pow(v / 255.0, 2.2) * 255); };   // what an LED makes of it
    std::vector<uint8_t> none; double before = 0; int top = 0;
    for (int v = 0; v <= 255; v++) {
      r.p.arms = v / 255.0f; r.draw();
      if (!v) { none = r.pic; continue; }
      double sum = 0; long more = 0;
      for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int c = 0; c < 3; c++) { const int a = r.m.pixel(x, y)[c], b = none[(y * w + x) * 3 + c]; CHECK(a >= b, "darker with arms"); sum += seen(a) - seen(b); more += a != b; top = std::max(top, a); if (bad > 20) return; }
      CHECK(sum > 0 && more, "step %d shows nothing", v); CHECK(sum >= before * 0.999, "%dx%d %06x: step %d is darker: %.0f after %.0f", w, h, unsigned(color), v, sum, before);
      if (v == 1 && w == 64 && !pose) printf("%06x: the first step gives %.0f in all LEDs together\n", unsigned(color), sum);
      before = sum;
      if (v < 60 || v % 15 == 0) for (int s = 0; s <= 60; s++) { const float f = s / 30.0f, x = f < 1 ? mx + (ex - mx) * f : ex + (tx - ex) * (f - 1), y = f < 1 ? my + (ey - my) * f : ey + (ty - ey) * (f - 1); double b = 0;
        for (int j = std::max(0, int(y - 0.5f)); j <= std::min(h - 1, int(y + 0.5f)); j++) for (int c = std::max(0, int(x - 0.5f)); c <= std::min(w - 1, int(x + 0.5f)); c++) for (int q = 0; q < 3; q++) b = std::max(b, seen(r.m.pixel(c, j)[q]));
        CHECK(b >= 1, "%dx%d %06x: a gap at step %d", w, h, unsigned(color), v); if (bad > 20) return; }
    }
    if (w == 64 && !color && !pose) { r.p.arms = 1; r.draw(); const float hx = 0.5f * (mx + ex), hy = 0.5f * (my + ey); const uint8_t *q = r.m.pixel(int(hx), int(hy)); printf("at its highest the middle of an arm is %d %d %d\n", q[0], q[1], q[2]); CHECK(q[2] > 100, "not bright at the end of the slider"); }
  }
}

// from one frame to the next nothing jumps, also when the clock starts over (after 65 s)
static void smoothly() {
  Rig r; r.p.alive = true; r.run(3); r.draw(); std::vector<uint8_t> was = r.pic; double worst = 0;
  for (int i = 0; i < 43 * 150; i++) {
    r.step(); r.draw(); long sum = 0; const size_t n = 64 * 64 * 3;
    for (size_t k = 0; k < n; k++) sum += abs(r.pic[k] - was[k]);
    worst = std::max(worst, double(sum) / n); was = r.pic;
  }
  printf("change per frame: at most %.1f of 255 on average\n", worst); CHECK(worst < 6, "the picture jumps");
}

static void speed() {
  for (int hard = 0; hard < 2; hard++) {
    Rig r; if (hard) { r.p.trail = r.p.glow = 1; r.p.rub = 0; r.p.speed = 2; } r.run(5); double a = 0, b = 0;
    for (int i = 0; i < 3000; i++) { if (hard && i % 60 == 0) r.m.again(0); auto t = std::chrono::steady_clock::now(); r.step(); auto u = std::chrono::steady_clock::now(); r.draw(); auto v = std::chrono::steady_clock::now(); a += std::chrono::duration<double, std::micro>(u - t).count(); b += std::chrono::duration<double, std::micro>(v - u).count(); }
    printf("%s: %.0f us to move, %.0f us to draw on this PC\n", hard ? "everything at its highest" : "default", a / 3000, b / 3000);
  }
}

// Arguments 0-3 run it in parts, without one everything runs
int main(int argc, char **argv) {
  const int part = argc > 1 ? atoi(argv[1]) : -1;
  auto now = [&](int n) { return part < 0 || part == n; };
  for (int i = 0; i < 256; i++) lut[i] = 0xFF0000 | (255 - i) << 8 | i;
  if (now(0)) anything();
  if (now(1)) { laws(); rest(); hand(); }
  if (now(2)) { alone(); painted(); }
  if (now(3)) { black(); arms(); faded(); smoothly(); speed(); }
  printf(bad ? "%d BAD\n" : "all right\n", bad);
  return bad != 0;
}
