// Test of the hourglass (glass_core.h) on a PC. Argument: part to run (0..4), none = all
//   0 time, 1 turning it by hand and by itself, 2 shape and sizes, 3 bad input and shaking, 4 looks
#include "../glass_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltglass;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); puts(""); } } while (0)

struct Sim {
  int w, h;
  std::vector<uint32_t> state, work;
  Glass g;
  Params p { 1 / 43.0f, 0, 1, 0, 250, 10, 0.6f, 0.5f, false, true };
  Sim(int w, int h) : w(w), h(h), state(Glass::stateSize(w, h) / 4 + 1), work(Glass::workSize(w, h) / 4 + 1) { p.pull = 250.0f * h / 64; }
  void step() {
    std::vector<uint32_t> moved(state);          // WLED may move the state between frames
    state.swap(moved);
    for (auto &x : work) x = 0xA5A5A5A5;         // nothing in the work area may be needed again
    g.attach((uint8_t *)state.data(), (uint8_t *)work.data(), w, h, 7);
    g.prepare();
    g.step(p);
  }
  // every grain on a pixel of its own, inside the glass
  void sane(const char *what) {
    std::vector<int> seen(w * h, 0);
    int n = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (g.sand.grainAt(x, y) >= 0) {
      n++;
      CHECK(g.partAt(x, y) == INSIDE, "%s %dx%d: grain in the wall at %d,%d", what, w, h, x, y);
    }
    CHECK(n == g.sand.hd->count, "%s %dx%d: %d grains seen, %d expected", what, w, h, n, g.sand.hd->count);
  }
  // seconds until all the sand is through, or -1
  float run(float most) {
    float t = 0;
    do { step(); t += p.dt; if (t > most) return -1; } while (g.hd->above > 0);
    return t;
  }
};

static const int sizes[][2] = { {64, 64}, {64, 32}, {32, 64}, {16, 16}, {7, 14}, {33, 41}, {65, 65}, {128, 64}, {8, 32}, {20, 15}, {96, 128} };

static void time() {
  for (const auto &z : sizes) for (float secs : { 10.0f, 60.0f, 600.0f }) for (float dir : { 1.0f, -1.0f }) {
    if (secs > 60 && (dir < 0 || z[1] > 65)) continue;
    for (float amount : { 0.0f, 0.5f, 1.0f }) for (float grip : { 0.0f, 0.5f, 1.0f }) {
      if (secs > 60 && (amount == 0.5f || grip == 0.5f)) continue;
      Sim s(z[0], z[1]);
      s.p.seconds = secs; s.p.amount = amount; s.p.grip = grip; s.p.gy = dir;
      if (secs > 10) s.p.dt = 0.05f;
      const float t = s.run(secs * 3);
      s.sane("time");
      CHECK(fabsf(t - secs) < 0.3f + secs * 0.02f, "%dx%d %gs amount %g grip %g pull %g: took %.2f s, %d grains", z[0], z[1], secs, amount, grip, dir, t, s.g.sand.hd->count);
    }
  }
}

static uint32_t r = 1;
static float rnd() { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (r >> 8) / 8388608.0f - 1.0f; }

