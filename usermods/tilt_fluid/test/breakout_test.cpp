// Checks of Tilt Breakout: the paddle through a model of the panel in the hand and its sensor, with and without the
// gyroscope, the ball and the wall, whole games by a simulated player and in Demo, sizes, broken input. Argument = seed.
#include "../motion_core.h"
#include "../breakout_core.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
using namespace tiltbreakout;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { if (++bad < 40) { printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }

struct Game {
  uint32_t *mem; Breakout t; int w, h, rows;   // exactly as large as asked for, so that ASan sees every byte too far
  Game(int w, int h, int rows = 6) : mem((uint32_t *)calloc(1, Breakout::stateSize(w, h))), w(w), h(h), rows(rows) { attach(); }
  ~Game() { free(mem); }
  Game(const Game &) = delete;
  bool attach() { return t.attach((uint8_t *)mem, w, h, rows, 0, rand()); }
  void step(const Params &p) { t = Breakout(); attach(); t.step(p); }
};

static Colors colors(bool arcade, int rows) { Colors c; for (int i = 0; i < MAX_ROWS; i++) c.row[i] = Breakout::defaultColor(i, rows, arcade); c.paddle = 0xD0E0FF; c.ball = 0xFFFFFF; return c; }
static std::vector<uint32_t> picture(Game &g) {
  const Colors c = colors(g.t.hd->arcade, g.t.rowsOfBricks());
  std::vector<uint32_t> o;
  uint32_t *row = (uint32_t *)malloc(g.w * 4);
  for (int y = 0; y < g.h; y++) { g.t.line(y, row, c); o.insert(o.end(), row, row + g.w); }
  free(row);
  return o;
}

// ---- the panel in the hand, as in tiles_test.cpp ----

struct Hand {
  double g[3]; float smooth[3] = {}, off[3], accOff[3], w[3] = {}, a[3] = {}; uint32_t now = 1000; bool first = true, gyroOn, calm = false;
  double t = 0, nextFrame = 0;
  tiltmotion::Gyro gyro; tiltmotion::Down down;
  std::function<void(const Params &, float)> frame;
  Hand(float lean, bool gyroOn) : gyroOn(gyroOn) {   // lean: 0 stands upright, 90 lies flat
    const double l = lean / 57.3;
    g[0] = 0; g[1] = cos(l); g[2] = sin(l);
    for (float &o : off) o = rf(-8, 8);
    for (float &o : accOff) o = rf(-0.02f, 0.02f);
    calm = true; run(1.2); calm = false;
  }
  void sample() {
    const double dt = 0.008;
    for (int k = 0; k < 4; k++) {
      const double q = dt / 4, x = g[0] + (g[1] * w[2] - g[2] * w[1]) * q, y = g[1] + (g[2] * w[0] - g[0] * w[2]) * q, z = g[2] + (g[0] * w[1] - g[1] * w[0]) * q, n = sqrt(x * x + y * y + z * z);
      g[0] = x / n; g[1] = y / n; g[2] = z / n;
    }
    const float fx = g[0] - a[0], fy = g[1] - a[1], fz = g[2] - a[2];
    float acc[3] = { fy, -fx, -fz }, rate[3] = { -w[1], w[0], w[2] };
    for (int i = 0; i < 3; i++) { rate[i] = rate[i] * 57.29578f + off[i] + rf(-0.4f, 0.4f); acc[i] += accOff[i] + rf(-0.008f, 0.008f); }
    if (gyroOn) gyro.feed(rate, acc, now, first);
    for (int i = 0; i < 3; i++) smooth[i] = first ? acc[i] : smooth[i] + (acc[i] - smooth[i]) * 0.4f;
    down.feed(rate, smooth, gyro, 0.008f, first);
    first = false; now += 8;
  }
  Params params() const {   // as mode_tilt_breakout()
    Params p;
    tiltmotion::toPanel(down.x, down.y, 0, false, p.gx, p.gy);
    p.gz = tiltmotion::intoPanel(down.z, false);
    p.feels = gyro.ready();
    const tiltmotion::Turning r = tiltmotion::turningOnPanel(gyro.x, gyro.y, gyro.z, 0, false);
    p.turnX = r.x; p.turnY = r.y; p.turnZ = r.z;
    return p;
  }
  void run(double seconds, std::function<void(double)> how = nullptr) {
    for (double s = 0; s < seconds; s += 0.008) {
      for (int i = 0; i < 3; i++) { w[i] = calm ? 0 : 0.03f * sinf(now * 0.001f * (5 + i) + i * 2); a[i] = calm ? 0 : 0.01f * sinf(now * 0.001f * (7 + i) + i); }
      if (how) how(s / seconds);
      sample();
      t += 0.008;
      if (t >= nextFrame) { nextFrame += 1 / 43.; if (frame) { Params p = params(); p.dt = 1 / 43.f; frame(p, p.dt); } }
    }
  }
  void turn(float seconds, float x, float y, float z) {
    run(seconds, [&](double s) { const float v = 30 * s * s * (1 - s) * (1 - s) / seconds; w[0] += x * v; w[1] += y * v; w[2] += z * v; });
  }
};

// Tilt to one side and the paddle goes there, stays there and comes back, however the panel is held
static void hand() {
  for (bool gyro : { true, false }) for (float lean : { 0.f, 30.f, 60.f, 85.f, 90.f }) for (int way = 0; way < 2; way++) {
    if (way == 0 && lean > 45) continue;             // like a steering wheel: upright
    if (way == 1 && lean < 45) continue;             // one side down: lying flat
    for (float side : { -1.f, 1.f }) {
      Game g(64, 64); Hand h(lean, gyro); float at = 0, low = 99, high = 0;
      h.frame = [&](const Params &p, float) { g.step(p); at = g.t.hd->at; low = std::min(low, at); high = std::max(high, at); };
      h.run(1.0);
      CHECK(fabsf(at - 32) < 6, "lean %.0f, gyro %d: at %.1f in the middle", lean, gyro, at);
      low = 99; high = 0; h.run(1.0);
      CHECK(high - low < 3.0f, "lean %.0f, gyro %d: trembles by %.2f", lean, gyro, high - low);
      const float a = side * 12 / 57.3f;
      if (way == 0) h.turn(.25, 0, 0, a / cosf(lean / 57.3f)); else h.turn(.25, 0, -a, 0);
      const float soon = at; h.run(.1);
      CHECK((at - 32) * side > 9, "lean %.0f, way %d, side %.0f, gyro %d: at %.1f", lean, way, side, gyro, at);
      if (gyro) CHECK(fabsf(soon - at) < 4, "late by %.1f", soon - at);
      const float there = at; h.run(.6); CHECK(fabsf(at - there) < 3, "does not stay: %.1f, %.1f", there, at);
      if (way == 0) h.turn(.25, 0, 0, 2 * side); else h.turn(.25, 0, -2 * side * .5f, 0);
      h.run(.2);
      CHECK(side > 0 ? at > 63.9f - g.t.hd->half : at < g.t.hd->half + .1f, "not at the edge: %.1f", at);
    }
  }
  // lying flat and turned like a plate: only with the gyroscope. It comes back from the edge at once
  for (float side : { -1.f, 1.f }) {
    Game g(64, 64); Hand h(90, true); float at = 0;
    h.frame = [&](const Params &p, float) { g.step(p); at = g.t.hd->at; };
    h.run(.6); h.turn(.3, 0, 0, side * 20 / 57.3f); h.run(.2);
    CHECK((at - 32) * side > 9 && (at - 32) * side < 20, "knob: %.1f", at);
    h.turn(.5, 0, 0, side * 2); h.run(.2);
    const float edge = at; h.turn(.3, 0, 0, -side * 20 / 57.3f); h.run(.1);
    CHECK((edge - at) * side > 9, "knob from the edge: %.1f to %.1f", edge, at);
  }
  // a shove to the side is no tilt
  float moved[2] = {};
  for (int gyro = 0; gyro < 2; gyro++) {
    Game g(64, 64); Hand h(20, gyro);
    h.frame = [&](const Params &p, float) { g.step(p); moved[gyro] = std::max(moved[gyro], fabsf(g.t.hd->at - 32)); };
    h.run(1); moved[gyro] = 0;
    h.run(.3, [&](double s) { h.a[0] += .4f * sinf(6.2832f * s); }); h.run(.3);
  }
  printf("a shove of 0.4 g moves the paddle by %.1f px, without the gyroscope by %.1f\n", moved[1], moved[0]);
  CHECK(moved[1] < 10 && moved[1] < .5f * moved[0], "shove");
}

// Nobody holds it: it plays by itself after a while, and the next movement starts a game
static void idle() {
  Game g(64, 64); Hand h(0, true); h.calm = true;
  auto quiet = [&](double s) { for (double t = 0; t < s; t += .4) { h.calm = true; h.run(.4); } };
  h.frame = [&](const Params &p, float) { g.step(p); };
  quiet(10); CHECK(!g.t.hd->self, "plays by itself too soon");
  quiet(10); CHECK(g.t.hd->self, "does not play by itself");
  quiet(60); CHECK(g.t.hd->self && g.t.hd->score > 0, "stops to play by itself");
  h.calm = false; h.turn(.3, 0, 0, .3f); h.run(.1);
  CHECK(!g.t.hd->self && g.t.hd->score == 0 && g.t.hd->phase == SERVE, "a movement starts no game");
}

static void sound(Game &g, const char *where) {
  const auto &hd = *g.t.hd;
  int left = 0;
  for (int i = 0; i < hd.nx * hd.ny; i++) left += hd.brick[i] != 0;
  CHECK(left == hd.left, "%s: %d bricks, counted as %d", where, left, hd.left);
  CHECK(hd.at >= hd.half - .01f && hd.at <= g.w - hd.half + .01f, "%s: paddle outside", where);
  if (hd.phase != PLAY) return;
  for (const Ball &b : hd.ball) if (b.on) {
    const float e = g.t.ballBody() * .99f;
    CHECK(b.x >= e && b.x <= g.w - e && b.y >= e && b.y <= g.h + 2 * g.t.ballRadius(), "%s: ball at %.1f %.1f", where, b.x, b.y);
    CHECK(fabsf(b.u * b.u + b.v * b.v - 1) < .01f && fabsf(b.v) > .49f, "%s: direction %.2f %.2f", where, b.u, b.v);
    for (int i = 0; i < 4; i++) CHECK(g.t.brickAt(b.x + (i & 1 ? e : -e), b.y + (i & 2 ? e : -e)) < 0, "%s: ball in a brick, %.1f %.1f", where, b.x, b.y);
  }
}

// Whole games in Demo: levels are won, balls are lost, the game ends and starts again, nothing gets stuck
static void demo() {
  double slowest = 0, sum = 0; long steps = 0;
  for (int arcade = 0; arcade < 2; arcade++) {
    int best = 0, games = 0; double points = 0; int gifts = 0;
    for (int k = 0; k < 12; k++) {
      Game g(64, 64, 3 + k % 7); Params p; g.t.autopilot(p); p.arcade = arcade;
      int level = 1; float since = 0, longest = 0;
      for (int i = 0; i < 43 * 900; i++) {
        p.dt = 1 / 43.f;
        const auto t0 = std::chrono::steady_clock::now();
        const unsigned before = g.t.hd->score, was = g.t.hd->falls;
        g.step(p);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); slowest = std::max(slowest, ms); sum += ms; steps++;
        if (g.t.hd->score != before) since = 0; else since += p.dt;
        longest = std::max(longest, since);
        for (const Drop &d : g.t.hd->drop) gifts += d.on;
        if (g.t.hd->falls != was) { games++; points += g.t.hd->score; }
        level = std::max<int>(level, g.t.hd->level);
        sound(g, "demo");
        if (i % 50 == 0) picture(g);
      }
      best = std::max(best, level);
      CHECK(longest < 60, "%.0f s without a brick", longest);
      CHECK(g.t.hd->solved == 0, "Demo made a record");
      CHECK(level > 1, "arcade %d, %d rows: no level won in 15 minutes", arcade, 3 + k % 7);
    }
    printf("Demo, %s: 12 x 15 min, %d games, %.0f points on average, best level %d\n", arcade ? "arcade" : "1976", games, games ? points / games : 0, best);
    CHECK(games > 3, "games do not end");
    CHECK(arcade ? gifts > 0 : gifts == 0, "capsules");
  }
  printf("a step takes %.4f ms, at most %.3f on this PC\n", sum / steps, slowest);
}

