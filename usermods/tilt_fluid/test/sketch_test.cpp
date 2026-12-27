// Checks of the drawing board: the ball follows the tilt and leaves a line without gaps, a shake wipes it and
// nothing else does, Demo draws and wipes by itself, and broken input does no harm.
// Argument 0-6 runs one part, none runs all.
#include "../sketch_core.h"
#include "../motion_core.h"
#include <functional>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltsketch;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static const float FPS = 1 / 43.0f;

struct Rig {
  int w, h, width; std::vector<uint32_t> state; Sketch s; Params p;   // nearly exact size, so that ASan sees overruns
  Rig(int w_, int h_, int width_ = 25) : w(w_), h(h_), width(width_), state((Sketch::stateSize(w_, h_) + 3) / 4, 0xA5A5A5A5) { p.speed = 1; }   // rubbish left by another effect
  bool attach(uint32_t seed = 5) { return s.attach((uint8_t *)state.data(), w, h, width, 0, seed); }
  void run(float secs, float gx, float gy, float jolt = 0, float dt = FPS) {
    p.gx = gx; p.gy = gy; p.jolt = jolt;
    for (float t = 0; t < secs - 1e-4f; t += dt) { CHECK(!attach(), "state lost"); p.dt = dt * p.speed; s.step(p); }
  }
  int covered(int least = 1) const { int n = 0; uint8_t c; for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) n += s.lineAt(x, y, c) >= least; return n; }
  // separate pieces of line, edges and corners count as joined
  int pieces() const {
    std::vector<char> seen(w * h); std::vector<int> todo; int found = 0; uint8_t c;
    for (int i = 0; i < w * h; i++) {
      if (seen[i] || s.lineAt(i % w, i / w, c) < 100) continue;
      found++; seen[i] = 1; todo.push_back(i);
      while (!todo.empty()) {
        const int x = todo.back() % w, y = todo.back() / w; todo.pop_back();
        for (int b = y - 1; b <= y + 1; b++) for (int a = x - 1; a <= x + 1; a++)
          if (a >= 0 && b >= 0 && a < w && b < h && !seen[b * w + a] && s.lineAt(a, b, c) >= 100) { seen[b * w + a] = 1; todo.push_back(b * w + a); }
      }
    }
    return found;
  }
  bool sane() const {
    const auto &d = *s.hd;
    return d.x >= 0 && d.x <= w && d.y >= 0 && d.y <= h && fabsf(d.u) < 1e5f && fabsf(d.v) < 1e5f && d.hue >= 0 && d.hue < 256 && d.phase <= WIPE && d.px >= 0 && d.px <= w && d.py >= 0 && d.py <= h;
  }
};

// every size, any input
static void anything() {
  static const int sizes[][2] = { {64,64}, {64,32}, {32,64}, {8,8}, {4,4}, {4,64}, {64,5}, {16,16}, {128,64}, {255,255}, {33,17} };
  for (auto &z : { std::pair<int,int>{3,64}, {64,3}, {1,1}, {0,0} }) CHECK(!Sketch::stateSize(z.first, z.second), "%dx%d is too small", z.first, z.second);
  for (auto &z : sizes) for (int width : { -5, 0, 15, 40, 85, 100000 }) {
    Rig r(z[0], z[1], width);
    CHECK(r.attach(), "not fresh");
    CHECK(r.covered() == 0, "a new board is not empty");
    for (int i = 0; i < 1500; i++) {
      r.attach();
      const bool wild = i < 900;
      auto odd = [&](float a, float b, int n) { return wild && i % n == 0 ? (i & 1 ? NAN : i & 2 ? INFINITY : -INFINITY) : rf(a, b); };
      r.p.dt = odd(-0.1f, 0.3f, 13); r.p.gx = odd(-2, 2, 7); r.p.gy = odd(-2, 2, 11); r.p.force = odd(-1, 4, 17);
      r.p.speed = odd(-0.1f, 2, 19); r.p.change = odd(-1, 5, 23); r.p.jolt = i % 50 < 9 ? odd(-1, 3, 3) : 0; r.p.demo = i / 200 % 2;
      r.p.feels = i / 130 % 2; r.p.turn = odd(-30, 30, 29); for (float &a : r.p.push) a = i % 40 < 20 ? odd(-3, 3, 31) : 0;
      if (i % 170 == 60) r.s.again(0);
      r.s.step(r.p);
      if (!r.sane()) { CHECK(false, "%dx%d width %d: insane at %d", z[0], z[1], width, i); break; }
      if (i % 50 == 0) { r.covered(); for (int y = -2; y < z[1] + 2; y++) r.s.ballAt(0, y, 1.0f); }
    }
  }
}

