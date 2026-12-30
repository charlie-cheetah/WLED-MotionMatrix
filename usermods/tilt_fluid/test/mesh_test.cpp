// Checks of the elastic mesh: it bends to the side it should with every movement, swings and comes to rest, does not tremble
// from noise, a wave runs outwards from the tap and lights up what it passes, all sizes, broken input. Taps on the case go
// through a model of the panel and its sensor: felt, once each, on the right side; shaking, turning and noise are no taps.
#include "../mesh_core.h"
#include "../knock_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <chrono>
using namespace tiltmesh;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static uint32_t lut[256];

struct Rig {
  int w, h, n; std::vector<uint32_t> state; std::vector<uint8_t> pic; Mesh m; Params p;
  Rig(int w_ = 64, int h_ = 64, int n_ = 8) : w(w_), h(h_), n(n_), state((Mesh::stateSize(w_, h_) + 3) / 4, 0xA5A5A5A5), pic(Mesh::pictureSize(w_, h_), 0x5A) { p.colors = lut; attach(); }   // exact size, so that ASan sees overruns
  void attach() { m.attach((uint8_t *)state.data(), w, h, n, 0, 5); }
  void step(float dt = 1 / 43.0f) { p.dt = dt * p.speed; attach(); m.step(p); p.tap = 0; }
  void run(float secs, float dt = 1 / 43.0f) { for (float t = 0; t < secs - 1e-4f; t += dt) step(dt); }
  void draw() { m.render(p, pic.data()); }
  int bright(int x, int y) const { const uint8_t *q = m.pixel(x, y); return std::max(q[0], std::max(q[1], q[2])); }
  Mesh::Knot mid() const { return m.knot(m.hd->nx / 2, m.hd->ny / 2); }
};

static void anything() {
  for (auto &z : { std::pair<int,int>{7,64}, {64,7}, {0,0}, {256,64} }) CHECK(!Mesh::fits(z.first, z.second) && !Mesh::stateSize(z.first, z.second), "%dx%d is not for this", z.first, z.second);
  static const int sizes[][2] = { {64,64}, {64,32}, {32,64}, {8,8}, {8,255}, {16,16}, {128,64}, {255,255}, {33,17}, {255,8} };
  for (auto &z : sizes) for (int broken = 0; broken < 2; broken++) {
    Rig r(z[0], z[1]);
    for (int i = 0; i < 1500; i++) {
      auto odd = [&](float a, float b, int n) { return broken && i % n == 0 ? (i & 1 ? NAN : i & 2 ? INFINITY : -INFINITY) : rand() % 3 ? rf(a, b) : rand() % 2 ? a : b; };
      if (i % 20 == 0 || broken) {
        r.p.gx = odd(-2, 2, 7); r.p.gy = odd(-2, 2, 11); r.p.gz = odd(-2, 2, 13); r.p.pushX = odd(-4, 4, 17); r.p.pushY = odd(-4, 4, 19); r.p.pushZ = odd(-4, 4, 23);
        r.p.turnX = odd(-20, 20, 29); r.p.turnY = odd(-20, 20, 31); r.p.turnZ = odd(-20, 20, 37);
        r.p.soft = odd(-0.2f, 1.2f, 41); r.p.swing = odd(-0.2f, 1.2f, 43); r.p.line = odd(-0.2f, 1.2f, 59); r.p.demo = rand() % 4 == 0; r.p.taps = rand() % 4 > 0; r.n = rand() % 16;
      }
      if (i % 17 == 0) { r.p.tap = odd(0, 2, 34); r.p.tapX = odd(-3, 3, 51); r.p.tapY = odd(-3, 3, 68); }
      r.p.dt = odd(0.0005f, 0.08f, 47); r.p.speed = odd(0.2f, 2, 53);
      r.attach(); r.m.step(r.p); r.p.tap = 0;
      if (i % 5 == 0) r.draw();
      if (i % 200 == 199) r.m.anywhere();
      for (int b = 0; b < r.m.hd->ny; b++) for (int a = 0; a < r.m.hd->nx; a++) { const auto &k = r.m.knot(a, b); CHECK(fabsf(k.x) <= 0.9f && fabsf(k.y) <= 0.9f && k.z >= -0.8f && k.z <= 0.9f, "%dx%d: insane", z[0], z[1]); }
      const int nx = r.m.hd->nx, ny = r.m.hd->ny; float x, y;
      for (int c = 0; c < 4; c++) { r.m.project(c & 1 ? nx - 1 : 0, c & 2 ? ny - 1 : 0, x, y); CHECK(fabsf(x - (c & 1 ? r.w - 0.5f : 0.5f)) < 0.01f && fabsf(y - (c & 2 ? r.h - 0.5f : 0.5f)) < 0.01f, "%dx%d: corner %d at %.2f, %.2f", z[0], z[1], c, x, y); }
      if (i % 5 == 0) CHECK(r.bright(0, 0) > 60 && r.bright(r.w - 1, 0) > 60 && r.bright(0, r.h - 1) > 60 && r.bright(r.w - 1, r.h - 1) > 60, "%dx%d: a corner is not lit", z[0], z[1]);
      if (bad > 20) return;
    }
    r.p = Params(); r.p.colors = lut; r.n = 8; r.run(15); r.draw();
    CHECK(r.m.bent() < 0.35f, "%dx%d: bent by %.2f at rest", z[0], z[1], r.m.bent());
    int lit = 0, dim = 0; for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) { const int b = r.bright(x, y); lit += b > 0; dim += b > 0 && b < 24; }
    CHECK(lit > 0 && dim == 0, "%dx%d: %d lit, %d too faint", z[0], z[1], lit, dim);
    if (z[0] == 64) { printf("%dx%d, %dx%d knots: %.0f %% of the panel is perfectly black\n", z[0], z[1], r.m.hd->nx, r.m.hd->ny, 100 - 100.0f * lit / (r.w * r.h)); CHECK(lit < r.w * r.h * 0.62f, "too full"); }
  }
}