// A player with the panel in the hand: sees the ball late, moves with a limited speed and not exactly
static void player() {
  for (int skill = 0; skill < 3; skill++) {
    const float delay[] = { .35f, .25f, .18f }, error[] = { 8, 4, 2 };   // seconds, pixels
    double points = 0, time = 0; int level = 0; const int N = 10;
    for (int k = 0; k < N; k++) {
      Game g(64, 64); Hand h(rf(0, 40), true);
      std::vector<Ball> seen; float roll = 0, want = 0, slip = 0; bool down = false;
      h.frame = [&](const Params &p, float) {
        if (g.t.hd->phase == OVER) return;
        g.step(p); sound(g, "player");
        Ball low = {}; for (const Ball &b : g.t.hd->ball) if (b.on && (!low.on || b.y > low.y)) low = b;
        seen.push_back(low);
        const Ball b = seen[std::max(0, int(seen.size()) - 1 - int(delay[skill] * 43))];
        if (b.on) {
          if (b.v > 0 && !down) slip = error[skill] * (rf(-1, 1) + rf(-1, 1));
          down = b.v > 0;
          float x = b.x + (b.v > 0 ? b.u / b.v * (59 - b.y) : 0);
          if (x < 0) x = -x;
          if (x > 64) x = 128 - x;
          want = (x + slip - 32) / (32 - g.t.hd->half) * REACH_G;
        }
      };
      double t = 0;
      while (g.t.hd->phase != OVER && t < 600) {
        h.run(.048, [&](double) { const float v = std::max(-3.f, std::min(3.f, (want - roll) * 9)); h.w[2] += v; roll += v * .008f; });
        roll = asinf(std::max(-1., std::min(1., h.g[0] / sqrt(h.g[0] * h.g[0] + h.g[1] * h.g[1])))); t += .048;
      }
      points += g.t.hd->score; time += t; level = std::max<int>(level, g.t.hd->level);
      if (t < 600) CHECK(g.t.hd->solved == g.t.hd->score && (g.t.hd->record || !g.t.hd->score), "no record");
    }
    printf("player %d: %.0f points, %.0f s, best level %d\n", skill, points / N, time / N, level);
    if (skill == 2) CHECK(points / N > 100, "the game is too hard");
  }
}

