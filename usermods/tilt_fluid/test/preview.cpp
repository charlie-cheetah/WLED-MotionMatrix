// Renders a preview of the effect as raw RGB frames on stdout (64x64, 25 fps), see make_preview.py
#define FLUID_HOT
#include "../fluid_core.h"
#include <cstdio>
#include <vector>
using namespace tiltfluid;
int main() {
  const int W = 64, H = 64;
  auto z = Fluid::sizesFor(W, H, 0.6f);
  std::vector<uint8_t> a(z.state), b(z.grid), c(z.ink);
  Fluid f;
  f.attach(a.data(), b.data(), c.data(), W, H, 0.6f, 7);
  f.fillBottom(f.countForFill(0.37f));
  static const int k[5][3] = { {0, 45, 190}, {0, 80, 255}, {0, 150, 255}, {70, 215, 255}, {200, 250, 255} };   // as waterColor()
  float ang = 0;
  for (int i = 0; i < 225; i++) {
    const float t = i * 0.04f;
    float want = t < 1 ? 0 : t < 2.4f ? 0.9f : t < 3.8f ? -0.9f : t < 5.6f ? 3.14159f : t < 7.4f ? 6.28318f : 6.28318f;
    ang += (want - ang) * 0.12f;
    for (int s = 0; s < 2; s++) f.step({ 0.02f, 200 * sinf(ang), 200 * cosf(ang), 0.975f, 0.15f, 1.44f, 15 });
    f.render(255.0f / 110.0f);
    for (int p = 0; p < W * H; p++) {
      auto px = f.pixel(p);
      const int q = px.speed >> 6, r = (px.speed & 63) * 4;
      for (int n = 0; n < 3; n++) {
        int v = (k[q][n] * (256 - r) + k[q + 1][n] * r) >> 8;
        v += (255 - v) * px.foam / 255;
        putchar(v * px.level / 255);
      }
    }
  }
}
