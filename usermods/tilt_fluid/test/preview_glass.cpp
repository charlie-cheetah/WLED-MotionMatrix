// Renders a preview of the hourglass as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds of the glass, amount 0..1, grip 0..1, layers, length in seconds, pull down in g
#include "../glass_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltglass;
int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), layers = arg(6, 8), secs = arg(7, 24);
  std::vector<uint32_t> a(Glass::stateSize(W, H) / 4 + 1), b(Glass::workSize(W, H) / 4 + 1);
  static const float stops[6][3] = { {20, 60, 110}, {0, 130, 130}, {240, 200, 120}, {235, 130, 30}, {190, 45, 20}, {90, 15, 40} };   // as sandColor()
  for (int i = 0; i < secs * 25; i++) {
    Glass g;
    g.attach((uint8_t *)a.data(), (uint8_t *)b.data(), W, H, 5);
    g.prepare();
    for (int k = 0; k < 2; k++) g.step({ 0.02f, 0, arg(8, 1), 0, 250.0f * H / 64, arg(3, 10), arg(4, 0.6f), arg(5, 0.5f), true, true });
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      int gx, gy;
      float c[3] = { 0, 0, 0 };
      const Part part = g.look(x, y, gx, gy) ? g.partAt(gx, gy) : AIR;
      const int grain = part == INSIDE ? g.sand.grainAt(gx, gy) : -1;
      const bool drip = part == INSIDE && grain < 0 && g.dripAt(gx, gy);
      const int color = grain >= 0 ? g.sand.colorOf(grain) : drip ? g.dripColor(gy) : g.hd->lastColor;
      if (part == WOOD) { c[0] = 130; c[1] = 60; c[2] = 15; }
      if (part == GLASS) { c[0] = 45; c[1] = 75; c[2] = 105; }
      if (grain >= 0 || drip || (part == NECK && (g.hd->flowing > 0 || g.hd->dripFrom != g.hd->dripTo))) {
        const float at = layers > 1 ? (color * layers >> 8) / float(layers - 1) * 4.999f : 2.5f;
        const int k = int(at);
        const float shade = grain >= 0 ? tiltsand::Sand::shadeOf(grain) / 255.0f : drip ? 0.5f : 1.0f;
        for (int n = 0; n < 3; n++) c[n] = (stops[k][n] + (stops[k + 1][n] - stops[k][n]) * (at - k)) * shade;
      }
      for (int n = 0; n < 3; n++) putchar(int(c[n]));
    }
  }
}