// thicker and thicker lines, 0 = only the knots, and black between them at every width
static void widths() {
  for (int n : { 5, 8, 12 }) {
    int was = 0;
    printf("%d knots, share of the panel that is lit by line width:", n);
    for (int s = 0; s <= 255; s += 51) { Rig r(64, 64, n); r.p.line = s / 255.0f; r.run(3); r.draw(); int lit = 0; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) lit += r.bright(x, y) > 0; printf(" %d%%", lit * 100 / 4096); CHECK(lit >= was && (s < 200 || n == 12 || lit > was), "width %d is not thicker", s); CHECK(lit < 4096 * 0.93f, "no black left"); was = lit; }
    printf("\n");
  }
}

static void moves() {
  // it hangs towards the side that is down, whichever that is, and into the panel when that lies on its back
  for (int d = 0; d < 8; d++) { Rig r; r.p.gx = sinf(d * 0.7854f); r.p.gy = cosf(d * 0.7854f); r.run(12); float x = 0, y = 0; for (int i = 0; i < 64; i++) { x += r.m.knot(i % 8, i / 8).x / 64; y += r.m.knot(i % 8, i / 8).y / 64; }
    CHECK(x * r.p.gx + y * r.p.gy > 0.03f && fabsf(x * r.p.gy - y * r.p.gx) < 0.02f, "side %d: hangs to %.3f, %.3f", d * 45, x, y); }
  { Rig r; r.p.gy = 0; r.p.gz = 1; r.run(12); CHECK(r.mid().z > 0.1f, "on its back it sags by %.2f", r.mid().z); r.p.gz = -1; r.run(12); CHECK(r.mid().z < -0.08f, "face down it sags by %.2f", r.mid().z); }
  // a shove, then it swings a few times and rests. As strong at every speed and frame rate
  for (float speed : { 0.3f, 1.0f, 2.0f }) for (float fps : { 20.0f, 43.0f, 100.0f }) {
    Rig r; r.p.speed = speed; r.p.gy = 0; r.run(10 / speed, 1 / fps); const float rest = r.mid().x;
    float most = 0; r.p.pushX = 1; for (float t = 0; t < 0.15f - 1e-4f; t += 1 / fps) { r.step(1 / fps); most = std::max(most, fabsf(r.mid().x - rest)); } r.p.pushX = 0; float was = 0, late = 0; int turns = 0;
    for (float t = 0; t < 8 / speed; t += 1 / fps) { r.step(1 / fps); const float x = r.mid().x - rest; most = std::max(most, fabsf(x)); if (x * was < 0 && fabsf(x - was) > 0.002f) turns++; if (x) was = x; if (t > 6 / speed) late = std::max(late, fabsf(x)); }
    if (fps == 43) printf("speed %.1f: a shove of 1 g for 0.15 s moves the middle by %.1f pixels, it swings through %d times\n", speed, most * 32, turns);
    CHECK(most * 32 > 3 && most * 32 < 26, "shove: %.1f pixels", most * 32); CHECK(turns >= 3 && turns < 40, "swings %d times", turns); CHECK(late < 0.02f, "does not rest: %.3f", late);
  }
  // turned: the knots are left behind
  { Rig r; r.p.gy = 0; r.run(5); r.p.turnZ = 3; r.step(); CHECK(r.m.knot(4, 0).u < 0 && r.m.knot(4, 7).u > 0 && r.m.knot(0, 4).v > 0 && r.m.knot(7, 4).v < 0, "clockwise, but not left behind"); }
  { Rig r; r.p.gy = 0; r.run(5); const float a = r.m.knot(4, 7).w, b = r.m.knot(4, 0).w; r.p.turnX = 3; r.step(); CHECK(r.m.knot(4, 7).w < a - 0.5f && r.m.knot(4, 0).w > b + 0.5f, "the lower edge goes away, its knots should seem nearer"); }
  { Rig r; r.p.gy = 0; r.run(5); const float a = r.m.knot(0, 4).w, b = r.m.knot(7, 4).w; r.p.turnY = 3; r.step(); CHECK(r.m.knot(0, 4).w < a - 0.5f && r.m.knot(7, 4).w > b + 0.5f, "the left edge goes away, its knots should seem nearer"); }
  // noise of the sensor
  { Rig a, b; float most = 0; for (int i = 0; i < 2000; i++) { a.p.pushX = rf(-0.01f, 0.01f); a.p.pushZ = rf(-0.01f, 0.01f); a.p.turnZ = rf(-0.02f, 0.02f); a.step(); b.step(); most = std::max(most, std::max(fabsf(a.mid().x - b.mid().x), fabsf(a.mid().z - b.mid().z))); } printf("noise moves it by %.2f pixels\n", most * 32); CHECK(most * 32 < 0.5f, "trembles"); }
}

