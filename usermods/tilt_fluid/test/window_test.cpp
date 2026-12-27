// Checks of the window: the picture is what an eye in front of the panel would see, tilting moves it the right way
// in every position of the panel, the floor is on the side that is down, noise and jolts are not seen, the gyroscope
// and the accelerometer together know better than each alone, broken input does no harm.
// Argument 0-5 runs one part, none runs all.
#include "../window_core.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltwindow;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static const float FPS = 1 / 43.0f;
static int R(uint32_t c) { return c >> 16 & 255; }
static int G(uint32_t c) { return c >> 8 & 255; }
static int B(uint32_t c) { return c & 255; }

struct Rig {
  int w, h; std::vector<uint32_t> state, out, lut; Window s; Params p; Look look = Window::defaultLook();   // nearly exact size, so that ASan sees overruns
  Rig(int w_, int h_) : w(w_), h(h_), state((Window::stateSize(w_, h_) + 3) / 4, 0xA5A5A5A5), out(w_ * h_), lut(256, 0xFFFFFF) { p.sway = 0; }   // rubbish left by another effect
  int home = 0;
  bool attach() { return s.attach((uint8_t *)state.data(), w, h, home, 0, 5); }
  void step(float dt = FPS) { p.dt = dt * p.speed; CHECK(!attach(), "state lost"); s.step(p); }
  void hold(float gx, float gy, float gz, float secs, float dt = FPS) { p.gx = gx; p.gy = gy; p.gz = gz; for (float t = 0; t < secs; t += dt) step(dt); }
  void draw() {
    if (p.tunnel) s.paintTunnel(lut.data());
    for (int y = 0; y < h; y++) { const uint32_t *row = p.tunnel ? s.tunnelRow(y) : s.roomRow(y, look); std::copy(row, row + w, out.begin() + y * w); }
  }
  bool sane() const {
    const auto &d = *s.hd;
    const float r2 = d.rx * d.rx + d.ry * d.ry + d.rz * d.rz;
    return r2 > 0.8f && r2 < 1.2f && fabsf(d.fx) < 1.1f && fabsf(d.fy) < 1.1f && fabsf(d.fz) < 1.1f && fabsf(d.yaw) < 1.5f && fabsf(d.ax) < 1.1f && fabsf(d.ay) < 1.1f && fabsf(d.az) < 1.1f && fabsf(d.aw) < 1.5f && d.home < 4 && fabsf(d.ex) <= 4 && fabsf(d.ey) <= 4 && d.fade >= 0 && d.fade <= 1 && d.floor < 4 && d.wanted < 4 && d.swing >= 0 && d.swing <= 1 && d.turn >= 0 && d.turn < 26 && d.travel >= 0 && d.travel < 256 && d.wave >= 0 && d.wave < 38 && d.calm >= 0 && d.calm < 62;
  }
};

// every size, any input
static void anything() {
  for (auto &z : { std::pair<int,int>{7,64}, {64,7}, {1,1}, {0,0}, {2000,64} }) CHECK(!Window::stateSize(z.first, z.second), "%dx%d is not for this", z.first, z.second);
  static const int sizes[][2] = { {64,64}, {64,32}, {32,64}, {8,8}, {8,64}, {64,9}, {16,16}, {128,64}, {255,255}, {33,17}, {1024,8} };
  for (auto &z : sizes) {
    Rig r(z[0], z[1]);
    CHECK(r.attach(), "not fresh");
    for (int i = 0; i < 1500; i++) {
      const bool wild = i < 1000;
      auto odd = [&](float a, float b, int n) { return wild && i % n == 0 ? (i & 1 ? NAN : i & 2 ? INFINITY : -INFINITY) : rf(a, b); };
      r.attach();
      r.p.dt = odd(-0.1f, 0.3f, 13); r.p.speed = odd(-0.1f, 2, 19); r.p.gx = odd(-1, 1, 7); r.p.gy = odd(-1, 1, 11); r.p.gz = odd(-1, 1, 17);
      if (i % 40 < 25) { r.p.wx = odd(-20, 20, 41); r.p.wy = odd(-20, 20, 43); r.p.wz = odd(-20, 20, 47); } else r.p.wx = r.p.wy = r.p.wz = 0;
      r.p.force = odd(-1, 4, 23); r.p.depth = odd(-1, 8, 29); r.p.tiles = odd(-1, 20, 31); r.p.sway = odd(-0.5f, 1.5f, 37);
      r.p.tunnel = i / 90 % 2; r.p.demo = i / 200 % 2;
      if (i % 170 == 60) r.s.again(0);
      r.s.step(r.p);
      if (!r.sane()) { CHECK(false, "%dx%d: insane at %d", z[0], z[1], i); break; }
      if (i % (z[0] * z[1] > 10000 ? 60 : 7) == 0) r.draw();
    }
  }
}

