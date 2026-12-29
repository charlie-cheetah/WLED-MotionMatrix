// Renders a preview of the holographic foil as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, pattern (0-4, -1 = one after the other), bands, glitter, silver
// The panel stands upright and is turned to the left and right and tilted back and forth, as a card in the hand.
#include "../holo_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltholo;
int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), pattern = arg(4, -1);
  const float secs = arg(3, 20);
  std::vector<uint32_t> state(Holo::stateSize(W, H) / 4 + 1);
  uint32_t lut[256];
  for (int i = 0; i < 256; i++) {   // rainbow, as sketchColor()
    lut[i] = 0;
    for (int n = 0; n < 3; n++) {
      float h = fmodf(i / 256.0f * 6 + (n == 0 ? 0 : n == 1 ? 4 : 2), 6), c = fabsf(h - 3) - 1;
      lut[i] = lut[i] << 8 | uint32_t(255 * (c < 0 ? 0 : c > 1 ? 1 : c));
    }
  }
  if (arg(7, 1)) Holo::silver(lut);
  const int frames = secs * 25;
  for (int i = 0; i < frames; i++) {
    const float t = i / 25.0f, back = 0.20f * sinf(t * 1.1f);
    Holo s;
    s.attach((uint8_t *)state.data(), W, H, pattern < 0 ? i * PATTERNS / frames : pattern, 0, 7);
    Params p;
    p.dt = 0.04f; p.bands = arg(5, 1.8f); p.glitter = arg(6, 0.4f);
    p.gy = cosf(back); p.gz = sinf(back);
    p.wy = 0.55f * cosf(t * 1.6f);
    s.step(p);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const uint32_t c = s.pixel(x, y, lut); for (int n = 16; n >= 0; n -= 8) putchar(c >> n & 255); }
  }
}
