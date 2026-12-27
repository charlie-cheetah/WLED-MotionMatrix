// Renders a preview of the window as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, depth, tiles, tunnel (0 room, 1 tunnel, 2 = one after the other)
// The panel lies flat and is tilted in a circle, as gravity would show it.
#include "../window_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltwindow;
int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), mode = arg(6, 2);
  const float secs = arg(3, 16);
  std::vector<uint32_t> state(Window::stateSize(W, H) / 4 + 1);
  uint32_t lut[256];
  for (int i = 0; i < 256; i++) {   // rainbow, as sketchColor()
    lut[i] = 0;
    for (int n = 0; n < 3; n++) {
      float h = fmodf(i / 256.0f * 6 + (n == 0 ? 0 : n == 1 ? 4 : 2), 6), c = fabsf(h - 3) - 1;
      lut[i] = lut[i] << 8 | uint32_t(255 * (c < 0 ? 0 : c > 1 ? 1 : c));
    }
  }
  const Look look = Window::defaultLook();
  for (int i = 0; i < secs * 25; i++) {
    const float t = i / 25.0f, a = t * 6.2832f / 4;
    Window s;
    s.attach((uint8_t *)state.data(), W, H, 0, 0, 7);
    Params p;
    p.dt = 0.04f; p.depth = arg(4, 1.5f); p.tiles = arg(5, 4); p.sway = 0;
    p.tunnel = mode == 2 ? t >= secs / 2 : mode == 1;
    p.gx = 0.40f * sinf(a); p.gy = 0.30f * sinf(a * 0.5f);
    p.gz = sqrtf(1 - p.gx * p.gx - p.gy * p.gy);
    s.step(p);
    if (p.tunnel) s.paintTunnel(lut);
    for (int y = 0; y < H; y++) {
      const uint32_t *row = p.tunnel ? s.tunnelRow(y) : s.roomRow(y, look);
      for (int x = 0; x < W; x++) for (int n = 16; n >= 0; n -= 8) putchar(row[x] >> n & 255);
    }
  }
}
