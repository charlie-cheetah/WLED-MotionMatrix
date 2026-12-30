// Renders a preview of Tilt Breakout as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, seed, seconds to leave out, 1 = arcade, level. It plays by itself (Demo).
#include "../breakout_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltbreakout;
int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), frames = arg(3, 20) * 25, skip = arg(5, 0) * 25, level = arg(7, 1);
  const bool arcade = arg(6, 1) > 0;
  std::vector<uint32_t> mem(Breakout::stateSize(W, H) / 4 + 1), row(W);
  Colors c;
  c.paddle = 0xD0E0FF; c.ball = 0xFFFFFF;
  for (int i = 0; i < skip + frames; i++) {
    Breakout g; Params p;
    p.arcade = arcade;
    g.attach((uint8_t *)mem.data(), W, H, 6, 0, uint32_t(arg(4, 3)));
    if (i == 1 && level > 1) { g.hd->level = level - 1; g.hd->phase = WON; g.hd->clock = 9; }
    for (int k = 0; k < 2; k++) { p.dt = 0.02f; g.autopilot(p); g.step(p); }
    if (i < skip) continue;
    for (int k = 0; k < MAX_ROWS; k++) c.row[k] = Breakout::defaultColor(k, g.rowsOfBricks(), arcade);
    for (int y = 0; y < H; y++) { g.line(y, row.data(), c); for (uint32_t q : row) { putchar(q >> 16); putchar(q >> 8 & 255); putchar(q & 255); } }
  }
}