// the walls are where an independent ray says they are
static void rays() {
  for (auto &z : { std::pair<int,int>{64,64}, {64,32}, {32,64}, {128,64} }) for (float depth : { 0.5f, 1.5f, 4.0f }) {
    Rig r(z.first, z.second);
    r.look = { {200, 0, 0}, {0, 0, 200}, {0, 200, 0}, {200, 200, 200}, {0, 200, 0}, {0, 200, 0}, { {0,0,0}, {0,0,0}, {0,0,0} } };
    r.p.depth = depth; r.p.force = 1; r.attach();
    int wrong = 0, seen = 0, blank = 0;
    for (int k = 0; k < 40; k++) {
      const float a = k * 0.8f, t = 0.018f * k;
      r.hold(t * cosf(a), t * sinf(a), sqrtf(1 - t * t), 0.6f);
      r.draw();
      const double u = std::min(r.w, r.h), E = u * sqrt(std::max(0.16, double(EYE) * EYE - r.s.eyeX() * r.s.eyeX() - r.s.eyeY() * r.s.eyeY())), D = depth * u, ex = r.s.eyeX() * u, ey = r.s.eyeY() * u, hx = r.w / 2.0, hy = r.h / 2.0;
      auto hit = [&](double x, double y) {   // 0 back, 1 left, 2 right, 3 floor or ceiling: walk along the ray
        const double dx = (x - hx - ex) / E, dy = (y - hy - ey) / E;
        double best = D; int what = 0;
        for (int side = 0; side < 4; side++) {
          const double v = side < 2 ? dx : dy, from = side < 2 ? x - hx : y - hy, wall = (side < 2 ? hx : hy) * (side & 1 ? 1 : -1);
          if (v * wall <= 0) continue;
          const double depthThere = (wall - from) / v;
          if (depthThere < best) { best = depthThere; what = side == 0 ? 1 : side == 1 ? 2 : 3; }
        }
        return what;
      };
      for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) {
        const int what = hit(x + 0.5, y + 0.5);
        if (!what || hit(x, y) != what || hit(x + 1, y) != what || hit(x, y + 1) != what || hit(x + 1, y + 1) != what) continue;   // mixed pixel; the window is in the back wall
        const uint32_t c = r.out[y * r.w + x];
        if (R(c) + G(c) + B(c) < 6) { blank++; continue; }   // the cube
        seen++;
        const bool lamp = R(c) > 0 && G(c) > 0 && B(c) > 0;
        const int is = lamp ? 3 : R(c) > G(c) + B(c) ? 1 : B(c) > R(c) + G(c) ? 2 : 3;
        wrong += is != what;
      }
    }
    printf("%3dx%-3d depth %.1f: %d pixels compared, %d wrong, %d behind the cube\n", r.w, r.h, depth, seen, wrong, blank);
    CHECK(wrong == 0 && seen > 20000 && blank < seen / 2, "walls in the wrong place");
  }
}