// rolls to the side that is down, reaches the edge, comes to rest, stays where it is lying flat, and draws no gaps
static void line() {
  for (auto &z : { std::pair<int,int>{64,64}, {64,32}, {32,64}, {16,16}, {8,8}, {128,64} }) for (int width : { 15, 25, 85 }) for (float force : { 0.15f, 1.0f, 2.0f }) for (float speed : { 0.2f, 1.0f, 2.0f }) {
    Rig r(z.first, z.second, width);
    r.attach(); r.p.force = force; r.p.speed = speed;
    r.run(20, 0.06f, -0.05f);   // as crooked as the sensor may be
    CHECK(r.covered() == 0, "lying flat it draws");
    static const float dir[4][2] = { {1,0}, {0,1}, {-1,0}, {0,-1} };
    for (auto &d : dir) {
      r.run(20 + 12 / speed / force, d[0], d[1]);
      const float a = d[0] ? (d[0] > 0 ? r.w - r.s.hd->x : r.s.hd->x) : (d[1] > 0 ? r.h - r.s.hd->y : r.s.hd->y);
      CHECK(fabsf(a - r.s.lineRadius()) < 0.01f, "%dx%d force %.2f speed %.1f: %.2f from the edge", r.w, r.h, force, speed, a);
      uint8_t c;
      const int ex = d[0] > 0 ? r.w - 1 : d[0] < 0 ? 0 : int(r.s.hd->x), ey = d[1] > 0 ? r.h - 1 : d[1] < 0 ? 0 : int(r.s.hd->y);
      CHECK(r.s.lineAt(ex, ey, c) > 100, "%dx%d width %d: the line does not reach the edge", r.w, r.h, width);
      const float x = r.s.hd->x, y = r.s.hd->y;
      r.run(2, d[0], d[1]);
      CHECK(x == r.s.hd->x && y == r.s.hd->y, "trembles at the edge");
    }
    r.s.again(0); r.run(1, 0, 0);
    CHECK(r.covered() == 0, "not wiped");
    float a = 0;
    for (int i = 0; i < 400; i++) { a += rf(-0.5f, 0.5f); const float g = rf(0, 1); r.run(FPS, g * cosf(a), g * sinf(a)); CHECK(r.pieces() <= 1, "%dx%d width %d force %.2f speed %.1f: the line is broken", r.w, r.h, width, force, speed); if (bad > 20) return; }
  }
  // how fast it is, for the feel; and the colour goes by the way, not by the time
  for (float g : { 0.12f, 0.2f, 0.35f, 0.7f, 1.0f }) {
    Rig r(64, 64); r.attach(); r.run(20, -g, 0); r.s.again(0); r.run(1, -g, 0);
    float t = 0; while (r.s.hd->x < 62 && t < 60) { r.run(FPS, g, 0); t += FPS; }
    printf("tilt %.2f g: across 64 pixels in %.2f s\n", g, t);
    CHECK(t < 10, "too slow");
  }
  Rig r(64, 64); r.attach(); r.p.change = 0; r.run(3, 1, 0); r.run(3, 0, 1); r.run(3, -1, 0);
  uint8_t c, first = uint8_t(r.s.hd->hue); int others = 0;
  for (int i = 0; i < 4096; i++) if (r.s.lineAt(i % 64, i / 64, c)) others += c != first;
  CHECK(!others, "Color change 0 gives more than one colour");
  r.s.again(0); r.run(1, 0, 0);
  CHECK(uint8_t(r.s.hd->hue) != first, "the next drawing has the same colour");
}