static void waves() {
  for (float speed : { 0.5f, 1.0f, 2.0f }) for (int from = 0; from < 3; from++) {
    Rig r; r.p.speed = speed; r.run(3); r.p.tap = 1; r.p.tapX = from ? -0.8f : 0; r.p.tapY = from == 2 ? 0.8f : 0;
    Rig q; q.p = r.p; q.state = r.state; q.attach(); q.p.tap = 0;   // the same without the tap
    float was = -1, high = 0; int n = 0; bool out = true;
    for (; n < 400; n++) {
      r.step(); r.draw(); q.step();
      if (r.m.hd->wave[0].power <= 0) break;
      float at = 0, most = 0; for (float d = 0; d < 2.3f; d += 0.01f) { const float v = r.m.lit(r.p.tapX + d * (from ? 0.7071f : 1), r.p.tapY + d * (from == 2 ? -0.7071f : from ? 0.7071f : 0)); if (v > most) { most = v; at = d; } }
      if (most > 0.5f && at < 1.5f) { if (at <= was) out = false; was = at; }
      for (int i = 0; i < 64; i++) high = std::max(high, q.m.knot(i % 8, i / 8).z - r.m.knot(i % 8, i / 8).z);
    }
    CHECK(out && was > 0.7f, "the wave does not run outwards (%.2f)", was); CHECK(n / 43.0f * speed > 0.5f && n / 43.0f * speed < 1.6f, "the wave takes %.2f s", n / 43.0f); CHECK(high > 0.15f, "the wave does not bend it: %.3f", high);
    if (speed == 1) printf("wave from %s: over after %.2f s\n", from == 0 ? "the middle" : from == 1 ? "the side" : "a corner", n / 43.0f);
  }
  Rig r; r.p.gy = 0; r.run(3); r.draw(); long before = 0, after = 0; for (uint8_t v : r.pic) before += v; r.p.tap = 1; float near = 0; for (int i = 0; i < 12; i++) { r.step(); near = std::min(near, r.mid().z); } r.draw(); for (uint8_t v : r.pic) after += v;
  printf("the wave: %.0f %% more light, the middle comes nearer by %.2f\n", 100.0 * after / before - 100, -near); CHECK(after > before * 1.15 && near < -0.12f, "the wave is not seen");
  for (int i = 0; i < 50; i++) { r.p.tap = 1; r.p.tapX = rf(-1, 1); r.step(); } CHECK(r.m.hd->tapped == 51, "waves lost"); r.run(3); for (auto &q : r.m.hd->wave) CHECK(q.power == 0, "a wave never ends");
  { Rig q; q.m.autopilot(q.p); q.run(60); CHECK(q.m.hd->tapped > 5 && q.m.hd->tapped < 30, "demo: %d waves in a minute", q.m.hd->tapped); }
  // switched off: neither a tap nor the demo nor the switch itself sends a wave, but one on its way goes on
  { Rig q; q.p.tap = 1; q.step(); q.p.taps = false; q.m.again(0); q.step(); CHECK(q.m.hd->wave[0].power > 0, "switched off, the wave stops at once"); for (int i = 0; i < 100; i++) { q.p.tap = 1; q.step(); } q.m.autopilot(q.p); q.run(60); CHECK(q.m.hd->tapped == 1, "switched off: %d waves", q.m.hd->tapped);
    q.p.demo = false; q.p.taps = true; q.m.again(0); q.step(); CHECK(q.m.hd->tapped == 1, "switched on, a wave comes by itself"); q.p.tap = 1; q.step(); CHECK(q.m.hd->tapped == 2, "switched on, taps do nothing"); }
  { Rig q; q.p.tap = 1; q.step(); q.n = 11; q.step(); CHECK(q.m.hd->nx == 11 && q.m.hd->wave[0].power > 0, "another number of knots ends the wave"); }
}

