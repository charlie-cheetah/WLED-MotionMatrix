// Checks of the level and test screen: the angles and the bubble are right in every position, the numbers are what the sensor
// says and fit into their columns, nothing is drawn outside any panel, broken input does no harm.
#include "../imu_core.h"
#include "../motion_core.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>
using namespace tiltimu;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static const float RAD = 1 / 57.29578f;

struct Rig {
  Imu::State state; Imu imu{state}; Params p; uint32_t now = 0xFFFFF000u;   // the clock starts over on the way
  Rig() { memset(&state, 0xA5, sizeof(state)); CHECK(imu.attach(false), "rubbish taken for a state"); CHECK(!imu.attach(false), "state lost"); }
  void hold(const Reading &r, int ms = 1500) { for (int t = 0; t < ms; t += 23, now += 23) imu.feed(r, p, now); }
  std::vector<uint32_t> draw(int w, int h) {
    std::vector<uint32_t> out(w * h);
    imu.draw(w, h, p, [&](int x, int y, uint32_t c) {
      if (x < 0 || y < 0 || x >= w || y >= h) { CHECK(false, "pixel %d,%d outside %dx%d", x, y, w, h); return; }
      out[y * w + x] = c;
    });
    return out;
  }
  // the middle of the bubble, from the middle of a picture that shows nothing else
  void bubble(float &x, float &y) {
    const int n = 31; auto o = draw(n, n); float sum = 0; x = y = 0;
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) {
      const uint32_t c = o[j * n + i]; const float k = fabsf(float(c >> 8 & 255) - float(c & 255));   // the glass is grey
      sum += k; x += k * (i - 15); y += k * (j - 15);
    }
    CHECK(sum > 0, "no bubble"); x /= sum; y /= sum;
  }
};
static Reading at(float x, float y, float z) { Reading r; r.v[0] = r.down[0] = x; r.v[1] = r.down[1] = y; r.v[2] = r.down[2] = z; r.there = r.zeroed = true; return r; }