// the sensor as in tilt_fluid.cpp: 8 ms, smoothed (0.4), with the low pass of the chip (33 Hz) before it; a frame every 23 ms
struct Hand {
  float lx = 0, ly = 1, lz = 0, x = 0, y = 1, z = 0, next = 0, poll = 0; double t = 0;
  template<class F> void play(Rig &r, float secs, F acc, float frame = FPS) {
    for (double end = t + secs; t < end; t += 0.001) {
      float ax, ay, az; acc(float(t), ax, ay, az);
      const float k = 1 - expf(-0.001f * 6.2832f * 33);
      lx += (ax - lx) * k; ly += (ay - ly) * k; lz += (az - lz) * k;
      if ((poll += 0.001f) >= 0.008f) { poll = 0; x += (lx - x) * 0.4f; y += (ly - y) * 0.4f; z += (lz - z) * 0.4f; }
      if ((next -= 0.001f) <= 0) { next = frame; const float j = fabsf(sqrtf(x * x + y * y + z * z) - 1) - 0.45f; r.attach(); r.p.gx = x; r.p.gy = y; r.p.jolt = j > 0 ? j : 0; r.p.dt = frame * r.p.speed; r.s.step(r.p); }
    }
  }
};

// a shake wipes, whichever way the panel is held and shaken; a knock, turning it, lifting it and putting it down do not
static void shake() {
  static const float dir[][3] = { {1,0,0}, {0,1,0}, {0,0,1}, {0.7f,0.7f,0}, {0.6f,0,0.8f} };
  for (float speed : { 0.2f, 1.0f, 2.0f }) for (float frame : { 0.015f, FPS, 0.04f }) for (int flat = 0; flat < 2; flat++) for (auto &d : dir) for (float hz : { 2.0f, 2.5f, 3.0f, 4.0f, 5.0f, 6.0f }) for (float amp : { 1.8f, 2.5f, 3.5f }) {
    Rig r(64, 64); Hand hand; r.attach(); r.p.speed = speed;
    hand.play(r, 3, [&](float t, float &x, float &y, float &z) { x = 0.5f * sinf(t * 2); y = 0.5f * cosf(t * 2); z = 0.85f; }, frame);
    CHECK(r.s.hd->solved == 0 && r.covered() > 0, "wiped while drawing");
    const double t0 = hand.t; double done = -1;
    for (int i = 0; i < 60 && done < 0; i++) {
      hand.play(r, 0.025f, [&](float t, float &x, float &y, float &z) { const float a = amp * sinf(6.2832f * hz * (t - float(t0))); x = a * d[0]; y = a * d[1] + !flat; z = a * d[2] + flat; }, frame);
      if (r.s.hd->phase == WIPE) done = hand.t - t0;
    }
    CHECK(done > 0, "%s %.1f,%.1f,%.1f at %.1f Hz, %.1f g, %.0f fps: does not wipe", flat ? "flat" : "upright", d[0], d[1], d[2], hz, amp, 1 / frame);
    if (speed == 1.0f && frame == FPS && !flat && &d == dir && amp == 2.5f) printf("shaken at %.1f Hz: wiped after %.2f s\n", hz, done);
    hand.play(r, 1.0f, [&](float t, float &x, float &y, float &z) { const float a = amp * sinf(6.2832f * hz * (t - float(t0))); x = a * d[0]; y = a * d[1] + !flat; z = a * d[2] + flat; }, frame);
    hand.play(r, 0.15f, [&](float, float &x, float &y, float &z) { x = 0; y = !flat; z = flat; }, frame);
    CHECK(r.s.hd->solved == 1, "%u wipes for one shake", r.s.hd->solved);
    CHECK(r.covered() < 40, "scribbles while it is shaken: %d pixels", r.covered());
  }
  for (float speed : { 0.2f, 1.0f, 2.0f }) {
    struct { const char *what; int kind; } calm[] = { {"knock", 0}, {"put down", 1}, {"turned over fast", 2}, {"rocked fast", 3}, {"lifted fast", 4}, {"lowered fast", 5} };
    for (auto &c : calm) for (float hard : { 2.0f, 4.0f }) {
      Rig r(64, 64); Hand hand; r.attach(); r.p.speed = speed;
      hand.play(r, 2, [&](float, float &x, float &y, float &z) { x = 0.5f; y = 0.5f; z = 0.7f; });
      for (int again = 0; again < 5; again++) {
        const float s = hand.t;
        hand.play(r, 1.0f, [&](float t, float &x, float &y, float &z) {
          x = 0; y = 0; z = 1; const float k = t - s;
          if (c.kind == 0)      { if (k < 0.03f) z += hard; else if (k < 0.12f) z += hard * 0.4f * sinf((k - 0.03f) * 200) * expf(-(k - 0.03f) * 30); }
          else if (c.kind == 1) { if (k < 0.02f) z += hard; else if (k > 0.18f && k < 0.2f) z += hard; }   // one edge, then the other
          else if (c.kind == 2) { const float a = 3.14159f * (k < 0.35f ? k / 0.35f : 1); x = sinf(a); z = cosf(a); }
          else if (c.kind >= 4) { const float q = k / 0.55f; if (q < 1) z += (c.kind == 4 ? 1 : -1) * 0.5f / (0.55f * 0.55f * 9.81f) * (60 * q - 180 * q * q + 120 * q * q * q); }   // half a metre in 0.55 s
          else                  { const float a = 0.8f * sinf(k * 6.2832f * 2); x = sinf(a); z = cosf(a); }
        });
      }
      CHECK(r.s.hd->solved == 0 && r.s.hd->phase == DRAW, "%s wipes the board", c.what);
    }
  }
}