static void rules() {
  // every pattern is the same on both sides and has enough bricks
  for (auto s : { std::pair<int, int>{16, 16}, {32, 32}, {64, 32}, {64, 64}, {128, 64}, {255, 255} }) for (int rows = 1; rows <= 9; rows++) {
    Game g(s.first, s.second, rows); Params p; p.dt = .02f; p.gy = 1;
    for (int level = 1; level <= 9; level++) {
      g.step(p);
      g.t.hd->level = level - 1; g.t.hd->phase = WON; g.t.hd->clock = 9; g.step(p);
      const auto &hd = *g.t.hd; int n = 0;
      for (int r = 0; r < hd.ny; r++) for (int k = 0; k < hd.nx; k++) { const bool a = hd.brick[r * hd.nx + k]; n += a; CHECK(a == (hd.brick[r * hd.nx + hd.nx - 1 - k] != 0), "level %d is not even", level); }
      CHECK(hd.level == level && n == hd.left && n >= 3, "%dx%d, level %d: %d bricks", s.first, s.second, level, n);
    }
  }
  // 1976: the wall has the points of that time and the paddle shrinks when the ball has touched the ceiling
  Game g(64, 64, 8); Params p; p.arcade = false; p.dt = .02f; p.gy = 1; g.step(p);
  g.t.hd->phase = PLAY; const float half = g.t.hd->half;
  g.t.hd->ball[0] = { 32, 3, .1f, -.995f, true };
  for (int i = 0; i < 40; i++) g.step(p);
  CHECK(g.t.hd->small && g.t.hd->half < .75f * half, "does not shrink");
  // all capsules
  for (int gift = 0; gift < GIFTS; gift++) {
    Game a(64, 64); Params q; q.dt = .02f; q.gy = 1; a.step(q);
    auto &hd = *a.t.hd; hd.phase = PLAY; hd.ball[0] = { 32, 40, .6f, .8f, true }; hd.pace = 1.4f;
    const float w = hd.half; hd.drop[0] = { hd.at, 56, uint8_t(gift), true };
    const int bricks = hd.left; int shots = 0, most = 0; float slow = 9;
    for (int i = 0; i < 45; i++) { a.step(q); int n = 0; for (const Ball &b : hd.ball) n += b.on; most = std::max(most, n); for (const Shot &s : hd.shot) shots += s.on; slow = std::min(slow, hd.pace); sound(a, "gift"); picture(a); }
    CHECK(hd.score >= 5, "capsule %d not caught", gift);
    const bool ok[] = { hd.half > 1.3f * w, slow < 1.1f, most == 3, shots > 0 && hd.left < bricks, hd.lives == 4 };
    CHECK(ok[gift], "capsule %d does nothing", gift);
  }
}

