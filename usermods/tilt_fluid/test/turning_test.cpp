// Checks of accelerometer and gyroscope together: which way is down while the panel is turned and pushed, and what turning
// the panel does to the water, the sand and the mercury. Argument 0-3 runs one part, none runs all.
#define FLUID_HOT
#include "../fluid_core.h"
#define private public   // the speed of the grains
#include "../sand_core.h"
#undef private
#include "../mercury_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static const float NAN_ = 0.0f / 0.0f, DT = 0.0233f;

// The panel in the hand: true gravity in its own axes, turned with w (rad/s), pushed with a (g), seen through the sensor
struct Hand {
  double g[3] = { 1, 0, 0 }; float smooth[3] = { 1, 0, 0 }, off[3]; uint32_t now = 1000; bool first = true;
  tiltmotion::Gyro gyro; tiltmotion::Down down;
  Hand() { for (float &o : off) o = rf(-8, 8); }
  void step(const float w[3], const float a[3], float noise = 1) {
    const double dt = 0.008;
    for (int k = 0; k < 8; k++) {
      const double q = dt / 8, x = g[0] - (w[1] * g[2] - w[2] * g[1]) * q, y = g[1] - (w[2] * g[0] - w[0] * g[2]) * q, z = g[2] - (w[0] * g[1] - w[1] * g[0]) * q, n = sqrt(x * x + y * y + z * z);
      g[0] = x / n; g[1] = y / n; g[2] = z / n;
    }
    float rate[3], acc[3];
    for (int i = 0; i < 3; i++) {
      rate[i] = w[i] * 57.29578f + off[i] + noise * rf(-0.3f, 0.3f);
      rate[i] = rate[i] > 1024 ? 1024 : rate[i] < -1024 ? -1024 : rate[i];
      acc[i] = g[i] + a[i] + noise * rf(-0.006f, 0.006f);
    }
    gyro.feed(rate, acc, now, first);
    for (int i = 0; i < 3; i++) smooth[i] = first ? acc[i] : smooth[i] + (acc[i] - smooth[i]) * 0.4f;
    down.feed(rate, smooth, gyro, 0.008f, first);
    first = false; now += 8;
  }
  float wrong(const float *v) const { const double n = sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), c = (v[0] * g[0] + v[1] * g[1] + v[2] * g[2]) / n; return acos(c > 1 ? 1 : c) * 57.3; }
  float wrongDown() const { const float v[3] = { down.x, down.y, down.z }; return wrong(v); }
};

static void sensor() {
  const float none[3] = { 0, 0, 0 };
  float worstTurn = 0, worstPush = 0, plainPush = 0, least = 9, falsePush = 0;
  for (int k = 0; k < 200; k++) {
    Hand h;
    const float slow[3] = { 0.5f, 0, 0 };
    for (int i = 0; i < 20; i++) h.step(slow, none);
    CHECK(!h.down.ready() && h.down.push() == 0 && h.down.x == h.smooth[0] && h.down.z == h.smooth[2], "without a zero it is not the accelerometer");
    for (int i = 0; i < 150; i++) h.step(none, none);
    CHECK(h.down.ready() && h.wrongDown() < 1.0f, "%.1f degrees off at rest", h.wrongDown());
    // turned by hand, up to one turn per second
    const float w[3] = { rf(-3.6f, 3.6f), rf(-3.6f, 3.6f), rf(-3.6f, 3.6f) };
    for (int i = 0; i < 125; i++) { h.step(w, none); worstTurn = fmaxf(worstTurn, h.wrongDown()); falsePush = fmaxf(falsePush, h.down.push()); }
    for (int i = 0; i < 150; i++) h.step(none, none);
    CHECK(h.wrongDown() < 1.5f, "%.1f degrees off after a turn", h.wrongDown());
    // shaken along a random direction, 1 g, 3 times a second. It must not look like tilting, and be felt
    float d[3] = { rf(-1, 1), rf(-1, 1), rf(-1, 1) }; const float n = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) + 1e-3f; float most = 0;
    for (int i = 0; i < 250; i++) {
      const float s = 1.0f * sinf(i * 0.008f * 3 * 6.2832f) / n, a[3] = { d[0] * s, d[1] * s, d[2] * s };
      h.step(none, a);
      worstPush = fmaxf(worstPush, h.wrongDown()); plainPush = fmaxf(plainPush, h.wrong(h.smooth)); most = fmaxf(most, h.down.push());
    }
    least = fminf(least, most);
    for (int i = 0; i < 400; i++) h.step(none, none);
    CHECK(h.wrongDown() < 1.5f && h.down.push() < 0.05f, "%.1f degrees, %.2f g left after shaking", h.wrongDown(), h.down.push());
    // faster than the gyroscope can show: wrong for a moment, but not for long
    const float wild[3] = { 25, 0, 20 };
    for (int i = 0; i < 40; i++) h.step(wild, none);
    for (int i = 0; i < 500; i++) h.step(none, none);
    CHECK(h.wrongDown() < 2.0f, "%.1f degrees off 4 s after a wild turn", h.wrongDown());
  }
  printf("down: %.1f deg off while turned, %.1f while shaken (accelerometer alone %.1f); shake felt %.2f g at least, turning felt as %.2f g\n", worstTurn, worstPush, plainPush, least, falsePush);
  CHECK(worstTurn < 5, "too late while turning"); CHECK(worstPush < 0.35f * plainPush, "a push still looks like a tilt");
  CHECK(least > 0.7f, "a shake is not felt in every direction"); CHECK(falsePush < 0.5f, "turning is taken for a shake");
}

