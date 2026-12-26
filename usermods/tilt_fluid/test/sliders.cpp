// Random slider changes while the panel is being turned, the way tilt_fluid.cpp drives the solver.
// Build with ASan and UBSan. Argument: seed.
#define FLUID_HOT
#include "../fluid_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltfluid;
int main(int argc, char **argv) {
  srand(argc > 1 ? atoi(argv[1]) : 1);
  auto rnd = [](float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); };
  long steps = 0;
  for (int h : {32, 64}) {
    const int w = 64;
    const auto s = Fluid::sizesFor(w, h, 0.6f);
    // exact sizes, so that ASan sees every byte too far
    uint8_t *a = (uint8_t *)calloc(1, s.state), *b = (uint8_t *)malloc(s.grid), *c = (uint8_t *)malloc(s.ink);
    Fluid f;
    f.attach(a, b, c, w, h, 0.6f, 7);
    f.fillBottom(f.countForFill(0.37f));
    float angle = 0, spin = 0, ix = 150, sx = 128, c1 = 128, c2 = 40, c3 = 12;
    int two = 1;
    for (int frame = 0; frame < 12000; frame++) {
      if (frame % 60 == 0) {
        spin = rnd(-0.3f, 0.3f);
        auto pick = [&](float top) { const int k = rand() % 4; return k == 0 ? 0.0f : k == 1 ? top : rnd(0, top); };
        ix = pick(255); sx = pick(255); c1 = pick(255); c2 = pick(255); c3 = pick(31); two = 1 + rand() % 2;
      }
      angle += spin;
      Fluid g;   // rebuilt every frame, as in the effect
      if (g.attach(a, b, c, w, h, 0.6f, 7)) { puts("BAD state lost"); return 1; }
      const float shake = rand() % 40 ? 1.0f : 4.0f, gx = sinf(angle) * shake, gy = cosf(angle) * shake;
      g.adjustCount(g.countForFill(0.05f + 0.55f * ix / 255), gx, gy);
      const int n = sx > 160 ? 2 : two;
      const float force = 200.0f * (g.shape.nx + g.shape.ny) / 68.0f * c1 / 128, thick = c2 / 255;
      const float dt = rnd(0.004f, 0.04f) * (sx < 128 ? 0.2f + 0.8f * sx / 128 : 1 + (sx - 128) / 127);
      for (int i = 0; i < n; i++, steps++) g.step({dt / n, gx * force, gy * force, 0.99f - 0.6f * thick * thick, 6 * thick * thick, c3 * 0.12f, 15});
      g.render(255.0f / 110.0f);
      for (unsigned i = 0; i < g.hd->count; i++)
        if (!(g.px[i] >= 1 && g.px[i] <= g.shape.nx - 1 && g.py[i] >= 1 && g.py[i] <= g.shape.ny - 1)) { puts("BAD particle outside"); return 1; }
      unsigned sum = 0;
      for (int i = 0; i < w * h; i++) sum += g.pixel(i).level;
      if (sum == 0) { puts("BAD empty picture"); return 1; }
    }
    free(a); free(b); free(c);
  }
  printf("ok, %ld steps\n", steps);
}
