// Renders a preview of the jelly as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, size 0..1, softness 0..1, wobble 0..1, seconds, what happens:
//   0 = the panel is tilted, turned on its side, turned back and shaken; 1 = upright and poked every 3 seconds; 2 = lies flat and is nudged; 3 = lies flat and is turned like a plate
#include "../gello_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltgello;

static void rainbow(uint8_t hue, float &r, float &g, float &b) {   // as sketchColor()
  const float h = hue / 256.0f * 6.0f, f = h - int(h);
  const float t[6][3] = { {1, f, 0}, {1 - f, 1, 0}, {0, 1, f}, {0, 1 - f, 1}, {f, 0, 1}, {1, 0, 1 - f} };
  r = t[int(h)][0]; g = t[int(h)][1]; b = t[int(h)][2];
}

int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), kind = arg(7, 0);
  const float secs = arg(6, 16);
  std::vector<uint32_t> a(Gello::stateSize() / 4), b(Gello::workSize(W, H) / 4);
  auto ease = [](float t, float from, float to) { t = (t - from) / (to - from); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); };
  float x = 0, y = 1, before = 0;
  for (int i = 0; i < secs * 25; i++) {
    const float t = i * 0.04f;
    Gello j;
    Params p;
    p.radius = Gello::radiusFor(W, H, arg(3, 0.5f));
    p.soft = arg(4, 0.5f); p.wobble = arg(5, 0.65f);
    p.force = 500.0f * (W > H ? W : H) / 64.0f;
    j.attach((uint8_t *)a.data(), (uint8_t *)b.data(), W, H, p.radius, 7);
    float gx = 0, gy = 1, gz = 0, wz = 0;
    if (kind == 0) {
      const float ang = 0.35f * ease(t, 3, 3.4f) - 0.35f * ease(t, 5, 5.4f) + 1.571f * ease(t, 7, 7.6f) - 1.571f * ease(t, 10, 10.6f);
      gx = sinf(ang); gy = cosf(ang);
      wz = (ang - before) / 0.04f; before = ang;
      if (t > 13 && t < 13.8f) { gx += 1.6f * sinf((t - 13) * 6.283f * 3.75f); gy += 0.8f * sinf((t - 13) * 6.283f * 2.5f); }
    } else if (kind == 1) {
      if (i && i % 75 == 0) j.poke();
    } else if (kind == 3) {
      gx = t < 0.3f ? 0.4f : 0; gy = 0; gz = 1;
      const float ang = 1.571f * ease(t, 1.5f, 2.0f) - 1.571f * ease(t, 4, 4.5f) + 6.283f * ease(t, 6.5f, 8);
      wz = (ang - before) / 0.04f; before = ang;
    } else {
      gy = 0; gz = 1;
      if (fmodf(t, 3) > 2 && fmodf(t, 3) < 2.2f) gx = 0.25f * sinf((fmodf(t, 3) - 2) * 31.4f);
      if (fmodf(t, 6) > 0.5f && fmodf(t, 6) < 0.7f) gz += 0.5f * sinf((fmodf(t, 6) - 0.5f) * 31.4f);
    }
    x += (gx - x) * 0.85f; y += (gy - y) * 0.85f;   // the sensor smooths
    p.dt = 0.02f; p.gx = x; p.gy = y; p.gz = gz; p.wz = wz;
    for (int k = 0; k < 2; k++) j.step(p);
    j.render();
    for (int k = 0; k < W * H; k++) {
      const Gello::Pixel q = j.pixel[k];
      float c[3];
      rainbow(q.hue, c[0], c[1], c[2]);
      for (float v : c) { v *= q.light / 255.0f; v += (1 - v) * q.shine / 255.0f; putchar(int(v * q.cover)); }
    }
  }
}
