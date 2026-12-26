// Renders a preview of the sand effect as raw RGB frames on stdout (64x64, 25 fps), see make_preview.py
// Arguments: grip 0..1, layers, sort 0/1
#include "../sand_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltsand;
int main(int argc, char **argv) {
  const int W = 64, H = 64;
  const float grip = argc > 1 ? atof(argv[1]) : 0.5f;
  const int layers = argc > 2 ? atoi(argv[2]) : 8;
  const bool sort = argc > 3 && atoi(argv[3]);
  std::vector<uint32_t> a(Sand::stateSize(W, H, 0.6f) / 4 + 1), b(Sand::workSize(W, H, 0.6f) / 4 + 1);
  static const int stops[6][3] = { {20, 60, 110}, {0, 130, 130}, {240, 200, 120}, {235, 130, 30}, {190, 45, 20}, {90, 15, 40} };   // as sandColor()
  float ang = 0;
  for (int i = 0; i < 600; i++) {
    const float t = i * 0.04f;
    const float want = t < 8 ? 0 : t < 10 ? 0.8f : t < 12 ? -0.8f : t < 15 ? 3.14159f : 6.28318f;
    ang += (want - ang) * 0.10f;
    Sand s;
    s.attach((uint8_t *)a.data(), (uint8_t *)b.data(), W, H, 0.6f, 7);
    s.adjustCount(W * H * 0.35f, 0.04f);
    for (int k = 0; k < 2; k++) s.step({ 0.02f, sinf(ang), cosf(ang), 250.0f, grip, (t > 17.6f && t < 18.0f) ? 1.0f : 0.0f, sort });
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      const int g = s.grainAt(x, y);
      if (g < 0) { for (int n = 0; n < 3; n++) putchar(0); continue; }
      const int c = layers > 1 ? (s.colorOf(g) * layers >> 8) * 255 / (layers - 1) : 0;
      const int q = c * 5 >> 8, r = (c * 5) & 255;
      for (int n = 0; n < 3; n++) putchar(((stops[q][n] * (256 - r) + stops[q + 1][n] * r) >> 8) * Sand::shadeOf(g) / 255);
    }
  }
}
