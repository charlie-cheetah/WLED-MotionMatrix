// Checks of the game 2048: its rules, and above all the quick movements that play it, through a model of the panel in the
// hand and its sensor, with and without the gyroscope. Argument = seed.
#include "../motion_core.h"
#include "../tiles_core.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
using namespace tilttiles;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { if (++bad < 40) { printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static const char *const NAME[4] = { "right", "down", "left", "up" };

struct Game {
  std::vector<uint32_t> mem; Tiles t; int w, h;
  Game(int w, int h) : mem(Tiles::stateSize(w, h) / 4 + 1), w(w), h(h) { attach(); }
  bool attach() { return t.attach((uint8_t *)mem.data(), w, h, 0, 0, rand()); }
  void step(const Params &p) { t = Tiles(); attach(); t.step(p); }
};

// ---- the panel in the hand ----

// Axes of the picture: x right, y down, z into the panel. g = gravity there; moved with w (rad/s) and a (g)
struct Hand {
  double g[3]; float smooth[3] = {}, off[3], accOff[3], w[3] = {}, a[3] = {}; uint32_t now = 1000; bool first = true, gyroOn, calm = false;
  double t = 0; int fps; double nextFrame = 0;
  tiltmotion::Gyro gyro; tiltmotion::Down down; Flick flick;
  float reach = 0.175f, arm = rf(-0.02f, 0.08f);   // how far behind the panel the wrists turn it, m
  std::vector<int> felt;
  // lean: how far it is tipped back from upright, degrees: 0 upright, 90 lies flat. roll: turned like a steering wheel
  Hand(float lean, float roll, bool gyroOn, int fps) : gyroOn(gyroOn), fps(fps) {
    const double l = lean / 57.3, r = roll / 57.3;
    g[0] = cos(l) * sin(r); g[1] = cos(l) * cos(r); g[2] = sin(l);
    for (float &o : off) o = rf(-8, 8);
    for (float &o : accOff) o = rf(-0.04f, 0.04f);
    flick.reset();
    calm = true; run(1.2); calm = false;   // put down first, so that the gyroscope finds its zero
    felt.clear();
  }
  void sample() {   // 125 times a second. Chip axes: +X up, +Y right, +Z away from the viewer, as toPanel() and turningOnPanel() undo it
    const double dt = 0.008;
    for (int k = 0; k < 4; k++) {   // dg/dt = g x w
      const double q = dt / 4, x = g[0] + (g[1] * w[2] - g[2] * w[1]) * q, y = g[1] + (g[2] * w[0] - g[0] * w[2]) * q, z = g[2] + (g[0] * w[1] - g[1] * w[0]) * q, n = sqrt(x * x + y * y + z * z);
      g[0] = x / n; g[1] = y / n; g[2] = z / n;
    }
    // the reading is the push minus gravity. Panel: gx = -ay, gy = ax, into = -az of the chip
    const float fx = g[0] - a[0], fy = g[1] - a[1], fz = g[2] - a[2];
    float acc[3] = { fy, -fx, -fz };
    // turningOnPanel(rx, ry, rz) gives x = ry, y = -rx, z = rz
    float rate[3] = { -w[1], w[0], w[2] };
    for (int i = 0; i < 3; i++) {
      rate[i] = rate[i] * 57.29578f + off[i] + rf(-0.4f, 0.4f);
      rate[i] = rate[i] > 1024 ? 1024 : rate[i] < -1024 ? -1024 : rate[i];
      acc[i] += accOff[i] + rf(-0.008f, 0.008f);
    }
    if (gyroOn) gyro.feed(rate, acc, now, first);
    for (int i = 0; i < 3; i++) smooth[i] = first ? acc[i] : smooth[i] + (acc[i] - smooth[i]) * 0.4f;
    down.feed(rate, smooth, gyro, 0.008f, first);
    first = false; now += 8;
  }
  Params params() const {   // as mode_tilt_2048()
    Params p;
    p.reach = reach;
    float sx, sy;
    tiltmotion::toPanel(down.x, down.y, 0, false, p.gx, p.gy);
    p.gz = tiltmotion::intoPanel(down.z, false);
    tiltmotion::toPanel(smooth[0], smooth[1], 0, false, sx, sy);
    p.pushX = p.gx - sx; p.pushY = p.gy - sy;
    p.feels = gyro.ready();
    const tiltmotion::Turning r = tiltmotion::turningOnPanel(gyro.x, gyro.y, gyro.z, 0, false);
    p.turnX = r.x; p.turnY = r.y; p.turnZ = r.z;
    return p;
  }
  std::function<void(const Params &, float)> frame = [this](const Params &p, float dt) { const int d = flick.feed(p, dt); if (d >= 0) felt.push_back(d); };
  void run(double seconds, std::function<void(double)> how = nullptr) {
    for (double s = 0; s < seconds; s += 0.008) {
      // the hand is never quite still
      for (int i = 0; i < 3; i++) { w[i] = calm ? 0 : 0.05f * sinf(now * 0.001f * (5 + i) + i * 2); a[i] = calm ? 0 : 0.01f * sinf(now * 0.001f * (7 + i) + i); }
      if (how) how(s / seconds);
      sample();
      t += 0.008;
      if (t >= nextFrame) { const float dt = 1.0f / fps; nextFrame += dt; frame(params(), dt); }
    }
  }
  // a movement of the hand is smooth: speed 30 s^2 (1-s)^2, with an angle (rad) about an axis and a way (m)
  void turn(float seconds, float x, float y, float z, float mx = 0, float my = 0) {
    run(seconds, [&](double s) {
      const float v = 30 * s * s * (1 - s) * (1 - s) / seconds, acc = 60 * s * (1 - s) * (1 - 2 * s) / (seconds * seconds) / 9.81f;
      w[0] += x * v; w[1] += y * v; w[2] += z * v; a[0] += mx * acc; a[1] += my * acc;
    });
  }
};

// Tips the panel towards a side, by an angle in degrees; the wrists lie behind the panel, so it also moves a little
static void tip(Hand &h, int d, float deg, float seconds, float cross = 0, bool wheel = false) {
  float x = deg * tiltgrid::DX[d] + cross * tiltgrid::DY[d], y = deg * tiltgrid::DY[d] + cross * tiltgrid::DX[d];
  x /= 57.3f; y /= 57.3f;
  const float arm = h.arm * rf(.8, 1.2);
  if (wheel) h.turn(seconds, y, 0, x, 0, y * arm); else h.turn(seconds, y, -x, 0, x * arm, y * arm);
}

static void expect(const char *what, float share, float most, int n, std::function<int(Hand &)> play, float leanLo, float leanHi, bool gyro, float reach = 0.175f) {
  int good = 0, more = 0, wrong = 0;
  for (int i = 0; i < n; i++) {
    Hand h(rf(leanLo, leanHi), rf(-15, 15), gyro, 12 + rand() % 50 + 10);
    h.reach = reach;
    const int d = play(h);
    h.run(0.4);
    if (d < 0) { more += h.felt.size(); continue; }
    if (h.felt.size() && h.felt[0] == d) good++;
    else if (h.felt.size()) wrong++;
    if (h.felt.size() > 1) more++;
  }
  printf("  %-52s %5.1f %% felt, %4.1f %% wrong side, %4.1f %% too many\n", what, 100.0 * good / n, 100.0 * wrong / n, 100.0 * more / n);
  if (share > 0) CHECK(good >= share * n, "%s: only %d of %d", what, good, n);
  CHECK(more + wrong <= most * n, "%s: %d too many, %d wrong of %d", what, more, wrong, n);
}

static void hands() {
  for (int gyro = 1; gyro >= 0; gyro--) {
    printf("%s\n", gyro ? "with the gyroscope" : "accelerometer only");
    const float ok = gyro ? 0.97f : 0.5f, slip = gyro ? 0.04f : 0.4f;   // the second is only for the time until the gyroscope knows its zero
    const int n = 600;
    for (int up = 0; up < 3; up++) {
      const float lo = up == 0 ? 75 : up == 1 ? 30 : 0, hi = up == 0 ? 90 : up == 1 ? 60 : 12;
      printf(" held %s\n", up == 0 ? "flat" : up == 1 ? "leaning" : "upright");
      expect("tipped 15-35 deg and back at once", ok, slip, n, [](Hand &h) { const int d = rand() % 4; const float a = rf(15, 35); tip(h, d, a, rf(.12, .25), rf(-5, 5)); tip(h, d, -a * rf(.8, 1.15), rf(.12, .3), rf(-5, 5)); return d; }, lo, hi, gyro);
      expect("tipped, held 0.2-2 s, back", ok, slip, n, [](Hand &h) { const int d = rand() % 4; const float a = rf(15, 35); tip(h, d, a, rf(.12, .25), rf(-5, 5)); h.run(rf(.2, 2)); tip(h, d, -a * rf(.8, 1.1), rf(.15, .5), rf(-5, 5)); return d; }, lo, hi, gyro);
      expect("tipped slowly by 40 deg and back", 0, slip, n, [](Hand &h) { const int d = rand() % 4; tip(h, d, 40, rf(2.2, 4)); h.run(.5); tip(h, d, -40, rf(2.2, 4)); return -1; }, lo, hi, gyro);
      expect("tipped a little, 6 deg", 0, slip, n, [](Hand &h) { const int d = rand() % 4; tip(h, d, 6, rf(.12, .3)); tip(h, d, -6, rf(.12, .3)); return -1; }, lo, hi, gyro);
      expect("held for 5 s", 0, 0.0f, 200, [](Hand &h) { h.run(5); return -1; }, lo, hi, gyro);
      if (gyro) expect("shoved 10-18 cm to a side and stopped", 0.93f, 0.05f, n, [](Hand &h) { const int d = rand() % 4; const float m = rf(.10, .18); h.turn(rf(.2, .35), rf(-.05, .05), rf(-.05, .05), rf(-.05, .05), m * tiltgrid::DX[d], m * tiltgrid::DY[d]); h.run(.5); return d; }, lo, hi, gyro);
      if (gyro) expect("shoved and brought back at once", 0.93f, 0.08f, n, [](Hand &h) { const int d = rand() % 4; const float m = rf(.10, .16), t = rf(.2, .3); h.turn(t, 0, 0, 0, m * tiltgrid::DX[d], m * tiltgrid::DY[d]); h.turn(t * rf(1, 1.5), 0, 0, 0, -m * tiltgrid::DX[d], -m * tiltgrid::DY[d]); return d; }, lo, hi, gyro);
      expect("knock on the panel, up to 2.8 g", 0, slip, n, [](Hand &h) { const float x = rf(-2, 2), y = rf(-2, 2); h.run(.024, [&](double) { h.a[0] += x; h.a[1] += y; }); h.run(.08, [&](double) { h.a[0] -= .3f * x; h.a[1] -= .3f * y; }); return -1; }, lo, hi, gyro);
    }
    printf(" upright, turned like a steering wheel; flat, turned like a plate\n");
    expect("wheel, 15-35 deg and back", ok, slip, n, [](Hand &h) { const int d = rand() % 2 * 2; const float a = rf(15, 35); tip(h, d, a, rf(.12, .25), 0, true); tip(h, d, -a, rf(.12, .3), 0, true); return d; }, 0, 25, gyro);
    expect("plate, 60 deg", 0, slip, n, [](Hand &h) { h.turn(rf(.2, .5), 0, 0, rf(-1, 1)); return -1; }, 83, 90, gyro);
  }

  // whole games: a list of moves, quick or thoughtful, with the hand coming back in between or going straight to the other side
  int moves = 0, hit = 0, more = 0;
  for (int game = 0; game < 60; game++) {
    Hand h(rf(0, 90), rf(-10, 10), true, 43);
    for (int i = 0; i < 40; i++) {
      const int d = rand() % 4; const float a = rf(14, 32), s = rf(.12, .22);
      h.felt.clear();
      tip(h, d, a, s, rf(-4, 4));
      if (rand() % 3 == 0) h.run(rf(0, .8));
      tip(h, d, -a, rf(.12, .5), 0);
      h.run(rand() % 2 ? rf(0, .15) : rf(.2, 2));
      moves++;
      if (h.felt.size() && h.felt[0] == d) hit++;
      if (h.felt.size() > 1 || (h.felt.size() && h.felt[0] != d)) more++;
    }
  }
  printf("60 games of 40 moves: %.1f %% felt, %.1f %% wrong or too many\n", 100.0 * hit / moves, 100.0 * more / moves);
  CHECK(hit > 0.97 * moves && more < 0.03 * moves, "games");

  // from one side straight to the other: both count
  int both = 0;
  for (int i = 0; i < 400; i++) {
    Hand h(rf(0, 90), 0, true, 43);
    const int d = rand() % 4;
    tip(h, d, 22, .18); tip(h, d, -46, .28); tip(h, d, 24, .3); h.run(.3);
    both += h.felt.size() == 2 && h.felt[0] == d && h.felt[1] == (d ^ 2);
  }
  printf("right and straight on to the left: %.1f %%\n", both / 4.0);
  CHECK(both > 380, "only %d of 400 double movements", both);

  // the slider
  for (float reach : { 0.0875f, 0.35f }) {
    Hand h(80, 0, true, 43); h.reach = reach;
    tip(h, 0, 14, .2); h.run(.2);
    CHECK((h.felt.size() == 1) == (reach < 0.1f), "sensitivity %.2f: %d", reach, int(h.felt.size()));
  }
}

// The directions as the usermod gets them for a segment that is flipped or transposed: the same movement seen in the picture
static void flips() {
  for (int f = 0; f < 8; f++) for (int d = 0; d < 4; d++) {
    Hand h(rf(20, 80), rf(-20, 20), true, 43);
    std::vector<int> felt; Flick flick; flick.reset();
    h.frame = [&](const Params &q, float dt) {
      Params p = q;
      tiltmotion::Turning t; t.x = q.turnX; t.y = q.turnY; t.z = q.turnZ;
      if (f & 1) { std::swap(p.gx, p.gy); std::swap(p.pushX, p.pushY); t.transpose(); }
      if (f & 2) { p.gx = -p.gx; p.pushX = -p.pushX; t.flipX(); }
      if (f & 4) { p.gy = -p.gy; p.pushY = -p.pushY; t.flipY(); }
      p.turnX = t.x; p.turnY = t.y; p.turnZ = t.z;
      const int m = flick.feed(p, dt); if (m >= 0) felt.push_back(m);
    };
    tip(h, d, 25, .2); h.run(.3);
    int x = tiltgrid::DX[d], y = tiltgrid::DY[d];
    if (f & 1) std::swap(x, y);
    if (f & 2) x = -x;
    if (f & 4) y = -y;
    CHECK(felt.size() == 1 && tiltgrid::DX[felt[0]] == x && tiltgrid::DY[felt[0]] == y, "flip %d, %s: %s", f, NAME[d], felt.empty() ? "nothing" : NAME[felt[0]]);
  }
}

// ---- the rules ----

static void rules() {
  // a second, plain version of the rules, by turning the board
  auto simple = [](std::vector<int> b, int d, unsigned &gain) {
    auto rot = [](const std::vector<int> &b) { std::vector<int> o(16); for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) o[x * 4 + 3 - y] = b[y * 4 + x]; return o; };   // clockwise
    const int turns = (2 - d + 4) % 4;   // until that side is on the left
    for (int i = 0; i < turns; i++) b = rot(b);
    for (int y = 0; y < 4; y++) {
      std::vector<int> v, o;
      for (int x = 0; x < 4; x++) if (b[y * 4 + x]) v.push_back(b[y * 4 + x]);
      for (size_t i = 0; i < v.size(); i++) if (i + 1 < v.size() && v[i] == v[i + 1] && v[i] < HIGHEST) { o.push_back(v[i] + 1); gain += 1u << (v[i] + 1); i++; } else o.push_back(v[i]);
      o.resize(4);
      for (int x = 0; x < 4; x++) b[y * 4 + x] = o[x];
    }
    for (int i = turns; i % 4; i++) b = rot(b);
    return b;
  };
  for (int i = 0; i < 200000; i++) {
    uint8_t in[16], out[16], to[16]; std::vector<int> v(16);
    const int kinds = 1 + rand() % 5, base = rand() % 12, empty = rand() % 5;
    for (int c = 0; c < 16; c++) v[c] = in[c] = rand() % 5 < empty ? 0 : 1 + base + rand() % kinds;
    bool any = false;
    for (int d = 0; d < 4; d++) {
      uint16_t merged; uint32_t gain; unsigned want = 0;
      const bool moved = Tiles::slide(in, d, out, to, merged, gain);
      const std::vector<int> w = simple(v, d, want);
      bool same = true, changed = false; int count[16] = {};
      for (int c = 0; c < 16; c++) { same &= w[c] == out[c]; changed |= out[c] != in[c]; if (in[c]) count[to[c]]++; }
      for (int c = 0; c < 16; c++) {
        CHECK(count[c] == (out[c] ? merged >> c & 1 ? 2 : 1 : 0), "tiles that arrive");
        if (in[c]) CHECK(out[to[c]] == in[c] + (merged >> to[c] & 1), "value on arrival");
      }
      CHECK(same && want == gain && moved == changed, "%s: wrong board", NAME[d]);
      any |= moved;
    }
    CHECK(any != Tiles::stuck(in) || !*std::max_element(in, in + 16), "stuck");
  }
}

// ---- whole games in Demo, and the picture ----

static Colors colors() { Colors c; for (int i = 0; i <= HIGHEST; i++) c.tile[i] = Tiles::defaultColor(i); return c; }
static std::vector<uint32_t> picture(Game &g) {
  static const Colors c = colors();
  std::vector<uint32_t> o; g.t.prepare();
  for (int y = 0; y < g.h; y++) for (int x = 0; x < g.w; x++) o.push_back(g.t.pixel(x, y, c));
  return o;
}

static void demo() {
  int best[18] = {}, games = 0;
  double slowest = 0;
  for (int k = 0; k < 30; k++) {
    Game g(64, 64); Params p; g.t.autopilot(p);
    uint32_t last = 0;
    for (long i = 0; i < 2000000 && !g.t.hd->falls; i++) {
      p.dt = 0.05f;
      const auto t0 = std::chrono::steady_clock::now();
      g.step(p);
      slowest = std::max(slowest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
      CHECK(g.t.hd->score >= last, "points lost"); last = g.t.hd->score;
      if (i % 97 == 0) picture(g);
    }
    CHECK(g.t.hd->falls == 1 && Tiles::stuck(g.t.hd->cell) && g.t.hd->phase == OVER, "the game does not end");
    CHECK(g.t.hd->solved == 0, "Demo made a record");
    best[g.t.largest()]++; games++;
    for (int i = 0; i < 200; i++) { p.dt = 0.05f; g.step(p); }
    CHECK(g.t.hd->phase != OVER, "Demo does not go on");
  }
  printf("Demo, %d games, largest tile:", games);
  for (int i = 0; i < 18; i++) if (best[i]) printf(" %d x %d", 1 << i, best[i]);
  printf("\nslowest step %.3f ms on this PC\n", slowest);
}

// The game in the hand, from the movement to the board
static void play() {
  Game g(64, 64);
  Hand h(80, 0, true, 43);
  h.frame = [&](const Params &q, float dt) { Params p = q; p.dt = dt; g.step(p); };
  uint32_t quiet = g.t.hd->score; int before = 0, moves = 0;
  for (uint8_t c : g.t.hd->cell) before += c > 0;
  CHECK(before == 2, "%d tiles at the start", before);
  const std::vector<uint8_t> start(g.t.hd->cell, g.t.hd->cell + 16);
  h.run(5);
  CHECK(start == std::vector<uint8_t>(g.t.hd->cell, g.t.hd->cell + 16) && g.t.hd->score == quiet, "it plays although nobody moves it");
  while (g.t.hd->phase != OVER && moves < 5000) { const int d = rand() % 4; tip(h, d, 22, .16); tip(h, d, -22, .2); h.run(.1); moves++; }
  CHECK(g.t.hd->phase == OVER, "no end after %d moves", moves);
  const uint32_t score = g.t.hd->score;
  CHECK(score > 0 && g.t.hd->solved == score && g.t.hd->record, "record %u of %u", unsigned(g.t.hd->solved), unsigned(score));
  h.run(2); CHECK(g.t.hd->phase == OVER, "the points were gone too soon");
  picture(g);
  tip(h, 0, 22, .16); h.run(.1);
  CHECK(g.t.hd->phase != OVER && g.t.hd->score == 0 && g.t.hd->solved == score, "no new game after a movement");
  g.t.again(0); CHECK(g.t.hd->solved == score, "New game lost the record");
  // it plays by itself for a while: that game does not count
  Params p; p.demo = true; p.dt = 0.05f;
  for (int i = 0; i < 3000; i++) g.step(p);
  CHECK(g.t.hd->solved == score, "Demo changed the record");
  p.demo = false; p.gz = 1; g.step(p);
  CHECK(g.t.hd->score == 0, "a player goes on with the game of Demo");

  // a movement to a side where nothing can go: felt, but no new tile
  Game b(64, 64); memset(b.t.hd->cell, 0, 16); b.t.hd->cell[3] = 1; b.t.hd->cell[7] = 2;
  Hand k(80, 0, true, 43); bool bumped = false;
  k.frame = [&](const Params &q, float dt) { Params r = q; r.dt = dt; b.step(r); bumped |= b.t.hd->phase == BUMP; };
  tip(k, 0, 22, .16); k.run(.4);
  int n = 0; for (uint8_t c : b.t.hd->cell) n += c > 0;
  CHECK(n == 2 && bumped, "a move that moves nothing: %d tiles", n);
}

static float apart(uint32_t a, uint32_t b) { float s = 0; for (int k = 0; k < 24; k += 8) { const float d = powf((a >> k & 255) / 255.f, 1 / 1.6f) - powf((b >> k & 255) / 255.f, 1 / 1.6f); s += d * d; } return sqrtf(s); }

static void drawing() {
  // every tile is where it belongs, 14 x 14 at 64 x 64, two dark pixels between tiles
  Game g(64, 64);
  for (int c = 0; c < 16; c++) g.t.hd->cell[c] = c + 1;
  const std::vector<uint32_t> o = picture(g);
  for (int c = 0; c < 16; c++) {
    int lit = 0;
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) lit += o[(c / 4 * 16 + y) * 64 + c % 4 * 16 + x] != 0;
    CHECK(lit == 14 * 14 - 4, "tile %d has %d pixels", c, lit);   // the corners are cut off
    const uint32_t body = o[(c / 4 * 16 + 3) * 64 + c % 4 * 16 + 8], rim = o[(c / 4 * 16 + 1) * 64 + c % 4 * 16 + 8], core = o[(c / 4 * 16 + 8) * 64 + c % 4 * 16 + 8];
    if (c + 1 != GOAL) CHECK(body == Tiles::defaultColor(c + 1) && (core == 0xFFFFFF) == (c + 1 > 8), "tile %d: %06x, core %06x", c, unsigned(body), unsigned(core));
    CHECK(rim != body && rim != 0, "tile %d has no rim", c);
  }
  float least = 9; int la = 0, lb = 0;
  for (int a = 0; a <= 8; a++) for (int b = 0; b < a; b++) { const float d = apart(Tiles::defaultColor(a), Tiles::defaultColor(b)); if (d < least) { least = d; la = a; lb = b; } }
  printf("closest colours: %d and %d, %.2f apart\n", 1 << lb, 1 << la, least);
  CHECK(least > 0.3f, "colours too much alike");

  // sizes, also not square, and every phase
  for (auto s : { std::pair<int, int>{8, 8}, {8, 64}, {9, 13}, {16, 16}, {32, 16}, {64, 32}, {32, 64}, {64, 64}, {96, 48}, {128, 64}, {128, 128}, {255, 255} }) {
    Game d(s.first, s.second); Params p; p.demo = true;
    const int size = std::min(s.first, s.second) / 4 * 4, x0 = (s.first - size) / 2, y0 = (s.second - size) / 2;
    const int pitch = size / 4, gap = pitch < 5 ? 0 : std::max(1, (pitch + 8) / 16), side = pitch - 2 * gap, one = side * side - (side < 6 ? 0 : 4);   // the first two tiles can become one
    int seen = 0;
    for (int i = 0; i < 1500; i++) {
      p.dt = 0.03f; d.step(p);
      if (i == 700) { for (int c = 0; c < 16; c++) d.t.hd->cell[c] = 1 + (c + c / 4) % 2; d.t.hd->cell[0] = d.t.hd->cell[1] = 10; }   // soon 2048
      if (i > 1000 && i % 50 == 0 && !d.t.hd->falls) { int v = 7; for (int c = 1; c < 14; c++) d.t.hd->cell[c] = v++ > 16 ? 3 + c - 11 : v - 1; d.t.hd->cell[0] = 6; d.t.hd->cell[15] = d.t.hd->cell[14] = 5; }   // over when the two 5 meet
      seen |= 1 << d.t.hd->phase;
      if (i % 5 == 0 || d.t.hd->phase != PLAY) {
        const std::vector<uint32_t> o = picture(d);
        int lit = 0; for (uint32_t q : o) lit += q != 0;
        CHECK(lit >= one || d.t.hd->phase == OVER, "%d x %d: dark, %d", s.first, s.second, lit);
        if (d.t.hd->phase == PLAY && d.t.hd->ringAge >= RING_TIME) for (int y = 0; y < s.second; y++) for (int x = 0; x < s.first; x++)
          if (x < x0 || y < y0 || x >= x0 + size || y >= y0 + size) CHECK(!o[y * s.first + x], "%d x %d: drawn beside the board", s.first, s.second);
      }
    }
    CHECK(seen & 1 << SLIDE && seen & 1 << POP && seen & 1 << OVER && d.t.hd->falls, "%d x %d: phases %x", s.first, s.second, seen);
  }
  CHECK(!Tiles::stateSize(7, 64) && !Tiles::stateSize(0, 0) && !Tiles::stateSize(64, 1), "too small");
}

static void broken() {
  const float odd[] = { 0, 1, -1, 1e30f, -1e30f, 0.0f / 0.0f, 1.0f / 0.0f, 40, -40, 1e-30f };
  for (int k = 0; k < 40; k++) {
    Game g(64, 32);
    for (int i = 0; i < 4000; i++) {
      Params p; float *const all[] = { &p.dt, &p.speed, &p.gx, &p.gy, &p.gz, &p.turnX, &p.turnY, &p.turnZ, &p.pushX, &p.pushY, &p.reach };
      p.dt = 0.02f; p.gz = 1;
      for (float *v : all) if (rand() % 3 == 0) *v = odd[rand() % 10];
      p.feels = rand() & 1; p.demo = rand() % 50 == 0;
      if (rand() % 500 == 0) g.t.again(0);
      g.step(p);
      const Flick &f = g.t.hd->flick;
      CHECK(std::isfinite(f.leanX + f.leanY + f.wayX + f.wayY + f.velX + f.velY + f.rateX + f.rateY) && g.t.hd->phase <= OVER, "broken input stays");
      for (uint8_t c : g.t.hd->cell) CHECK(c <= HIGHEST, "tile %d", c);
      if (i % 50 == 0) picture(g);
    }
    // and it can still be played afterwards
    Params p; p.dt = 0.02f; p.gz = 1; p.feels = true;
    for (int i = 0; i < 1500; i++) g.step(p);
    const Flick &f = g.t.hd->flick;
    CHECK(fabsf(f.leanX) + fabsf(f.leanY) < 0.1f && !f.moving, "does not calm down: %.2f %.2f", f.leanX, f.leanY);
  }
}

int main(int argc, char **argv) {
  srand(argc > 1 ? atoi(argv[1]) : 1);
  rules(); flips(); hands(); play(); demo(); drawing(); broken();
  printf(bad ? "%d BAD\n" : "all good\n", bad);
  return bad != 0;
}