// draws figures one after another, each closed and in one piece, wipes them itself
static void demo() {
  for (auto &z : { std::pair<int,int>{64,64}, {64,32}, {32,64}, {16,16}, {8,8}, {4,4}, {128,64}, {255,255} }) for (float speed : { 0.2f, 1.0f, 2.0f }) {
    Rig r(z.first, z.second); r.attach(9); r.p.demo = true; r.p.speed = speed;
    unsigned was = 0; int most = 0; float t = 0, longest = 0;
    unsigned figures = 0;
    for (int i = 0; i < int(300 / speed / FPS) && r.s.hd->solved < 25; i++) {
      r.run(FPS, NAN, 0); t += FPS;
      figures |= 1u << r.s.hd->figure;
      if (r.s.hd->phase == DRAW && r.s.hd->angle > 0) { const int n = r.w > 100 && i % 40 ? 1 : r.pieces(); most = n > most ? n : most; }
      if (r.s.hd->solved != was) { was = r.s.hd->solved; longest = t > longest ? t : longest; t = 0; }
    }
    CHECK(was >= 7, "%dx%d speed %.1f: only %u figures", r.w, r.h, speed, was);
    CHECK(most <= 1, "%dx%d speed %.1f: %d pieces", r.w, r.h, speed, most);
    if (speed == 1.0f) printf("%dx%d: %u figures of %d kinds, the longest took %.0f s\n", r.w, r.h, was, __builtin_popcount(figures), longest);
  }
  // switched on in the middle of a drawing it wipes that first, switched off it leaves its own
  Rig r(64, 64); r.attach(); r.run(3, 1, 0.3f);
  CHECK(r.covered() > 0, "nothing drawn");
  r.p.demo = true; r.run(FPS, 0, 0); CHECK(r.s.hd->phase == WIPE, "Demo draws over the picture");
  r.run(6, 0, 0); const int n = r.covered(); CHECK(n > 0, "Demo draws nothing");
  r.p.demo = false; r.run(1, 0, 0); CHECK(r.covered() == n, "the drawing changed when Demo went off");
  r.run(2, 1, 0); CHECK(r.pieces() == 1, "a gap after Demo");
}

