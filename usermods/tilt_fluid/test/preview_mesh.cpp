// Renders a preview of the elastic mesh as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, show (0 = nobody touches it, 1 = tilted, pushed, tapped, twisted, laid flat, 2 = demo), knots, softness, swing, line width
#include "../mesh_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltmesh;

// As synthColor() in tilt_fluid.cpp
static uint32_t shade(int i) {
  static const int stops[5][3] = { {0, 240, 255}, {40, 100, 255}, {150, 30, 255}, {255, 0, 170}, {255, 100, 40} };
  const int k = i >> 6, f = (i & 63) * 4;
  uint32_t c = 0;
  for (int j = 0; j < 3; j++) c = c << 8 | uint32_t(stops[k][j] + (stops[k + 1][j] - stops[k][j]) * f / 256);
  return c;
}

int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), show = arg(4, 1), frames = arg(3, 20) * 25;
  std::vector<uint32_t> state(Mesh::stateSize(W, H) / 4 + 1);
  std::vector<uint8_t> pic(Mesh::pictureSize(W, H));
  uint32_t lut[256];
  for (int i = 0; i < 256; i++) lut[i] = shade(i);
  for (int i = 0; i < frames * 2; i++) {
    const float t = i / 50.0f;
    Params p;
    p.dt = 0.02f; p.colors = lut; p.soft = arg(6, 0.5f); p.swing = arg(7, 0.5f); p.line = arg(8, 0.08f);
    Mesh m;
    m.attach((uint8_t *)state.data(), W, H, arg(5, 8), 0, 7);
    if (show == 1) {
      auto once = [&](float when) { return t >= when && t < when + 0.02f; };
      auto during = [&](float a, float b) { return t >= a && t < b ? sinf((t - a) / (b - a) * 6.2832f) : 0.0f; };
      p.pushX = 1.6f * during(1.5f, 1.8f); p.pushY = 1.6f * during(3.2f, 3.5f);
      if (once(5))    { p.tap = 1; }
      if (once(7))    { p.tap = 1; p.tapX = -0.8f; p.tapY = 0.7f; }
      if (once(8.6f)) { p.tap = 1.2f; p.tapX = 0.8f; p.tapY = -0.2f; }
      p.turnZ = 5 * during(10.5f, 11.3f); p.turnY = 5 * during(12.5f, 13.1f); p.turnX = 5 * during(14, 14.6f);
      const float flat = t < 15.5f ? 0 : t < 16.5f ? (t - 15.5f) * 1.5708f : t < 18.5f ? 1.5708f : t < 19.5f ? (19.5f - t) * 1.5708f : 0;
      p.gy = cosf(flat); p.gz = sinf(flat);
      if (once(17.3f)) { p.tap = 1; p.tapX = 0.3f; p.tapY = 0.3f; }
    }
    if (show == 2) m.autopilot(p);
    m.step(p);
    if (i & 1) { m.render(p, pic.data()); fwrite(pic.data(), 1, pic.size(), stdout); }
  }
}
