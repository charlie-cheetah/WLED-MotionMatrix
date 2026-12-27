// Renders a preview of the ink as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, ink 0..1, swirl 0..1, fade in seconds, what happens:
//   0 = upright, tilted to both sides, laid on its side, turned back and shaken; 1 = stands still; 2 = lies flat and is turned like a plate
#include "../ink_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltink;

static uint32_t rainbow(int hue) {   // as sketchColor()
  const float h = hue / 256.0f * 6.0f, f = h - int(h);
  const float t[6][3] = { {1, f, 0}, {1 - f, 1, 0}, {0, 1, f}, {0, 1 - f, 1}, {f, 0, 1}, {1, 0, 1 - f} };
  const float *c = t[int(h)];
  return uint32_t(c[0] * 255) << 16 | uint32_t(c[1] * 255) << 8 | uint32_t(c[2] * 255);
}

int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), kind = arg(7, 0);
  const float secs = arg(3, 20);
  std::vector<uint32_t> a(Ink::stateSize(W, H) / 4 + 1), b(Ink::waterSize(W, H) / 4), c(Ink::linesSize(W) / 4 + 1);
  uint32_t lut[256];
  for (int i = 0; i < 256; i++) lut[i] = rainbow(i);
  auto ease = [](float t, float from, float to) { t = (t - from) / (to - from); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); };
  float before = 0;
  for (int i = 0; i < secs * 50; i++) {
    const float t = i * 0.02f;
    Ink ink;
    Params p;
    p.dt = p.real = 0.02f;
    p.ink = arg(4, 0.5f); p.swirl = arg(5, 0.6f); p.fade = arg(6, 8); p.colors = lut; p.feels = true;
    p.force = 170.0f * (W > H ? W : H) / 64.0f;
    ink.attach((uint8_t *)a.data(), (uint8_t *)b.data(), (uint8_t *)c.data(), W, H, 7);
    float ang = 0;   // of the panel, clockwise
    if (kind == 0) {
      ang = 0.6f * ease(t, 5, 5.6f) - 1.2f * ease(t, 8, 8.8f) + 0.6f * ease(t, 11, 11.5f) + 1.571f * ease(t, 13, 13.7f) - 1.571f * ease(t, 17, 17.7f);
      if (t > 20 && t < 20.4f) p.jolt = 0.8f;
    } else if (kind == 2) ang = 1.571f * ease(t, 4, 4.6f) - 1.571f * ease(t, 9, 9.6f) + 6.283f * ease(t, 13, 14.5f);
    p.gx = kind == 2 ? 0 : sinf(ang); p.gy = kind == 2 ? 0 : cosf(ang);
    p.turn = (ang - before) / 0.02f; before = ang;
    ink.step(p);
    if (i & 1) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const Ink::Pixel q = ink.pixel(x, y); putchar(q.r); putchar(q.g); putchar(q.b); }
  }
}