// lowering a side of the panel moves the eye to the other side, however the panel is held
static void directions() {
  const float s = sinf(0.26f), c = cosf(0.26f), q = sqrtf(0.5f);
  struct { const char *what; float rx, ry, rz, gx, gy, gz; int x, y; } all[] = {
    { "flat, right side down",             0, 0, 1,   s, 0, c,   -1, 0 },
    { "flat, left side down",              0, 0, 1,  -s, 0, c,    1, 0 },
    { "flat, lower side down",             0, 0, 1,   0, s, c,    0, -1 },
    { "flat, upper side down",             0, 0, 1,   0, -s, c,   0, 1 },
    { "upright, top away from the eye",    0, 1, 0,   0, c, s,    0, 1 },
    { "upright, top towards the eye",      0, 1, 0,   0, c, -s,   0, -1 },
    { "upright, right side down",          0, 1, 0,   s, c, 0,   -1, 0 },
    { "upright, left side down",           0, 1, 0,  -s, c, 0,    1, 0 },
    { "upside down, right side down",      0, -1, 0,  s, -c, 0,  -1, 0 },
    { "on the left side, top away",       -1, 0, 0,  -c, 0, s,   -1, 0 },   // the side that is down here is the left one
    { "on the right side, lower side down", 1, 0, 0,  c, s, 0,    0, -1 },
    { "leaning, right side down",          0, q, q,   s, q * c, q * c, -1, 0 },
    { "leaning, top farther away",         0, q, q,   0, sinf(0.785f - 0.26f), cosf(0.785f - 0.26f), 0, 1 },
    { "ceiling, right side down",          0, 0, -1,  s, 0, -c,   1, 0 },   // seen from below the eye is under the panel
  };
  for (auto &t : all) {
    Rig r(64, 64); r.attach();
    r.hold(t.rx, t.ry, t.rz, 1);
    CHECK(fabsf(r.s.eyeX()) < 0.01f && fabsf(r.s.eyeY()) < 0.01f, "%s: not straight ahead at rest", t.what);
    r.hold(t.gx, t.gy, t.gz, 1);
    const float x = r.s.eyeX(), y = r.s.eyeY();
    CHECK((t.x ? x * t.x > 0.2f : fabsf(x) < 0.05f) && (t.y ? y * t.y > 0.2f : fabsf(y) < 0.05f), "%s: the eye is at %.2f %.2f", t.what, x, y);
  }
  // so the wall on the lowered side comes into view
  Rig r(64, 64); r.attach();
  r.look = { {200, 0, 0}, {0, 0, 200}, {0, 60, 0}, {0, 0, 0}, {0, 60, 0}, {0, 60, 0}, { {0,0,0}, {0,0,0}, {0,0,0} } };
  auto count = [&](int (*f)(uint32_t)) { int n = 0; for (uint32_t p : r.out) n += f(p) > 60; return n; };
  r.hold(0, 0, 1, 1); r.draw(); const int left = count(R), right = count(B);
  r.hold(s, 0, c, 1); r.draw();
  CHECK(abs(left - right) < left / 4 && count(B) > right * 1.3 && count(R) < left * 0.8, "right wall %d -> %d, left wall %d -> %d", right, count(B), left, count(R));

  // the floor goes to the side that is down, and the picture is the same one, turned
  Rig a(64, 64), b(64, 64); a.attach(); b.attach();
  a.hold(0, 1, 0, 3); a.draw();
  static const float down[4][2] = { {0,1}, {-1,0}, {0,-1}, {1,0} };
  for (int k = 0; k < 4; k++) {
    Rig n(64, 64); n.attach(); n.hold(down[k][0], down[k][1], 0, 3); n.draw();
    CHECK(n.s.hd->floor == k, "side %d is down, the floor is on %d", k, n.s.hd->floor);
    int diff = 0;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
      const int c = k == 0 ? x : k == 1 ? y : k == 2 ? 63 - x : 63 - y, q = k == 0 ? y : k == 1 ? 63 - x : k == 2 ? 63 - y : x;
      const uint32_t p1 = n.out[y * 64 + x], p2 = a.out[q * 64 + c];
      diff = std::max(diff, std::max(abs(R(p1) - R(p2)), std::max(abs(G(p1) - G(p2)), abs(B(p1) - B(p2)))));
    }
    CHECK(diff <= 1, "side %d down: another picture, by %d", k, diff);
  }
  // leaning less, it is right from the start and after Straighten now, and lying flat it goes home
  for (int home = 0; home < 4; home++) {
    Rig n(64, 32); n.home = home; n.attach(); n.hold(0.05f, 0.03f, 0.998f, 2); CHECK(n.s.hd->floor == home, "lying flat, the floor is not at home");
    n.hold(-0.3f, 0, 0.954f, 1); CHECK(n.s.hd->floor == home, "tilted a little, the floor moves");
    n.hold(-0.7f, 0, 0.714f, 2); n.s.again(0); n.hold(-0.7f, 0, 0.714f, 1); CHECK(n.s.hd->floor == 1, "leaning on its left side, the floor is on %d", n.s.hd->floor);
    n.hold(0, 0, 1, 2); n.s.again(0); n.hold(0, 0, 1, 1); CHECK(n.s.hd->floor == home, "flat again after Straighten now, the floor is on %d", n.s.hd->floor);
  }
  // turned over slowly while it runs: dims, changes, comes back
  b.hold(0, 1, 0, 2);
  bool dark = false;
  for (float t = 0; t < 3; t += FPS) { const float v = std::min(3.14159f, t * 1.5f); b.hold(sinf(v), cosf(v), 0, FPS * 0.5f); dark |= b.s.hd->fade < 0.1f; }
  b.hold(0, -1, 0, 4);
  CHECK(dark && b.s.hd->floor == 2 && b.s.hd->fade == 1, "turned over: dark %d floor %d brightness %.2f", dark, b.s.hd->floor, b.s.hd->fade);
  // lying in the hands, tilted a lot in every direction: the room is never turned over
  Rig f(64, 64); f.attach(); f.hold(0, 0, 1, 2);
  for (float t = 0; t < 20; t += FPS) { f.hold(0.7f * cosf(t * 2), 0.7f * sinf(t * 2), 0.714f, FPS * 0.5f); CHECK(f.s.hd->wanted == 0, "tilted by 44 degrees the floor moves"); if (bad > 20) return; }
}