// A panel of 32 cm in the hand, its sensor (30 Hz, 224 readings per second), and the main loop, which looks every 8 ms or later
struct Panel {
  static constexpr double DT = 1 / 8000.0, HALF = 0.16;
  double v[3] = {}, x[3] = {}, w[3] = {}, q[3] = {};   // speed, place, turning, angle
  double f1[6] = {}, f2[6] = {}, seen[6] = {}; double t = 0, sample = 0, poll = 0, moved[3] = {}, twist[3] = {}; float g[3] = { 0, 1, 0 }; double ring = 0, ringA = 0;
  double hand = 25; float noise = 0.003f; bool busy = true; tiltknock::Knock k;
  double hit[3] = {}, at[2] = {}, left = 0;
  void tap(double px, double py, double jx, double jy, double jz) { at[0] = px * HALF; at[1] = py * HALF; hit[0] = jx; hit[1] = jy; hit[2] = jz; left = 0.003; ringA = 25 * (fabs(jx) + fabs(jy) + fabs(jz)); ring = t; }   // speed it gives the panel, m/s
  Panel() { f1[0] = -1; }   // it has been upright for long
  void run(double secs) {
    for (double end = t + secs; t < end; t += DT) {
      double a[3], b[3];
      for (int i = 0; i < 3; i++) { a[i] = -2 * hand * v[i] - hand * hand * x[i]; b[i] = -2 * hand * w[i] - hand * hand * q[i]; }
      if (left > 0) {
        left -= DT; const double s = 1 / 0.003, I = HALF * HALF / 3;
        for (int i = 0; i < 3; i++) a[i] += hit[i] * s;
        b[0] += at[1] * hit[2] * s / I; b[1] += -at[0] * hit[2] * s / I; b[2] += (at[0] * hit[1] - at[1] * hit[0]) * s / (2 * I);
      }
      for (int i = 0; i < 3; i++) { v[i] += a[i] * DT; x[i] += v[i] * DT; w[i] += b[i] * DT; q[i] += w[i] * DT; }
      const double r = ringA * exp(-(t - ring) * 60) * sin((t - ring) * 6.2832 * 140);   // the case rings
      double panel[6];
      for (int i = 0; i < 3; i++) { panel[i] = (a[i] + moved[i]) / 9.81 - g[i] + r * (i == 2 ? 1 : 0.3); panel[i + 3] = (w[i] + twist[i]) * 57.29578; }
      const double chip[6] = { -panel[1], panel[0], panel[2], -panel[4], panel[3], panel[5] };
      const double W = 6.2832 * 30;
      for (int i = 0; i < 6; i++) { f2[i] += DT * (W * W * (chip[i] - f1[i]) - 1.4142 * W * f2[i]); f1[i] += DT * f2[i]; }
      if (t >= sample) { sample += 1 / 224.2; for (int i = 0; i < 6; i++) seen[i] = f1[i] + rf(-1, 1) * (i < 3 ? noise : 0.1f); }
      if (t >= poll) { poll = t + 0.008 + (busy ? (rand() % 3 == 0 ? 0.010 : 0.001) : 0.0005); const float acc[3] = { float(seen[0]), float(seen[1]), float(seen[2]) }, rate[3] = { float(seen[3]) + 7, float(seen[4]) - 4, float(seen[5]) + 2 }; k.feed(rate, acc, uint32_t(t * 1000) + 4294960000u); }
    }
  }
  void where(float &px, float &py) {
    float jx, jy; tiltmotion::toPanel(k.acc[0], k.acc[1], 0, false, jx, jy);
    tiltknock::whereTapped(-jx, -jy, -tiltmotion::intoPanel(k.acc[2], false), tiltmotion::turningOnPanel(k.rate[0], k.rate[1], k.rate[2], 0, false), 1, 1, px, py);
  }
};