// Mean turning of a cloud about the middle, rad/s, clockwise, and its mean distance
template<class T> static void cloud(unsigned n, float mx, float my, T get, float &spin, float &away) {
  double l = 0, i2 = 0, r = 0;
  for (unsigned i = 0; i < n; i++) { float x, y, u, v; get(i, x, y, u, v); x -= mx; y -= my; l += x * v - y * u; i2 += x * x + y * y; r += sqrt(x * x + y * y); }
  spin = l / i2; away = r / n;
}

struct Water {
  int w, h; std::vector<uint32_t> a, b, c; tiltfluid::Fluid f;
  Water(int w, int h, float fill = 0.35f) : w(w), h(h) {
    const auto z = tiltfluid::Fluid::sizesFor(w, h, 0.6f); a.assign(z.state / 4 + 1, 0xAAAAAAAA); b.assign(z.grid / 4 + 1, 0); c.assign(z.ink / 4 + 1, 0);
    f.attach((uint8_t *)a.data(), (uint8_t *)b.data(), (uint8_t *)c.data(), w, h, 0.6f, 9); f.fillBottom(f.countForFill(fill));
  }
  void run(int n, float gx, float gy, float turn, float dt = DT) { for (int i = 0; i < n; i++) { f.step({ dt, gx * 200, gy * 200, 0.97f, 0, 1.5f, 15, turn, sqrtf(gx * gx + gy * gy) }); f.render(2); } }
  void scatter() {}
  void look(float &s, float &r) { cloud(f.hd->count, f.shape.nx * .5f, f.shape.ny * .5f, [&](unsigned i, float &x, float &y, float &u, float &v) { x = f.px[i]; y = f.py[i]; u = f.vx[i]; v = f.vy[i]; }, s, r); }
  bool sane() { for (int i = 0; i < f.hd->count; i++) if (!(f.px[i] >= 1 && f.px[i] <= f.shape.nx - 1 && f.py[i] >= 1 && f.py[i] <= f.shape.ny - 1 && fabsf(f.vx[i]) < 1e5f && fabsf(f.vy[i]) < 1e5f)) return false; return true; }
};
struct Dunes {
  int w, h; std::vector<uint32_t> a, b; tiltsand::Sand s;
  Dunes(int w, int h) : w(w), h(h), a(tiltsand::Sand::stateSize(w, h, 0.6f) / 4 + 1), b(tiltsand::Sand::workSize(w, h, 0.6f) / 4 + 1) {}
  void run(int n, float gx, float gy, float turn, float dt = DT) { for (int i = 0; i < n; i++) { s = tiltsand::Sand(); s.attach((uint8_t *)a.data(), (uint8_t *)b.data(), w, h, 0.6f, 7); s.adjustCount(w * h * 0.3f + 1, dt); s.step({ dt, gx, gy, 250, 0.5f, 0, false, turn }); } }
  void scatter() { for (int i = 0; i < 60; i++) { s = tiltsand::Sand(); s.attach((uint8_t *)a.data(), (uint8_t *)b.data(), w, h, 0.6f, 7); s.step({ DT, 0, 0, 250, 0.5f, 3, false }); } }
  void look(float &q, float &r) { cloud(s.hd->count, w * .5f, h * .5f, [&](unsigned i, float &x, float &y, float &u, float &v) { x = s.px[i] / 256.f; y = s.py[i] / 256.f; u = s.vx[i] / 64.f; v = s.vy[i] / 64.f; }, q, r); }
  bool sane() { std::vector<int> seen(s.hd->count); int n = 0; for (int i = 0; i < w * h; i++) { const int g = s.grainAt(i % w, i / w); if (g < 0) continue; if (g >= s.hd->count || seen[g]++) return false; n++; } return n == s.hd->count; }
};
struct Metal {
  int w, h; unsigned n; std::vector<uint32_t> a, b; tiltmercury::Mercury m;
  Metal(int w, int h, float fill = 0.12f) : w(w), h(h), n(tiltmercury::Mercury::countFor(w, h, fill)), a(tiltmercury::Mercury::stateSize(w, h) / 4 + 1), b(tiltmercury::Mercury::workSize(w, h) / 4 + 1) { m.attach((uint8_t *)a.data(), (uint8_t *)b.data(), w, h, n, 5); }
  void run(int k, float gx, float gy, float turn, float dt = DT) { for (int i = 0; i < k; i++) { m.step({ dt, n, gx, gy, 100.0f * (w > h ? w : h) / 64, 0, 1, 0, 0, turn }); m.render(); } }
  void scatter() {}
  void look(float &q, float &r) { cloud(m.hd->count, w * .5f, h * .5f, [&](unsigned i, float &x, float &y, float &u, float &v) { x = m.x[i]; y = m.y[i]; u = m.u[i]; v = m.v[i]; }, q, r); }
  bool sane() { for (unsigned i = 0; i < m.hd->count; i++) if (!(m.x[i] >= 0 && m.x[i] <= w && m.y[i] >= 0 && m.y[i] <= h && fabsf(m.u[i]) < 1e5f && fabsf(m.v[i]) < 1e5f)) return false; return true; }
};

