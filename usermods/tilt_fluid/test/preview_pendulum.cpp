// Renders a preview of the double pendulum as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, show (0 = nobody touches it, 1 = pushed, then turned like a wheel, 2 = lying flat, turned like a plate, 3 = demo),
// trail, friction, glow, seed, speed (default 0.64, as the slider at 70)
#include "../pendulum_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltpendulum;

// Neon colours, as neonColor() in tilt_fluid.cpp
static uint32_t shade(int i) {
  static const int stops[5][3] = { {0, 255, 190}, {0, 130, 255}, {120, 30, 255}, {255, 0, 190}, {255, 70, 0} };
  if (i > 127) i = 255 - i;
  const int k = i >> 5, f = (i & 31) * 8, n = k + 1;
  uint32_t c = 0;
  for (int j = 0; j < 3; j++) c = c << 8 | uint32_t(stops[k][j] + (stops[n][j] - stops[k][j]) * f / 256);
  return c;
}

int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), show = arg(4, 1), frames = arg(3, 24) * 25;
  std::vector<uint32_t> state(sizeof(Pendulum::Header) / 4 + 1);
  std::vector<uint16_t> pic(Pendulum::pictureSize(W, H) / 2 + 1);
  uint32_t lut[256];
  for (int i = 0; i < 256; i++) lut[i] = shade(i);
  float was = 0;
  for (int i = 0; i < frames; i++) {
    const float t = i / 25.0f;
    float a = 0;   // the panel is turned by a, clockwise
    if (show == 1 && t > 14) a = t < 18 ? 0.8f * sinf((t - 14) * 6.2832f / 2) : 0;
    if (show == 2) a = 1.2f * sinf(t * 6.2832f / 4);
    Params p;
    p.speed = arg(9, 0.6375f);
    p.dt = 0.02f * p.speed;   // two steps per picture, about as many as on the panel
    p.gx = show == 2 ? 0.05f : sinf(a); p.gy = show == 2 ? 0 : cosf(a);
    p.turn = (a - was) * 25; was = a;
    if (show == 1 && t > 6 && t < 11) p.pushX = fmodf(t, 1.1f) < 0.18f ? 0.9f : 0;
    p.trail = arg(5, 0.6f); p.rub = arg(6, 0.3f); p.glow = arg(7, 0); p.colors = lut;
    Pendulum m;
    m.attach((uint8_t *)state.data(), W, H, 0, 0, uint32_t(arg(8, 7)));
    if (show == 3) m.autopilot(p);
    m.step(p); m.step(p); m.render(p, (uint8_t *)pic.data());
    if (argc > 10) fprintf(stderr, "%.2f %.3f %d\n", t, m.hd->energy, m.hd->count);
    fwrite(pic.data(), 1, size_t(W) * H * 3, stdout);
  }
}