// rest position, noise, jolts, sway
static void calm() {
  const float s = sinf(0.26f), c = cosf(0.26f);
  { Rig r(64, 64); r.attach(); r.hold(0, 0, 1, 1);
    auto hand = [&](float secs) { for (float t = 0; t < secs; t += FPS) { const float v = 0.26f + 0.02f * sinf(t * 5); r.hold(sinf(v), 0, cosf(v), FPS * 0.5f); } };
    hand(1); const float x0 = r.s.eyeX(); hand(5); const float x1 = r.s.eyeX(); hand(15); const float x2 = r.s.eyeX(); hand(60);
    printf("held at 15 degrees: the eye goes to %.2f, after 6 s %.2f, after 21 s %.2f, after 80 s %.2f\n", x0, x1, x2, r.s.eyeX());
    CHECK(x1 / x0 > 0.7f && fabsf(r.s.eyeX()) < 0.05f, "a tilt has to hold for a while and then become the rest position");
    r.hold(-s, 0, c, 1); r.s.again(0); r.hold(-s, 0, c, 2); CHECK(fabsf(r.s.eyeX()) < 0.02f, "Straighten now does nothing"); }
  for (float deg : { 20.0f, 30.0f, 40.0f, 50.0f, 60.0f, 70.0f, 80.0f }) for (float held : { 0.5f, 2.0f, 3.0f }) {   // a large tilt that ends again
    Rig r(64, 64); r.attach(); float a = 0, t = 0, most = 0;
    auto hand = [&](float to, float secs) { for (float u = 0; u < secs; u += FPS, t += FPS) { a += std::max(-0.045f, std::min(0.045f, to - a)); const float v = a + 0.015f * sinf(t * 7), q = 0.015f * sinf(t * 5); r.hold(sinf(v), q, cosf(v), FPS * 0.5f); } };
    hand(0, 2); hand(deg / 57.3f, 0.6f); const float first = r.s.eyeX(); hand(deg / 57.3f, held); const float last = r.s.eyeX(); hand(0, 1);
    for (int i = 0; i < 43 * 4; i++) { hand(0, FPS * 0.5f); most = std::max(most, fabsf(r.s.eyeX())); }
    CHECK(most < 0.25f && last / first > 0.7f, "%.0f degrees for %.1f s: the eye goes from %.2f to %.2f, level again it is off by %.2f", deg, held, first, last, most);
  }
  for (float lean : { 0.3f, 0.8f, 1.57f }) {   // from the table onto a shelf
    Rig r(64, 64); r.attach(); r.hold(0, 0, 1, 1);
    float t = 0; while (t < 30) { const float n = rf(-0.003f, 0.003f); r.hold(n, sinf(lean) + n, cosf(lean), 0.1f); t += 0.1f; if (t > 1 && fabsf(r.s.eyeY()) < 0.05f) break; }
    printf("from lying to leaning by %.0f degrees: straight after %.1f s\n", lean * 57.3f, t); CHECK(t < 10, "too slow after a new position"); }
  { Rig r(64, 64); r.attach(); r.hold(0, 0, 1, 1); r.hold(0, 0, -1, 1); r.hold(0, 0, -1, 40); CHECK(r.sane() && fabsf(r.s.eyeX()) < 0.05f && fabsf(r.s.eyeY()) < 0.05f, "turned right over: %.2f %.2f", r.s.eyeX(), r.s.eyeY()); }
  { Rig r(64, 64); r.attach(); r.p.force = 2; r.hold(0, 0.17f, 0.985f, 3);   // noise
    float lo = 9, hi = -9, most = 0, last = r.s.eyeX();
    for (int i = 0; i < 43 * 30; i++) { r.hold(rf(-0.004f, 0.004f), 0.17f + rf(-0.004f, 0.004f), 0.985f, FPS * 0.5f); const float x = r.s.eyeX(); lo = std::min(lo, x); hi = std::max(hi, x); most = std::max(most, fabsf(x - last)); last = x; }
    printf("noise of +-4 mg at double force: the far end wanders by %.2f pixels, %.3f per frame\n", (hi - lo) * 64, most * 64);
    CHECK((hi - lo) * 64 < 0.6f && most * 64 < 0.12f, "noise is seen"); }
  { Rig r(64, 64); r.attach(); r.hold(0, 1, 0, 2); r.p.gz = 0;   // jolts, readings that fail
    for (int i = 0; i < 40; i++) { r.hold(3 * (i & 1 ? 1 : -1), 3, 0, FPS * 0.5f); r.hold(0, 0, 0, FPS * 0.5f); }
    CHECK(fabsf(r.s.eyeX()) < 0.01f && r.s.hd->floor == 0, "a jolt or a failed reading moves the eye"); }
  for (float speed : { 0.2f, 1.0f, 2.0f }) for (float dt : { 0.012f, 0.023f, 0.06f }) {   // as quick at every speed and frame rate
    Rig r(64, 64); r.attach(); r.p.speed = speed; r.hold(0, 0, 1, 1); float t = 0; while (t < 5 && r.s.eyeX() > -0.17f) { r.hold(s, 0, c, dt * 0.5f, dt); t += dt; }
    CHECK(t > 0.04f && t < 0.5f, "speed %.1f, %.0f ms per frame: %.2f s to follow a tilt", speed, dt * 1000, t); }
  { Rig r(64, 64); r.attach(); r.p.sway = 0.5f; r.hold(0, 1, 0, 6); float most = 0, step = 0, x = r.s.eyeX();
    for (int i = 0; i < 43 * 26; i++) { r.hold(0, 1, 0, FPS * 0.5f); most = std::max(most, fabsf(r.s.eyeX())); step = std::max(step, fabsf(r.s.eyeX() - x)); x = r.s.eyeX(); }
    CHECK(most > 0.2f && most < 0.6f && step * 64 < 1.0f, "sway: as far as %.2f, %.2f pixels per frame", most, step * 64);
    r.hold(s, c, 0, 3); const float held = r.s.eyeX(); r.hold(s, c, 0, 0.7f); CHECK(r.s.hd->swing == 0 && fabsf(held - r.s.eyeX()) < 0.06f, "sways while it is tilted"); }
  { Rig r(64, 64); r.attach(); r.p.demo = true; r.p.gy = 1; float lo = 0, hi = 0; for (int i = 0; i < 43 * 26; i++) { r.step(); lo = std::min(lo, r.s.eyeX()); hi = std::max(hi, r.s.eyeX()); } CHECK(lo < -0.6f && hi > 0.6f, "Demo does not look around"); 
    r.p.demo = false; r.hold(0, 0, 1, 2); CHECK(fabsf(r.s.eyeX()) < 0.02f && r.sane(), "after Demo the panel is not straight"); }
}