static void drawing() {
  for (auto s : { std::pair<int, int>{16, 16}, {17, 40}, {32, 16}, {32, 32}, {64, 32}, {32, 64}, {64, 64}, {96, 48}, {128, 32}, {128, 64}, {128, 128}, {255, 255}, {255, 16}, {16, 255} })
    for (int arcade = 0; arcade < 2; arcade++) {
      Game g(s.first, s.second, 3 + rand() % 7); Params p; p.demo = true; p.arcade = arcade;
      int seen = 0;
      for (int i = 0; i < 9000 || (seen != 31 && i < 90000); i++) {
        p.dt = .03f; g.step(p); sound(g, "size");
        if (i > 7000 && g.t.hd->phase == PLAY && seen & 1 << WON && !(seen & 1 << OVER)) g.t.hd->lives = 1;
        if (i > 7000 && g.t.hd->phase == PLAY && seen & 1 << WON && !(seen & 1 << OVER)) for (Ball &b : g.t.hd->ball) if (b.on) { b.y = g.h + 1.5f * g.t.ballRadius(); b.v = fabsf(b.v); }
        if (i > 3000 && g.t.hd->phase == PLAY && !(seen & 1 << WON)) for (int c = 0, n = g.t.hd->left; n > 1; c++) if (g.t.hd->brick[c]) { g.t.hd->brick[c] = 0; g.t.hd->left--; n--; }
        if (i > 3000 && i % 150 == 0 && g.t.hd->phase == PLAY && !(seen & 1 << WON))   // the last brick can be far away on a wide panel
          for (int c = 0; c < g.t.hd->nx * g.t.hd->ny; c++) if (g.t.hd->brick[c]) g.t.hd->ball[0] = { (c % g.t.hd->nx + .5f) * g.w / g.t.hd->nx, g.h * .75f, .1f, -.995f, true };
        seen |= 1 << g.t.hd->phase;
        if (i % 7 == 0) { const auto o = picture(g); int lit = 0; for (uint32_t q : o) lit += q != 0; CHECK(lit > 0 || g.t.hd->phase == MISS, "%dx%d: dark in phase %d", g.w, g.h, g.t.hd->phase); }
      }
      CHECK(seen == 31, "%dx%d: phases %x", g.w, g.h, seen);
    }
  CHECK(!Breakout::stateSize(15, 64) && !Breakout::stateSize(64, 1) && !Breakout::stateSize(0, 0) && !Breakout::stateSize(256, 64), "too small or too large");
  // black is black: most of the panel is off
  Game g(64, 64); Params p; p.dt = .02f; p.gy = 1; for (int i = 0; i < 90; i++) g.step(p);
  int off = 0; for (uint32_t q : picture(g)) off += q == 0;
  printf("%d %% of the pixels are off, state %d bytes\n", off * 100 / 4096, int(Breakout::stateSize(64, 64)));
  CHECK(off > 2400, "background");
}