// the button, and that wiping takes its time whatever the speed
static void wipe() {
  for (float speed : { 0.2f, 1.0f, 2.0f }) {
    Rig r(64, 64); r.attach(); r.p.speed = speed;
    r.s.again(0); CHECK(r.s.hd->phase == DRAW, "wipes an empty board");
    r.run(6, 1, 0.5f); const int full = r.covered();
    r.s.again(0); float t = 0; int before = full;
    while (r.s.hd->phase == WIPE && t < 9) { r.run(FPS, 1, 0); t += FPS; const int now = r.covered(); CHECK(now <= before, "grows while it is wiped"); before = now; }
    CHECK(t > 0.6f && t < 0.8f, "wiping took %.2f s", t);
    CHECK(full > 0 && r.covered() < 8, "still %d of %d pixels", r.covered(), full);
    CHECK(r.s.hd->solved == 1, "not counted");
  }
}

// the ball stays behind when a flat panel is turned under it, and noise of the gyroscope draws nothing
static void turned() {
  for (auto &z : { std::pair<int,int>{64,64}, {64,32}, {128,64} }) for (float speed : { 0.2f, 1.0f, 2.0f }) for (float dt : { 0.015f, FPS, 0.04f }) {
    float swept[2];
    for (int way = 0; way < 2; way++) {
      Rig r(z.first, z.second); r.attach(); r.p.speed = speed; r.p.feels = true;
      const float start = r.h * 0.3f, mx = r.w * 0.5f, my = r.h * 0.5f;
      r.s.hd->x = r.s.hd->px = mx; r.s.hd->y = r.s.hd->py = my - start;
      // a quarter turn in 0.6 s, smooth start and stop
      float last = 0, sum = 0;
      for (float t = 0; t < 2.5f; t += dt) {
        const float k = t / 0.6f, w = k < 1 ? 1.5708f / 0.6f * (1 - cosf(6.2832f * k)) : 0;
        r.p.turn = way ? -w : w; r.run(dt, 0.05f, -0.05f, 0, dt);
        const float a = atan2f(r.s.hd->x - mx, my - r.s.hd->y);
        sum += remainderf(a - last, 6.2832f); last = a;
      }
      swept[way] = sum * 57.3f;
      const float d = hypotf(r.s.hd->x - mx, r.s.hd->y - my) / start;
      if (z.first == 64 && z.second == 64 && dt == FPS) printf("speed %.1f, turned by %s90 degrees: the ball goes %.0f degrees round, %.2f as far out\n", speed, way ? "-" : "+", swept[way], d);
      CHECK(r.pieces() == 1, "%dx%d: %d pieces", r.w, r.h, r.pieces());
      CHECK(d > 0.97f && d < 1.03f, "%dx%d speed %.1f: ends %.2f as far out", r.w, r.h, speed, d);
    }
    CHECK(swept[0] < -58 && swept[0] > -66 && fabsf(swept[0] + swept[1]) < 3, "%dx%d speed %.1f dt %.3f: %.0f and %.0f degrees", z.first, z.second, speed, dt, swept[0], swept[1]);
  }
  Rig r(64, 64); r.attach(); r.p.feels = true; r.s.hd->x = r.s.hd->px = 10;
  for (int i = 0; i < 43 * 120; i++) { r.p.turn = rf(-0.075f, 0.075f); for (float &a : r.p.push) a = rf(-0.05f, 0.05f); r.run(FPS, 0.06f, 0.05f); }
  CHECK(r.covered() == 0, "noise draws %d pixels", r.covered());
}

