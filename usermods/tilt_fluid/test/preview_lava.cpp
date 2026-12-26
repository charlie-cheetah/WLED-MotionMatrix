// Renders a preview of the lava lamp as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, blobs, size 0..1, softness 0..1, seconds, turn (1 = turn the panel over in between)
#include "../lava_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltlava;
int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), secs = arg(6, 24);
  const float soft = arg(5, 0.2f);
  std::vector<uint32_t> a(Lava::stateSize(W) / 4 + 1);
  static const float stops[5][3] = { {130, 0, 20}, {225, 20, 0}, {255, 85, 0}, {255, 150, 15}, {255, 225, 110} };   // as lavaColor()
  for (int i = 0; i < secs * 25; i++) {
    const float t = i * 0.04f, ang = arg(7, 0) > 0 && t > secs * 0.5f ? 3.14159f : 0.0f;
    Lava l;
    l.attach((uint8_t *)a.data(), W, H, 11);
    for (int k = 0; k < 2; k++) l.step({ 0.02f, sinf(ang), cosf(ang), 0.0f, unsigned(arg(3, 8)), arg(4, 0.15f) });
    float edge = (0.95f + 4.0f * soft) / l.hd->radius;
    if (edge > 0.68f) edge = 0.68f;
    for (int y = 0; y < H; y++) {
      l.row(y);
      for (int x = 0; x < W; x++) {
        const float f = l.field[x], up = l.heightAt(x + 0.5f, y + 0.5f), lit = 0.35f + 0.65f * (1 - up) * (1 - up);
        float level = (f - EDGE) / edge + 0.5f, c[3] = { 70 * lit * 0.8f, 0, 120 * lit * 0.8f };
        level = level < 0 ? 0 : level > 1 ? 1 : level;
        if (level > 0) {
          float deep = (f - EDGE) * 1.3f; deep = deep < 0 ? 0 : deep > 1 ? 1 : deep;
          const float hot = (l.heat[x] / f - 0.15f) / 0.7f;
          const float at = (0.8f * (hot < 0 ? 0 : hot > 1 ? 1 : hot) + 0.2f * deep) * 3.999f;
          const int k = int(at);
          for (int n = 0; n < 3; n++) c[n] += ((stops[k][n] + (stops[k + 1][n] - stops[k][n]) * (at - k)) * (0.65f + 0.35f * deep) - c[n]) * level;
        }
        for (int n = 0; n < 3; n++) putchar(int(c[n]));
      }
    }
  }
}
