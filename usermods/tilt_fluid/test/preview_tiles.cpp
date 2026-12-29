// Renders a preview of the game 2048 as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, seed, seconds to leave out, 1 = until the end of the game. It plays by itself (Demo).
#include "../tiles_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tilttiles;
int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), skip = arg(5, 0) * 25;
  const bool end = arg(6, 0) > 0;
  int frames = arg(3, 20) * 25;
  std::vector<uint32_t> mem(Tiles::stateSize(W, H) / 4 + 1);
  Colors c;
  for (int i = 0; i <= HIGHEST; i++) c.tile[i] = Tiles::defaultColor(i);
  for (int i = 0; frames > 0; i++) {
    Tiles g; Params p;
    g.attach((uint8_t *)mem.data(), W, H, 0, 0, uint32_t(arg(4, 3)));
    for (int k = 0; k < 2; k++) {
      p.dt = 0.02f; g.autopilot(p);
      g.step(p);
    }
    if (i < skip || (end && !g.hd->falls)) continue;
    frames--;
    g.prepare();
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const uint32_t q = g.pixel(x, y, c); putchar(q >> 16); putchar(q >> 8 & 255); putchar(q & 255); }
  }
}