int main() {
  // upright on every side, turned clockwise by a and leaning back by b
  for (int q = 0; q < 4; q++) for (float a = -40; a <= 40; a += 5) for (float b = -30; b <= 30; b += 15) {
    Rig g; const float t = (q * 90 + a) * RAD, c = cosf(b * RAD);
    g.hold(at(sinf(t) * c, cosf(t) * c, sinf(b * RAD)));
    CHECK(!g.state.flat && fabsf(g.state.angle[0] - a) < 0.05f && fabsf(g.state.angle[2] - b) < 0.05f, "side %d: %.1f and %.1f shown as %.2f and %.2f", q, a, b, g.state.angle[0], g.state.angle[2]);
    CHECK(g.imu.level() == (a == 0), "level is wrong at %.1f", a);
    float x, y; g.bubble(x, y);
    // it has to go to the side that is up, along the tube
    const float up = -(x * sinf(t) + y * cosf(t));
    CHECK(a == 0 ? fabsf(x) + fabsf(y) < 0.2f : up > 0.05f, "side %d at %.1f: bubble at %.2f %.2f", q, a, x, y);
  }
  // lying flat, face up and face down
  for (int face = -1; face <= 1; face += 2) for (float a = 0; a <= 40; a += 4) for (float dir = 0; dir < 360; dir += 30) {
    Rig g; const float s = sinf(a * RAD), dx = cosf(dir * RAD), dy = sinf(dir * RAD);
    g.hold(at(s * dx, s * dy, face * cosf(a * RAD)));
    CHECK(g.state.flat && fabsf(g.state.angle[0] - a) < 0.05f, "flat %.1f shown as %.2f", a, g.state.angle[0]);
    float x, y; g.bubble(x, y);
    CHECK(a == 0 ? fabsf(x) + fabsf(y) < 0.2f : x * dx + y * dy < -0.3f && fabsf(x * dy - y * dx) < 0.4f, "flat %.1f towards %.0f: bubble at %.2f %.2f", a, dir, x, y);
  }
  // one degree can be seen
  { Rig g; float x, y; g.hold(at(sinf(RAD), cosf(RAD), 0)); g.bubble(x, y); CHECK(x < -0.5f, "one degree moves the bubble by %.2f", x); }
  // turned with the rates of the gyroscope: clockwise is clockwise for both
  { const auto t = tiltmotion::turningOnPanel(0, 0, 1, 0, false); Rig g; Reading r = at(sinf(0.1f), cosf(0.1f), 0); g.hold(r); CHECK(t.z > 0 && g.state.angle[0] > 0, "the signs of turn and angle differ"); }
  // the demo: the change of gravity is what its rates say
  for (int i = 0; i < 2390; i++) {
    const Reading a = Imu::demo(i * 10), b = Imu::demo(i * 10 + 10); const float *w = a.v + 3, *d = a.down;
    for (int n = 0; n < 3; n++) { const int m = (n + 1) % 3, k = (n + 2) % 3; const float want = d[n] - (w[m] * d[k] - w[k] * d[m]) * RAD * 0.01f; CHECK(fabsf(want - b.down[n]) < 2e-3f, "demo at %d ms axis %d: %.4f, %.4f", i * 10, n, want, b.down[n]); }
  }

  // numbers
  const std::map<float, const char *> two = { { 0, "0.00" }, { -0.004f, "0.00" }, { -0.006f, "-0.01" }, { 1, "1.00" }, { -3.999f, "-4.00" }, { 0.98f, "0.98" }, { -9.999f, "-10.0" } };
  const std::map<float, const char *> one = { { 0, "0.0" }, { -0.04f, "0.0" }, { 12.34f, "12.3" }, { -99.94f, "-99.9" }, { -99.96f, "-100" }, { 1024, "1024" }, { -1024, "-1024" } };
  char t[12];
  for (auto &n : two) { Imu::format(t, n.first, 2); CHECK(!strcmp(t, n.second), "%f is %s", n.first, t); }
  for (auto &n : one) { Imu::format(t, n.first, 1); CHECK(!strcmp(t, n.second), "%f is %s", n.first, t); }
  for (int i = 0; i < 200000; i++) { const float v = rf(-1100, 1100) * (i & 1 ? 1 : 0.02f); Imu::format(t, v, 1 + (i >> 1 & 1)); CHECK(strlen(t) <= 5 && fabs(atof(t) - v) <= 0.501, "%f is %s", v, t); }
  // each number is the mean, the peak stays for a while and goes
  { Rig g; for (int i = 0; i < 400; i++, g.now += 5) { Reading r = at(0, 1, 0); for (int n = 0; n < 6; n++) r.v[n] = (n + 1) * 0.1f + (i & 1 ? 0.05f : -0.05f); g.imu.feed(r, g.p, g.now); }
    for (int n = 0; n < 6; n++) CHECK(fabsf(g.state.number[n] - (n + 1) * 0.1f) < 0.003f, "number %d is %.3f", n, g.state.number[n]);
    Reading r = at(0, 1, 0); r.v[3] = -200; g.hold(r, 23); r.v[3] = 0; g.hold(r, 1000); CHECK(g.state.peak[3] == -200, "peak forgotten"); g.hold(r, 1000); CHECK(g.state.peak[3] == 0, "peak stays"); }

  // any size, any input, also a sensor that comes and goes
  const float evil[] = { NAN, INFINITY, -INFINITY, 1e30f, -1e30f, 0, 4, -4, 1024, -1024 };
  const int sizes[][2] = { {1,1}, {2,2}, {3,8}, {8,8}, {16,16}, {32,32}, {64,32}, {32,64}, {63,64}, {64,63}, {64,64}, {128,32}, {128,64}, {128,128}, {255,255} };
  for (auto &z : sizes) {
    Rig g;
    for (int i = 0; i < 300; i++) {
      Reading r; for (float &v : r.v) v = i & 1 ? evil[rand() % 10] : rf(-1100, 1100); for (float &v : r.down) v = i & 2 ? evil[rand() % 10] : rf(-1, 1);
      r.there = rand() % 8; r.zeroed = rand() & 1;
      g.p.accRange = rf(0.1f, 4); g.p.gyroRange = rf(20, 1024); g.now += rand() % 4 ? 23 : rand();
      g.imu.feed(r, g.p, g.now); g.draw(z[0], z[1]);
      for (float v : g.state.angle) CHECK(v >= -90.1f && v <= 90.1f, "angle %f", v);
    }
  }
  // the columns do not run into each other: with the longest numbers a free column stays before the bars
  { Rig g; Reading r = at(0, 1, 0); for (int i = 0; i < 6; i++) r.v[i] = i < 3 ? -3.88f : -1024; g.hold(r); auto o = g.draw(64, 64);
    for (int y = 21; y < 64; y++) for (int x : { 7, 28, 29, 30 }) CHECK(!o[y * 64 + x], "something at %d,%d", x, y);
    for (int x = 0; x < 64; x++) for (int y : { 19, 20, 21, 42, 43, 44 }) CHECK(!o[y * 64 + x], "something at %d,%d", x, y); }
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
