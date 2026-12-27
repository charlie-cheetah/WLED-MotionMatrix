// Renders a preview of the drawing board as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, line width in tenths of a pixel, color change. The board is shaken when a figure is done.
#include "../sketch_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltsketch;
int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), secs = arg(3, 24);
  std::vector<uint32_t> a(Sketch::stateSize(W, H) / 4 + 1);
  for (int i = 0; i < secs * 25; i++) {
    Sketch s;
    s.attach((uint8_t *)a.data(), W, H, arg(4, 25), 0, 7);
    Params p;
    p.demo = true; p.change = arg(5, 0.4f); p.dt = 0.02f;
    for (int k = 0; k < 2; k++) s.step(p);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      uint8_t place;
      const float line = s.lineAt(x, y, place) / 255.0f, rim = 1 - s.ballAt(x, y, 1.0f) / 255.0f, ball = s.ballAt(x, y) / 255.0f;
      for (int n = 0; n < 3; n++) {   // rainbow, as sketchColor()
        float h = fmodf(place / 256.0f * 6 + (n == 0 ? 0 : n == 1 ? 4 : 2), 6);
        float c = fabsf(h - 3) - 1; c = c < 0 ? 0 : c > 1 ? 1 : c;
        putchar(int(255 * ((c * line) * rim * (1 - ball) + ball)));
      }
    }
  }
}
