// Checks of what the motion sensor tells the effects: the rates of the gyroscope and the gravity of the accelerometer have to
// describe the same movement, however the board is mounted and the segment is flipped, and the gyroscope finds its zero.
#include "../motion_core.h"
#include <cstdio>
#include <cstdlib>
using namespace tiltmotion;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }

int main() {
  // A body that turns with the rates w sees a direction that is fixed in the room move by -w x g
  auto turned = [](const double w[3], const double g[3], double dt, double out[3]) {
    out[0] = g[0] - (w[1] * g[2] - w[2] * g[1]) * dt; out[1] = g[1] - (w[2] * g[0] - w[0] * g[2]) * dt; out[2] = g[2] - (w[0] * g[1] - w[1] * g[0]) * dt;
  };
  for (int k = 0; k < 20000; k++) {
    const uint8_t turns = k & 3; const bool mirror = k & 4, swap = k & 8, revX = k & 16, revY = k & 32;
    double w[3], acc[3], later[3]; const double dt = 1e-3;
    for (int i = 0; i < 3; i++) { w[i] = rf(-5, 5); acc[i] = rf(-1, 1); }
    turned(w, acc, dt, later);
    float g[2][3];
    for (int n = 0; n < 2; n++) {
      const double *a = n ? later : acc;
      toPanel(a[0], a[1], turns, mirror, g[n][0], g[n][1]); g[n][2] = intoPanel(a[2], mirror);
      if (swap) { const float t = g[n][0]; g[n][0] = g[n][1]; g[n][1] = t; }
      if (revX) g[n][0] = -g[n][0];
      if (revY) g[n][1] = -g[n][1];
    }
    Turning t = turningOnPanel(w[0], w[1], w[2], turns, mirror);
    if (swap) t.transpose();
    if (revX) t.flipX();
    if (revY) t.flipY();
    const double pw[3] = { t.x, t.y, t.z }, pg[3] = { g[0][0], g[0][1], g[0][2] }; double want[3];
    turned(pw, pg, dt, want);
    for (int i = 0; i < 3; i++) CHECK(fabs(want[i] - g[1][i]) < 2e-5, "turns %d mirror %d flips %d%d%d axis %d: gravity goes to %.5f, the gyroscope says %.5f", turns, mirror, swap, revX, revY, i, g[1][i], want[i]);
  }
  // by the axes printed on the board: chip +Z points into the panel, so turning about it is clockwise for the viewer
  CHECK(turningOnPanel(0, 0, 1, 0, false).z == 1, "clockwise is wrong");
  CHECK(turningOnPanel(0, 1, 0, 0, false).x == 1 && turningOnPanel(1, 0, 0, 0, false).y == -1, "tipping is wrong");

  // the zero: up to 10 degrees per second off, noise, polled every 8 ms, also when the clock starts over
  for (int k = 0; k < 400; k++) {
    Gyro s; float off[3], acc[3] = { rf(-1, 1), rf(-1, 1), rf(-1, 1) }; for (float &o : off) o = rf(-10, 10);
    uint32_t now = k & 1 ? 0xFFFFFF00u : 5000; bool first = true;
    auto go = [&](float secs, float turn, float shake) {
      for (int i = 0; i < secs * 125; i++, now += 8) {
        const float r[3] = { off[0] + rf(-0.4f, 0.4f) + shake * rf(-9, 9), off[1] + rf(-0.4f, 0.4f) + shake * rf(-9, 9), off[2] + turn + rf(-0.4f, 0.4f) + shake * rf(-9, 9) };
        const float a[3] = { acc[0] + rf(-0.006f, 0.006f), acc[1] + rf(-0.006f, 0.006f), acc[2] + rf(-0.006f, 0.006f) };
        s.feed(r, a, now, first); first = false;
      }
    };
    const float none[3] = { 0, 0, 0 };
    for (int i = 0; i < 200; i++, now += 8) s.feed(none, acc, now, i == 0);
    CHECK(!s.ready() && s.z == 0, "takes a gyroscope that has not started for one that stands still");
    go(3, 0, 1); CHECK(!s.ready() && s.x == 0 && s.y == 0 && s.z == 0, "finds a zero while it is moved");
    go(1, 0, 0); CHECK(s.ready(), "no zero after a second at rest");
    go(0.5f, 0, 0); CHECK(fabsf(s.x) + fabsf(s.y) + fabsf(s.z) < 0.03f, "%.3f %.3f %.3f rad/s at rest", s.x, s.y, s.z);
    go(0.3f, 200, 0); CHECK(fabsf(s.z - 200 / 57.29578f) < 0.02f, "200 degrees per second read as %.1f", s.z * 57.3f);
    go(3, 8, 0); CHECK(fabsf(s.z - 8 / 57.29578f) < 0.02f, "a slow turn is taken for the zero after 3 seconds");
    go(1.5f, 0, 0); CHECK(fabsf(s.z) < 0.02f, "%.3f rad/s after a turn", s.z);
    go(10, 60, 0); CHECK(fabsf(s.z - 60 / 57.29578f) < 0.02f, "a steady turn is taken for the zero");
    // it warms up
    for (int i = 0; i < 60; i++) { off[2] += 0.1f; go(1, 0, 0); }
    CHECK(fabsf(s.z) < 0.02f, "%.3f rad/s after it got warm", s.z);
    // while no effect needs it, it is only looked at twice a second
    Gyro q; const float r[3] = { off[0], off[1], off[2] - 6 }; for (int i = 0; i < 40; i++, now += 500) q.feed(r, acc, now, true);
    CHECK(q.ready() && fabsf(q.x) + fabsf(q.y) + fabsf(q.z) < 0.001f, "no zero after 20 seconds of looking twice a second");
    s.reset(); CHECK(!s.ready() && s.z == 0, "still knows its zero after a reset");
  }
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