// The panel in the hands with both sensors, read and put together as Qmi8658 in tilt_fluid.cpp does it, by the shared code.
struct Hands {
  struct Move { float w[3], push[3]; };   // rad/s and g, chip axes
  float up[3], at[3], la[3], lr[3] = {}, s[3], was[3] = {}, poll = 0, next = 0; double t = 0;   // at: where the sensor is, m from the axis of the turning
  tiltmotion::Gyro gyro; tiltmotion::Down down; bool first = true;
  Hands(float ux, float uy, float uz, float ax = 0, float ay = 0) : up{ux,uy,uz}, at{ax,ay,0} { for (int i = 0; i < 3; i++) la[i] = s[i] = up[i]; }
  static void cross(const float *a, const float *b, float *c) { c[0] = a[1]*b[2]-a[2]*b[1]; c[1] = a[2]*b[0]-a[0]*b[2]; c[2] = a[0]*b[1]-a[1]*b[0]; }
  void play(Rig &r, float secs, const std::function<void(float, Move &)> &move, float frame = FPS) {
    const double begin = t;
    for (const double end = t + secs; t < end; t += 0.001) {
      Move m = {}; move(float(t - begin), m);
      float turn[3], al[3], b[3], c[3], d[3], acc[3], rate[3];
      cross(m.w, up, turn);
      float n = 0; for (int i = 0; i < 3; i++) { up[i] -= turn[i] * 0.001f; n += up[i] * up[i]; }
      for (int i = 0; i < 3; i++) { up[i] /= sqrtf(n); al[i] = t > begin ? (m.w[i] - was[i]) / 0.001f : 0; was[i] = m.w[i]; }
      cross(al, at, b); cross(m.w, at, c); cross(m.w, c, d);
      const float k = 1 - expf(-0.001f * 6.2832f * 30), off[3] = { 3.0f, -2.0f, 4.0f };
      for (int i = 0; i < 3; i++) {
        la[i] += (up[i] + m.push[i] + (b[i] + d[i]) / 9.81f - la[i]) * k; lr[i] += (m.w[i] * 57.29578f - lr[i]) * k;
        acc[i] = la[i] + rf(-0.004f, 0.004f); rate[i] = lr[i] + off[i] + rf(-0.15f, 0.15f);
      }
      if ((poll += 0.001f) >= 0.008f) {
        poll = 0;
        gyro.feed(rate, acc, uint32_t(t * 1000) + 1000, first);
        for (int i = 0; i < 3; i++) s[i] = first ? acc[i] : s[i] + (acc[i] - s[i]) * 0.4f;
        down.feed(rate, s, gyro, 0.008f, first); first = false;
      }
      if ((next -= 0.001f) <= 0) {
        next = frame; r.attach();
        tiltmotion::toPanel(down.x, down.y, 0, false, r.p.gx, r.p.gy);
        r.p.feels = down.ready(); r.p.push[0] = down.pushX; r.p.push[1] = down.pushY; r.p.push[2] = down.pushZ;
        r.p.turn = tiltmotion::turningOnPanel(gyro.x, gyro.y, gyro.z, 0, false).z;
        r.p.dt = frame * r.p.speed; r.s.step(r.p);
      }
    }
  }
};