static void turning() {
  for (const auto &z : sizes) for (int sign : { 1, -1 }) {
    Sim s(z[0], z[1]);
    s.p.seconds = 20;
    const float first = 6;
    for (float t = 0; t < first; t += s.p.dt) s.step();
    const int total = s.g.sand.hd->count, below = total - s.g.hd->above;
    // turned over by hand within a second
    for (float a = 0; a < 1; a += s.p.dt) { s.p.gx = sinf(a * 3.1416f) * sign; s.p.gy = cosf(a * 3.1416f); s.step(); }
    s.p.gx = 0; s.p.gy = -1;
    const float t = s.run(60), want = 20.0f * below / total;
    CHECK(s.g.sand.hd->count == total, "%dx%d: sand lost", z[0], z[1]);
    CHECK(fabsf(t - want) < 1.8f, "%dx%d hand: %.1f s, expected %.1f", z[0], z[1], t, want);
    s.sane("hand");
  }
  // by itself: five times over, always in the same time
  for (const auto &z : sizes) {
    Sim s(z[0], z[1]);
    s.p.turnItself = true;
    float t = 0, from = 0; int turns = 0, was = 0;
    while (turns < 5 && t < 120) {
      s.step(); t += s.p.dt;
      if (s.g.hd->over != was) { was = s.g.hd->over; turns++; CHECK(fabsf(t - from - (10 + REST_TIME + TURN_TIME)) < 1.0f, "%dx%d: turn %d after %.1f s", z[0], z[1], turns, t - from); from = t; }
    }
    CHECK(turns == 5, "%dx%d: %d turns", z[0], z[1], turns);
    s.sane("itself");
  }
  // on its side or flat it rests, a new filling starts in the bulb that is up
  for (int k = 0; k < 3; k++) {
    Sim s(64, 64);
    for (int i = 0; i < 100; i++) s.step();
    s.p.gx = k == 0 ? 1 : k == 1 ? -1 : 0; s.p.gy = 0;
    for (int i = 0; i < 100; i++) s.step();
    const int above = s.g.hd->above;
    int upper = 0, later = 0;
    for (unsigned i = 0; i < s.g.sand.hd->count; i++) upper += s.g.sand.rowOf(i) < 32;
    for (int i = 0; i < 500; i++) s.step();
    for (unsigned i = 0; i < s.g.sand.hd->count; i++) later += s.g.sand.rowOf(i) < 32;
    CHECK(upper == later, "at rest %d: %d then %d in the first bulb (%d)", k, upper, later, above);
    s.p.gx = 0; s.p.gy = -1; s.g.refill(); s.step();
    CHECK(s.g.left() > 0.95f, "refill upside down: %.2f left", s.g.left());
  }
  // filled again while it lies: stood up the same way as before it has to run
  r = 1;
  for (int k = 0; k < 60; k++) for (int way : { 1, -1 }) {
    Sim s(64, k & 1 ? 64 : 32);
    s.p.gy = way;
    auto lie = [&](int n) { for (int i = 0; i < n; i++) { s.p.gx = k % 3 ? 0.0f : 1.0f; s.p.gy = 0.03f * rnd(); s.step(); } };
    if (k < 20 && way > 0) lie(60);          // the effect starts lying
    else {
      s.run(20); lie(60);
      if (k % 2) s.g.refill(); else if (k % 4) s.p.amount = 0.8f; else s.p.seconds = 12;
      lie(60);
    }
    s.p.gx = 0; s.p.gy = way;
    for (int i = 0; i < 10; i++) s.step();
    CHECK(s.g.left() > 0.7f, "filled while lying (%d, %d): %.2f left", k, way, s.g.left());
  }
  // the least pull that the slider gives still keeps the time
  for (float amount : { 0.6f, 1.0f }) for (float secs : { 10.0f, 20.0f }) {
    Sim s(64, 64);
    s.p.pull = 0.7f * 250; s.p.amount = amount; s.p.seconds = secs;
    const float t = s.run(60);
    CHECK(fabsf(t - secs) < 1.2f, "least pull, amount %g: %.1f s instead of %g", amount, t, secs);
  }
  // hanging a little crooked it still runs on time; leaning far, what is left waits and runs when it stands
  for (int deg : { -16, -8, 8, 16, 35 }) for (float secs : { 10.0f, 60.0f }) for (float grip : { 0.0f, 0.5f, 1.0f }) {
    Sim s(64, 64);
    s.p.seconds = secs; s.p.grip = grip;
    s.p.gx = sinf(deg / 57.3f); s.p.gy = cosf(deg / 57.3f);
    float t = s.run(secs * 1.5f);
    if (deg < 20) CHECK(fabsf(t - secs) < 1.0f, "leaning %d, %g s, grip %g: %.1f s, %d left", deg, secs, grip, t, s.g.hd->above);
    s.p.gx = 0; s.p.gy = 1;
    t = s.g.hd->above ? s.run(secs + 5) : 0;
    CHECK(t >= 0, "leaning %d, then upright: %d left", deg, s.g.hd->above);
  }
}