// nothing flickers: while the eye moves by a fraction of a pixel the picture changes only a little, everywhere
static void smooth() {
  for (auto &z : { std::pair<int,int>{64,64}, {64,32} }) for (int tunnel = 0; tunnel < 2; tunnel++) for (float tiles : { 2.0f, 4.0f, 10.0f }) for (float depth : { 0.5f, 1.5f, 4.5f }) {
    Rig r(z.first, z.second); r.attach(); r.p.tunnel = tunnel; r.p.tiles = tiles; r.p.depth = depth; r.p.demo = true; r.p.gy = 1; r.p.speed = 0.2f;
    std::vector<uint32_t> before; double most = 0, sum = 0; int n = 0, worst = 0;
    for (int i = 0; i < 43 * 20; i++) {
      const float turn = r.s.hd->turn, travel = r.s.hd->travel;
      r.step(); r.s.hd->turn = turn; r.s.hd->travel = travel;   // only the eye moves
      r.draw();
      if (i > 60) { double d = 0; for (size_t k = 0; k < r.out.size(); k++) { const int e = std::max(abs(R(r.out[k]) - R(before[k])), std::max(abs(G(r.out[k]) - G(before[k])), abs(B(r.out[k]) - B(before[k])))); d += e; worst = std::max(worst, e); } d /= r.out.size(); most = std::max(most, d); sum += d; n++; }
      before = r.out;
    }
    printf("%dx%d %s, %2.0f tiles, depth %.1f: change per frame %.2f, at most %.2f, one pixel %d\n", r.w, r.h, tunnel ? "tunnel" : "room  ", tiles, depth, sum / n, most, worst);
    CHECK(most < 6 && worst < (tunnel ? 200 : 140), "flickers");
  }
}