// with the gyroscope also a gentle shake to any side wipes, and lifting, turning and steering do not
static void felt() {
  const auto rest = [](float, Hands::Move &) {};
  const auto draw = [](float t, Hands::Move &m) { m.w[0] = 0.5f * cosf(t * 3); m.w[1] = 0.5f * sinf(t * 3); };
  static const float dir[][3] = { {1,0,0}, {0,1,0}, {0,0,1}, {0.7f,0.7f,0}, {0.6f,0,0.8f} };
  int missed = 0, shakes = 0; float longest = 0;
  for (float frame : { FPS, 0.04f }) for (int flat = 0; flat < 2; flat++) for (int kind = 0; kind < 6; kind++) for (float hz : { 2.0f, 3.0f, 4.0f, 5.0f, 6.0f }) for (float amp : { 1.0f, 1.8f, 3.5f }) {
    Rig r(64, 64); r.attach();
    Hands h(flat ? 0 : 1, 0, flat ? -1 : 0, kind == 5 ? 0.35f : 0);
    h.play(r, 1.5f, rest, frame); CHECK(h.down.ready(), "the gyroscope did not find its zero");
    h.play(r, 3, draw, frame); CHECK(r.covered() > 0 && !r.s.hd->solved, "draws %d, wiped %u", r.covered(), r.s.hd->solved);
    const auto shaking = [&](float t, Hands::Move &m) {
      const float w = 6.2832f * hz;
      if (kind < 5) for (int i = 0; i < 3; i++) m.push[i] = amp * sinf(w * t) * dir[kind][i];
      else m.w[1] = amp * 9.81f / 0.35f / w * sinf(w * t);   // from the wrists: the panel swings on an arc
    };
    h.play(r, 2.0f, [&](float t, Hands::Move &m) { shaking(t, m); if (r.s.hd->phase == WIPE && !r.p.jolt) { r.p.jolt = t; } }, frame);
    shakes++;
    if (r.s.hd->solved != 1) { missed++; CHECK(false, "%s, kind %d, %.0f Hz, %.1f g: %u wipes", flat ? "flat" : "upright", kind, hz, amp, r.s.hd->solved); }
    longest = r.p.jolt > longest ? r.p.jolt : longest;
    h.play(r, 0.1f, rest, frame);
    CHECK(r.covered() < 60, "scribbles while it is shaken: %d pixels, kind %d %.0f Hz %.1f g", r.covered(), kind, hz, amp);
  }
  CHECK(longest < 1.1f, "a shake takes %.2f s to wipe", longest);
  printf("%d of %d shakes with the gyroscope wiped the board, after %.2f s at most\n", shakes - missed, shakes, longest);
  static const char *what[] = { "knock", "put down", "half turn", "steered fast", "lifted", "lowered", "turned like a plate", "carried while walking" };
  for (int flat = 0; flat < 2; flat++) for (int kind = 0; kind < 8; kind++) for (float hard : { 0.4f, 0.5f, 0.6f }) for (float off : { 0.0f, 0.05f, 0.16f }) {
    Rig r(64, 64); r.attach();
    Hands h(flat ? 0 : 1, 0, flat ? -1 : 0, off, off);
    h.play(r, 1.5f, rest); h.play(r, 2, draw);
    for (int again = 0; again < 4; again++) h.play(r, kind == 7 ? 4 : 1.2f, [&](float k, Hands::Move &m) {
      const float q = k / hard, lift = q < 1 ? 0.5f / (hard * hard * 9.81f) * (60 * q - 180 * q * q + 120 * q * q * q) : 0, turn = q < 1 ? (1 - cosf(6.2832f * q)) / hard : 0;
      float *up = &m.push[flat ? 2 : 0];
      if (kind == 0)      { if (k < 0.03f) *up = 4; else if (k < 0.12f) *up = 1.6f * sinf((k - 0.03f) * 200) * expf(-(k - 0.03f) * 30); }
      else if (kind == 1) { if (k < 0.02f || (k > 0.18f && k < 0.2f)) *up = 4; }
      else if (kind == 2) m.w[0] = 3.14159f * turn;
      else if (kind == 3) m.w[1] = 0.5f * 6.2832f / hard * 0.5f * cosf(6.2832f * k / hard * 0.5f);
      else if (kind == 4) *up = lift;
      else if (kind == 5) *up = -lift;
      else if (kind == 6) m.w[2] = 1.5708f * turn * (again & 1 ? 1 : -1);
      else                *up = 0.3f * sinf(k * 12);
    });
    CHECK(!r.s.hd->solved && r.s.hd->phase == DRAW, "%s (%s, %.1f s, sensor %.2f m off) wipes the board", what[kind], flat ? "flat" : "upright", hard, off);
    if (kind == 6 && flat && off == 0.0f && hard == 0.5f) CHECK(r.pieces() <= 1, "the line has gaps");
  }
}

int main(int c, char **a) {
  void (*parts[])() = { anything, line, shake, demo, wipe, turned, felt };
  for (int i = 0; i < 7; i++) if (c < 2 || atoi(a[1]) == i) parts[i]();
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