static float leastAt(int slider) { return 0.5f * exp2f(-4.0f * slider / 31.0f); }   // as in tilt_fluid.cpp

static void taps() {
  // on the front, on nine places, light to hard
  for (double hard : { 0.02, 0.04, 0.10 }) for (int edge = 0; edge < 2; edge++) {
    int felt = 0, twice = 0, right = 0, n = 0; double off = 0, sum = 0;
    for (int i = 0; i < 1000; i++) {
      Panel p; p.run(0.3 + 0.01 * (i % 7)); const int before = p.k.count;
      double x = rf(-0.95f, 0.95f), y = rf(-0.95f, 0.95f);
      if (!edge) p.tap(x, y, 0, 0, hard);
      else { const int s = i % 4; if (s == 0) { x = -1; p.tap(x, y, hard, 0, 0); } if (s == 1) { x = 1; p.tap(x, y, -hard, 0, 0); } if (s == 2) { y = -1; p.tap(x, y, 0, hard, 0); } if (s == 3) { y = 1; p.tap(x, y, 0, -hard, 0); } }
      p.run(0.4); const int c = p.k.count - before; n++;
      if (c >= 1 && p.k.strength > leastAt(18)) { felt++; float u, w; p.where(u, w); const double d = hypot(u - x, w - y); off += d; if (d < 0.7) right++; sum += p.k.strength; }
      if (c > 1) twice++;
    }
    printf("%s, %.2f m/s: %3.0f %% felt (%.2f g), %d twice, place off by %.2f on average, %3.0f %% near\n", edge ? "edge " : "front", hard, 100.0 * felt / n, sum / std::max(felt, 1), twice, off / std::max(felt, 1), 100.0 * right / std::max(felt, 1));
    if (hard >= 0.04) { CHECK(felt > n * 0.95, "taps are not felt");   // 97 to 98 % in 16000 taps of 0.04 m/s on the edge
      CHECK(right > felt * 0.7, "wrong place"); }
    CHECK(twice < n * 0.05, "taps count twice");
  }
  // no taps: at rest, moved slowly, turned, rocked. Shaken: at most the first jerk
  struct { const char *name; double g, hz, turn; int most; } hands[] = { {"at rest", 0, 1, 0, 0}, {"carried about", 0.3, 1, 1, 0}, {"rocked", 0.6, 2, 3, 0}, {"turned fast", 0.3, 1.5, 8, 0}, {"shaken", 1.5, 4, 2, 3}, {"shaken hard", 3, 5, 4, 4} };
  for (auto &h : hands) {
    int worst = 0; for (int s = 0; s < 20; s++) {
      Panel p; p.run(0.3); int n = 0, was = p.k.count; const double ph = rf(0, 6); const int along = s % 3;
      for (double t = 0; t < 10; t += 0.002) { const double up = std::min(1.0, t / 0.15); p.moved[along] = 9.81 * h.g * up * sin(6.2832 * h.hz * t + ph) - 0; p.twist[(along + 1) % 3] = h.turn * up * sin(6.2832 * h.hz * t); p.run(0.002); if (p.k.count != was) { was = p.k.count; n += p.k.strength > leastAt(18); } }
      worst = std::max(worst, n);
    }
    printf("%s for 10 s: at most %d waves\n", h.name, worst); CHECK(worst <= h.most, "%s: %d false taps", h.name, worst);
  }
  // tapped again and again
  { Panel p; p.run(0.3); const int before = p.k.count; for (int i = 0; i < 10; i++) { p.tap(0, 0, 0, 0, 0.06); p.run(0.35); } printf("10 taps in 3.5 s: %d felt\n", p.k.count - before); CHECK(p.k.count - before == 10, "taps in a row"); }
  { tiltknock::Knock k; for (int i = 0; i < 5000; i++) { float a[3], r[3]; for (int j = 0; j < 3; j++) { a[j] = i % 7 == j ? NAN : rf(-4, 4); r[j] = i % 11 == j ? INFINITY : rf(-1000, 1000); } k.feed(r, a, i * (rand() % 40)); float x, y; tiltmotion::Turning t; t.x = k.rate[0]; t.y = k.rate[1]; t.z = k.rate[2]; tiltknock::whereTapped(k.acc[0], k.acc[1], k.acc[2], t, 1, 1, x, y); CHECK(fabsf(x) <= 1 && fabsf(y) <= 1, "broken input: %f %f", x, y); if (bad > 20) return; } }
}

int main() {
  for (int i = 0; i < 256; i++) lut[i] = 0xFF0000u | uint32_t(i) << 8 | uint32_t(255 - i);
  anything(); widths(); moves(); waves(); taps();
  for (int n : { 8, 12 }) { Rig r(64, 64, n); r.p.tap = 1; auto t0 = std::chrono::steady_clock::now(); for (int i = 0; i < 2000; i++) { if (i % 20 == 0) r.p.tap = 1; r.step(); r.draw(); } printf("%d knots: %.0f us per frame on this PC\n", n, std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 2000); }
  printf(bad ? "%d BAD\n" : "all good\n", bad);
  return bad != 0;
}