static void broken() {
  const float odd[] = { 0, 1, -1, 1e30f, -1e30f, 0.0f / 0.0f, 1.0f / 0.0f, 40, -40, 1e-30f };
  for (int k = 0; k < 40; k++) {
    Game g(64, 32);
    for (int i = 0; i < 4000; i++) {
      Params p; float *const all[] = { &p.dt, &p.speed, &p.gx, &p.gy, &p.gz, &p.turnX, &p.turnY, &p.turnZ, &p.force, &p.width };
      p.dt = .02f; p.gz = 1;
      for (float *v : all) if (rand() % 3 == 0) *v = odd[rand() % 10];
      p.feels = rand() & 1; p.demo = rand() % 50 == 0; p.arcade = rand() % 500 != 0; p.lives = rand() % 100 ? 3 : rand();
      if (rand() % 500 == 0) g.t.again(0);
      if (rand() % 900 == 0) g.rows = rand() % 20 - 5;
      g.step(p);
      CHECK(std::isfinite(g.t.hd->at + g.t.hd->half + g.t.hd->knob + g.t.hd->pace) && g.t.hd->phase <= OVER, "broken input stays");
      sound(g, "broken");
      if (i % 50 == 0) picture(g);
    }
  }
}

int main(int argc, char **argv) {
  srand(argc > 1 ? atoi(argv[1]) : 1);
  rules(); hand(); idle(); demo(); player(); drawing(); broken();
  printf(bad ? "%d BAD\n" : "all good\n", bad);
  return bad != 0;
}