template<class T> static void feels(const char *name, float swirlLeast, float outLeast) {
  for (int way = -1; way <= 1; way += 2) {
    T flat(64, 64); float s, r, r0, r1;
    flat.run(150, 0, 0.5f, 0); flat.run(150, 0.5f, 0, 0); flat.run(100, 0, 0, 0);   // some of it is lying around
    flat.scatter(); flat.run(30, 0, 0, 0);
    flat.look(s, r0);
    flat.run(1, 0, 0, 0); flat.run(2, 0, 0, 3.0f * way); flat.look(s, r);
    CHECK(s * way < -swirlLeast, "%s is not left behind when the flat panel is turned: %.2f rad/s for %d", name, s, 3 * way);
    const float first = s;
    flat.run(130, 0, 0, 5.0f * way); flat.look(s, r1);
    CHECK(r1 > r0 + outLeast, "%s does not fly outwards: %.1f -> %.1f", name, r0, r1); CHECK(flat.sane(), "%s is broken", name);
    flat.run(400, 0, 0, 0); flat.look(s, r);
    CHECK(fabsf(s) < 0.1f, "%s goes on turning on a panel at rest: %.2f", name, s);
    printf("%s: turned at 3 rad/s it runs back at %.2f, mean distance from the middle %.1f -> %.1f px\n", name, first, r0, r1);
  }
  // upright: gravity stays in charge
  T up(64, 64); float s, r0, r; up.run(400, 0, 1, 0); up.look(s, r0); up.run(80, 0, 1, 3.0f); CHECK(up.sane(), "%s upright", name); up.run(300, 0, 1, 0); up.look(s, r);
  CHECK(fabsf(r - r0) < 2.5f && fabsf(s) < 0.6f, "%s upright does not settle again: %.1f %.1f, %.2f", name, r0, r, s);
  // sizes, wild and broken input
  static const int sizes[][2] = { {64,32}, {32,64}, {8,8}, {2,2}, {1,64}, {17,5}, {128,64}, {255,255} };
  for (auto &z : sizes) {
    T t(z[0], z[1]);
    for (int k = 0; k < (z[0] > 200 ? 6 : 60); k++) { t.run(2, rf(-1, 1), rf(-1, 1), k % 7 == 0 ? NAN_ : k % 7 == 1 ? 1e30f : k % 7 == 2 ? -39 : rf(-20, 20), rf(0.001f, 0.08f)); CHECK(t.sane(), "%s %dx%d broken", name, z[0], z[1]); }
  }
}

int main(int c, char **a) {
  const int part = c > 1 ? atoi(a[1]) : -1;
  if (part < 0 || part == 0) sensor();
  if (part < 0 || part == 1) feels<Water>("water", 1.0f, 1.0f);
  if (part < 0 || part == 2) feels<Dunes>("sand", 0.8f, 1.0f);
  if (part < 0 || part == 3) feels<Metal>("mercury", 0.8f, 1.0f);
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