// What is seen: the stream runs down, grains do not jump, the clock survives knocks, the end is shown
static void looks() {
  for (const auto &z : sizes) for (float fps : { 15.0f, 20.0f, 30.0f, 43.0f }) {
    Sim s(z[0], z[1]);
    s.p.seconds = 600; s.p.dt = 1 / fps;
    for (int i = 0; i < 30; i++) s.step();
    int was = int(s.g.hd->drip), back = 0, n = 0;
    for (int i = 0; i < 200; i++) {
      s.step();
      const int now = int(s.g.hd->drip), by = (now - was + DRIP) % DRIP;
      back += by > 1; n += by; was = now;
    }
    CHECK(back == 0 && n > 20, "%dx%d at %g fps: stream %d steps back, %d down", z[0], z[1], fps, back, n);
  }
  {
    // a drop keeps its colour on the way down, and the stream follows a tilt at once
    Sim s(64, 64);
    s.p.seconds = 60;
    int changed = 0, off = 0, seen = 0;
    std::vector<int> was;
    for (int i = 0; i < 1500; i++) {
      if (i == 1000) { s.p.gx = 0.5f; s.p.gy = 0.866f; }
      s.step();
      std::vector<int> now(64, -1);
      for (int y = 33; y < 62; y++) for (int x = 0; x < 64; x++) if (s.g.partAt(x, y) == INSIDE && s.g.dripAt(x, y)) {
        now[y] = s.g.dripColor(y); seen++;
        if (i == 1020 && y > 45) off += x <= 32;
      }
      for (int y = 34; y < 62 && i; y++) if (now[y] >= 0 && was[y] < 0 && was[y - 1] >= 0) changed += now[y] != was[y - 1];
      was = now;
    }
    CHECK(seen > 1000 && changed == 0, "%d drops, %d changed their colour", seen, changed);
    CHECK(off == 0, "the stream does not follow the tilt");
  }
  for (const auto &z : { sizes[0], sizes[1], sizes[2] }) {
    // 10 minutes, knocked about for 0.3 s every 20 s, with the noise of the sensor
    Sim s(z[0], z[1]);
    s.p.seconds = 600; s.p.dt = 0.05f;
    float t = 0;
    for (int i = 0; t < 1200; i++) {
      const bool knock = i % 400 >= 200 && i % 400 < 206;
      s.p.gx = 0.02f * rnd() + (knock ? 1.2f * rnd() : 0); s.p.gy = 1 + 0.02f * rnd() + (knock ? 1.2f * rnd() : 0);
      s.p.jolt = knock ? 0.3f : 0;
      s.step(); t += s.p.dt;
      if (!knock && s.g.hd->above == 0) break;
    }
    CHECK(fabsf(t - 600) < 12, "%dx%d knocked: %.0f s", z[0], z[1], t);
  }
  for (float gy : { 1.0f, 0.0f }) {
    // laid down just after the end: the flash ends all the same
    Sim s(64, 64);
    s.run(20);
    for (int i = 0; i < 20; i++) s.step();
    s.p.gx = gy; s.p.gy = 0;
    for (int i = 0; i < 200; i++) s.step();
    CHECK(s.g.hd->done > REST_TIME, "the flash stands still at %.2f s", s.g.hd->done);
    // stood up again, another time starts it over
    s.p.gx = 0; s.p.gy = 1; for (int i = 0; i < 100; i++) s.step();
    CHECK(s.g.hd->above == 0, "starts without being asked");
    s.p.seconds = 20; s.step();
    CHECK(s.g.left() > 0.95f, "another time: %.2f left", s.g.left());
    const float t = s.run(40);
    CHECK(fabsf(t - 20) < 0.7f, "another time: %.1f s", t);
  }
  {
    // filled again in the middle of a turn: the glass finishes the turn without a jump
    Sim s(64, 64);
    for (int i = 0; i < 100; i++) s.step();
    s.g.turn();
    float was = 0; int jumps = 0;
    for (int i = 0; i < 200; i++) { if (i == 40) s.g.refill(); s.step(); const float now = s.g.hd->turning; jumps += now < was && was < 0.95f; was = now; }
    CHECK(jumps == 0 && s.g.hd->over == 1, "%d jumps", jumps);
    CHECK(s.g.left() > 0.6f, "not filled after the turn: %.2f", s.g.left());
  }
  for (float pull : { 0.17f, 0.25f, 0.5f }) for (float lean : { 0.0f, 0.5f, 1.2f }) {
    // leaning back or aside, with noise: when it has run through the sand lies still
    Sim s(64, 64);
    s.p.seconds = pull < 0.3f ? 10 : 1e6f;
    for (int i = 0; i < 200; i++) s.step();
    int moved = 0;
    std::vector<int> was;
    for (int i = 0; i < 1500; i++) {
      s.p.gx = pull * sinf(lean) + 0.025f * rnd(); s.p.gy = pull * cosf(lean) + 0.025f * rnd(); s.step();
      std::vector<int> now;
      for (int k = 0; k < 64 * 64; k++) now.push_back(s.g.sand.grainAt(k % 64, k / 64));
      if (i > 1000) moved += now != was;
      was = now;
    }
    CHECK(moved < 25, "%g g, leaning %g: trembles in %d of 500 frames", pull, lean, moved);
  }
}