// A panel that is really turned and pushed, with both sensors as tilt_fluid.cpp reads them
struct Body {
  float g[3], e[3];   // gravity and the way to the eye, seen from the panel
  float acc[3], rate[3] = {}, late = 0;
  Body(float x, float y, float z) : g{ x, y, z }, e{ 0, 0, -1 }, acc{ x, y, z } {}
  static void turn(float *v, const float *w, float dt) {   // what stands still in the room turns the other way, seen from the panel
    const float n = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]); if (n < 1e-6f) return;
    const float a = -n * dt, k[3] = { w[0] / n, w[1] / n, w[2] / n }, c = cosf(a), s = sinf(a), d = (k[0] * v[0] + k[1] * v[1] + k[2] * v[2]) * (1 - c);
    const float r[3] = { v[0] * c + (k[1] * v[2] - k[2] * v[1]) * s + k[0] * d, v[1] * c + (k[2] * v[0] - k[0] * v[2]) * s + k[1] * d, v[2] * c + (k[0] * v[1] - k[1] * v[0]) * s + k[2] * d };
    for (int i = 0; i < 3; i++) v[i] = r[i];
  }
  // one frame. off: error of the zero of the gyroscope, rad/s. push: acceleration in g
  void frame(Rig &r, float wx, float wy, float wz, bool gyro = true, float off = 0.0f, float push = 0.0f) {
    const float w[3] = { wx, wy, wz };
    for (int i = 0; i < 23; i++) {
      turn(g, w, 0.001f); turn(e, w, 0.001f);
      if ((late += 0.001f) >= 0.008f) { late = 0; for (int k = 0; k < 3; k++) { acc[k] += (g[k] + (k == 0 ? push : 0) + rf(-0.002f, 0.002f) - acc[k]) * 0.4f; rate[k] += (w[k] + off + rf(-0.002f, 0.002f) - rate[k]) * 0.4f; } }
    }
    r.p.gx = acc[0]; r.p.gy = acc[1]; r.p.gz = acc[2];
    r.p.wx = gyro ? rate[0] : 0; r.p.wy = gyro ? rate[1] : 0; r.p.wz = gyro ? rate[2] : 0;
    r.step(0.023f);
  }
  void run(Rig &r, float secs, float wx, float wy, float wz, bool gyro = true, float off = 0.0f) { for (int i = 0; i < secs / 0.023f; i++) frame(r, wx, wy, wz, gyro, off); }
};