static void shape() {
  for (int w = 7; w <= 255; w += w < 70 ? 1 : 37) for (int h = 14; h <= 255; h += h < 70 ? 1 : 37) {
    CHECK(Glass::stateSize(w, h) > 0, "%dx%d refused", w, h);
    Sim s(w, h);
    s.step();
    s.sane("shape");
    CHECK(s.g.sand.hd->count > 0, "%dx%d: no sand", w, h);
    int inside = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
      const Part p = s.g.partAt(x, y);
      CHECK(p == s.g.partAt(w - 1 - x, y) && p == s.g.partAt(x, h - 1 - y), "%dx%d: not even at %d,%d", w, h, x, y);
      if (p != INSIDE) continue;
      inside++;
      CHECK(x > 0 && x < w - 1 && y > 0 && y < h - 1, "%dx%d: open at the edge %d,%d", w, h, x, y);
      if (x > 0 && x < w - 1) CHECK(s.g.partAt(x - 1, y) != AIR && s.g.partAt(x + 1, y) != AIR && s.g.partAt(x, y - 1) != AIR && s.g.partAt(x, y + 1) != AIR, "%dx%d: hole at %d,%d", w, h, x, y);
    }
    CHECK(inside > 4, "%dx%d: only %d pixels inside", w, h, inside);
  }
  CHECK(Glass::stateSize(6, 64) == 0 && Glass::stateSize(64, 13) == 0 && Glass::stateSize(256, 64) == 0, "impossible sizes");
}

static void wild() {
  uint32_t r = 1;
  auto rnd = [&]() { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (r >> 8) / 16777216.0f; };   // 0..1
  for (const auto &z : sizes) {
    Sim s(z[0], z[1]);
    for (int i = 0; i < 4000; i++) {
      s.p.dt = i % 97 == 0 ? NAN : i % 89 == 0 ? 1e9f : i % 83 == 0 ? -1 : rnd() * 0.1f;
      s.p.gx = i % 79 == 0 ? NAN : (rnd() - 0.5f) * 4; s.p.gy = i % 73 == 0 ? INFINITY : (rnd() - 0.5f) * 4;
      s.p.jolt = i % 5 ? 0 : rnd() * 5;
      if (i % 400 == 0) { s.p.amount = i % 1200 ? rnd() * 1.4f - 0.2f : NAN; s.p.seconds = i % 800 ? rnd() * 20 : NAN; s.p.turnItself = rnd() > 0.5f; s.p.keepLayers = rnd() > 0.5f; }
      if (i % 611 == 610) s.g.turn();
      s.step();
      if (i % 40 == 0) s.sane("wild");
      for (int y = 0; y < z[1]; y++) for (int x = 0; x < z[0]; x++) { int a, b; if (s.g.look(x, y, a, b)) { s.g.partAt(a, b); s.g.dripAt(a, b); } }
    }
    // it still works afterwards
    s.p = Params { 1 / 43.0f, 0, 1, 0, 250.0f * z[1] / 64, 10, 0.6f, 0.5f, false, true };
    for (int i = 0; i < 100; i++) s.step();   // a turn that was under way
    s.g.refill();
    const float t = s.run(30);
    CHECK(fabsf(t - 10) < 0.6f, "%dx%d after bad input: %.1f s", z[0], z[1], t);
  }
}

int main(int argc, char **argv) {
  const int part = argc > 1 ? atoi(argv[1]) : -1;
  if (part < 0 || part == 0) time();
  if (part < 0 || part == 1) turning();
  if (part < 0 || part == 2) shape();
  if (part < 0 || part == 3) wild();
  if (part < 0 || part == 4) looks();
  puts(bad ? "FAILED" : "ALL OK");
  return bad != 0;
}