static void gyroscope() {
  // turned by 15 degrees about every axis in every position: the eye goes where it really is, seen from the panel
  const float q = sqrtf(0.5f);
  for (auto &z : { std::array<float,3>{0,0,1}, {0,1,0}, {-1,0,0}, {0,-1,0}, {0,q,q} }) for (int axis = 0; axis < 2; axis++) for (float dir : { -1.0f, 1.0f }) {
    Rig r(64, 64); r.attach(); Body b(z[0], z[1], z[2]);
    b.run(r, 1, 0, 0, 0);
    b.run(r, 0.52f, axis == 0 ? dir * 0.5f : 0, axis == 1 ? dir * 0.5f : 0, 0); b.run(r, 0.6f, 0, 0, 0);
    const float soft = Window::limit(b.e[0] * EYE, b.e[1] * EYE), x = b.e[0] * EYE * soft, y = b.e[1] * EYE * soft;
    // a leaning panel exaggerates: there such a turn is partly one like a steering wheel
    CHECK(hypotf(r.s.eyeX() - x, r.s.eyeY() - y) < (z[1] == q ? 0.12f : 0.07f), "gravity %.1f %.1f %.1f, turned about %c by %+.0f: the eye is at %.2f %.2f, not %.2f %.2f", z[0], z[1], z[2], "xy"[axis], dir * 15, r.s.eyeX(), r.s.eyeY(), x, y);
  }
  // lying flat, turning it like a plate shows nothing
  { Rig r(64, 64); r.attach(); Body b(0, 0, 1); b.run(r, 1, 0, 0, 0); b.run(r, 3, 0, 0, 2); CHECK(hypotf(r.s.eyeX(), r.s.eyeY()) < 0.05f && r.s.hd->floor == 0, "turned like a plate the eye moves"); }
  // turned about the vertical and left there, it is straight ahead again; the error of the zero is not seen
  { Rig r(64, 64); r.attach(); Body b(0, 1, 0); b.run(r, 1, 0, 0, 0); b.run(r, 0.7f, 0, 1.0f, 0); const float x = r.s.eyeX(); b.run(r, 9, 0, 0, 0); CHECK(fabsf(x) > 0.4f && fabsf(r.s.eyeX()) < 0.05f, "turned about the vertical: %.2f, later %.2f", x, r.s.eyeX()); }
  for (float off : { -0.008f, 0.008f }) { Rig r(64, 64); r.attach(); Body b(0, 1, 0); b.run(r, 60, 0, 0, 0, true, off); CHECK(hypotf(r.s.eyeX(), r.s.eyeY()) < 0.05f, "half a degree per second of error: the eye is at %.2f %.2f", r.s.eyeX(), r.s.eyeY()); }
  for (float off : { -0.017f, 0.017f }) {   // in a hand that trembles, a whole degree per second of error
    Rig r(64, 64); r.attach(); Body b(0, 1, 0); float most = 0;
    for (int i = 0; i < 43 * 40; i++) { b.frame(r, 0.06f * cosf(i * 0.15f), 0, 0.05f * cosf(i * 0.11f), true, off); most = std::max(most, fabsf(r.s.eyeX())); }
    CHECK(most < 0.25f, "error of the gyroscope in the hand: the eye goes to %.2f", most);
  }
  // the tilt goes round in circles: in the mean the eye is where it really is
  for (float lean : { 0.0f, 20.0f, 45.0f, 70.0f, 90.0f, 135.0f }) for (float size : { 8.0f, 15.0f, 25.0f }) for (float dir : { -1.0f, 1.0f }) {
    Rig r(64, 64); r.attach(); const float l = lean / 57.3f; Body b(0, cosf(l), sinf(l)); b.run(r, 1, 0, 0, 0);
    double sx = 0, sy = 0, far = 0, drift = 0; int n = 0; const float a = size / 57.3f, f = 0.7f * 6.2832f;
    float vx = 0, vy = 0;   // tilt about x and y, turned from one to the next
    for (float t = 0; t < 20; t += 0.023f) {
      const float grow = std::min(1.0f, t), nx = grow * a * cosf(f * t), ny = grow * a * dir * sinf(f * t);
      // rates that bring the panel back to where it was after every circle: the derivative of a rotation vector
      const float dx = (nx - vx) / 0.023f, dy = (ny - vy) / 0.023f, mx = (nx + vx) / 2, my = (ny + vy) / 2, th = hypotf(mx, my) + 1e-4f, cross = mx * dy - my * dx;
      const float k1 = (1 - cosf(th)) / (th * th), k2 = (th - sinf(th)) / (th * th * th);
      b.frame(r, dx + k2 * my * cross, dy - k2 * mx * cross, -k1 * cross); vx = nx; vy = ny;
      if (t > 20 - 1 / 0.7f * 4) { const float ex = b.e[0] * EYE, ey = b.e[1] * EYE, soft = Window::limit(ex, ey); far += hypot(ex, ey); drift += b.g[0]; sx += r.s.eyeX() - ex * soft; sy += r.s.eyeY() - ey * soft; n++; }
    }
    CHECK(fabs(far / n - EYE * sinf(a)) < 0.08 && fabs(drift / n) < 0.03, "the test does not go in circles: %.2f, %.2f", far / n, drift / n);
    CHECK(hypot(sx / n, sy / n) < 0.17f, "circles of %.0f degrees at a lean of %.0f: the eye is off by %.2f %.2f", size, lean, sx / n, sy / n);
  }
  // turned about the vertical and back at once
  for (float deg : { 40.0f, 50.0f, 55.0f, 60.0f }) { Rig r(64, 64); r.attach(); Body b(0, 1, 0); b.run(r, 1, 0, 0, 0); const float v = 1.5f, s = deg / 57.3f / v; b.run(r, s, 0, v, 0); b.run(r, 0.3f, 0, 0, 0); b.run(r, s, 0, -v, 0); b.run(r, 1, 0, 0, 0);
    CHECK(fabsf(r.s.eyeX()) < 0.25f, "turned about the vertical by %.0f and back: %.2f", deg, r.s.eyeX()); }
  // held so long that the view is on its way, then back, in a hand that trembles
  for (float deg : { 45.0f, 60.0f, 80.0f }) for (float held : { 4.0f, 5.0f, 6.0f, 8.0f }) {
    Rig r(64, 64); r.attach(); Body b(0, 0, 1); float a = 0, t = 0;
    auto hand = [&](float to, float secs) { for (float u = 0; u < secs; u += 0.023f, t += 0.023f) { const float step = std::max(-0.045f, std::min(0.045f, to - a)); a += step; b.frame(r, step / 0.023f + 0.09f * cosf(6 * t), 0.07f * cosf(5 * t), 0); } };
    hand(0, 2); hand(deg / 57.3f, held); hand(0, 8); float most = 0; for (int i = 0; i < 43 * 3; i++) { hand(0, 0.02f); most = std::max(most, fabsf(r.s.eyeY())); }
    CHECK(most < 0.25f, "%.0f degrees for %.0f s and back: 8 s later it is off by %.2f", deg, held, most);
  }
  // picked up from the table and played with at once: a tilt has to hold, as without the picking up
  { int stuck = 0, frames = 0;
    for (int run = 0; run < 12; run++) { Rig r(64, 64); r.attach(); Body b(0, 0, 1); b.run(r, 2, 0, 0, 0); b.run(r, 1, -1.0f, 0, 0); const float f = rf(0.8f, 3.0f), h = rf(0.8f, 3.0f);
      float vx = 0, vy = 0;
      for (float t = 0; t < 40; t += 0.023f) {
        const float nx = 0.35f * sinf(f * t), ny = 0.35f * sinf(h * t), dx = (nx - vx) / 0.023f, dy = (ny - vy) / 0.023f, mx = (nx + vx) / 2, my = (ny + vy) / 2, th = hypotf(mx, my) + 1e-3f, cross = mx * dy - my * dx;
        const float k1 = (1 - cosf(th)) / (th * th), k2 = (th - sinf(th)) / (th * th * th);
        b.frame(r, dx + k2 * my * cross, dy - k2 * mx * cross, -k1 * cross); vx = nx; vy = ny;
        if (t > 12) { frames++; stuck += r.s.hd->chase; } } }
    printf("picked up and played with: the view runs after the hand for %.0f %% of the time\n", 100.0 * stuck / frames);
    CHECK(stuck < frames * 0.1, "the view keeps running after the hand"); }
  // picked up from the table and rocked without a pause
  for (int with = 0; with < 2; with++) {
    Rig r(64, 64); r.attach(); Body b(0, 0, 1); b.run(r, 2, 0, 0, 0, with); b.run(r, 1, -1.2f, 0, 0, with);
    float t = 0; double sum = 0; int n = 0;
    for (; t < 14; t += 0.023f) { b.frame(r, 0.2f * 3.14f * cosf(3.14f * t), 0, 0, with); if (t > 10) { sum += r.s.eyeY(); n++; } }
    CHECK(fabs(sum / n) < 0.25, "picked up and rocked: after 10 s the eye is off by %.2f", sum / n);
  }
  // turning round with the panel in the hands
  { Rig r(64, 64); r.attach(); Body b(0, 0.94f, 0.34f); b.run(r, 1, 0, 0, 0); b.run(r, 1, 0, 1.57f * 0.94f, 1.57f * 0.34f); b.run(r, 3, 0, 0, 0); CHECK(fabsf(r.s.eyeX()) < 0.15f, "3 s after turning round with the panel the eye is at %.2f", r.s.eyeX()); }
  // pushed to and fro without being turned, and how quickly it follows: both better with a gyroscope
  float shake[2], late[2], noise[2];
  for (int with = 0; with < 2; with++) {
    { Rig r(64, 64); r.attach(); Body b(0, 0, 1); b.run(r, 1, 0, 0, 0, with); float most = 0; for (int i = 0; i < 200; i++) { b.frame(r, 0, 0, 0, with, 0, 0.3f * sinf(i * 0.023f * 6.28f * 1.5f)); most = std::max(most, fabsf(r.s.eyeX())); } shake[with] = most; }
    { Rig r(64, 64); r.attach(); Body b(0, 0, 1); b.run(r, 1, 0, 0, 0, with); double sum = 0; int n = 0; for (int i = 0; i < 300; i++) { b.frame(r, 0, 2.0f * cosf(i * 0.023f * 6.28f), 0, with); const float x = b.e[0] * EYE, soft = x * Window::limit(x, 0); if (i > 43) { sum += fabsf(soft - r.s.eyeX()); n++; } } late[with] = sum / n; }
    { Rig r(64, 64); r.attach(); r.p.force = 2; Body b(0, 1, 0); b.run(r, 3, 0, 0, 0, with); float lo = 9, hi = -9; for (int i = 0; i < 1300; i++) { b.frame(r, 0, 0, 0, with); lo = std::min(lo, r.s.eyeX()); hi = std::max(hi, r.s.eyeX()); } noise[with] = (hi - lo) * 64; }
  }
  printf("without and with the gyroscope: pushed by 0.3 g the eye goes %.2f / %.2f, rocked once a second it is off by %.2f / %.2f, at rest it wanders %.2f / %.2f pixels at double force\n", shake[0], shake[1], late[0], late[1], noise[0], noise[1]);
  CHECK(shake[1] < 0.4f * shake[0] && late[1] < 0.8f * late[0] && noise[1] < 0.5f, "the gyroscope does not help");
  // when it stops giving rates nothing jumps
  { Rig r(64, 64); r.attach(); Body b(0, 0, 1); b.run(r, 1, 0, 0, 0); float most = 0; for (int i = 0; i < 400; i++) { const float x = r.s.eyeX(); b.frame(r, 0, 0.8f * cosf(i * 0.1f), 0, i / 40 % 2); most = std::max(most, fabsf(r.s.eyeX() - x)); } CHECK(most < 0.12f, "jumps by %.2f when the gyroscope comes and goes", most); }
}

int main(int argc, char **argv) {
  const int only = argc > 1 ? atoi(argv[1]) : -1;
  void (*parts[])() = { anything, rays, directions, calm, smooth, gyroscope };
  for (int i = 0; i < 6; i++) if (only < 0 || only == i) { srand(1 + i); parts[i](); }
  printf(bad ? "%d BAD\n" : "all good\n", bad);
  return bad != 0;
}
