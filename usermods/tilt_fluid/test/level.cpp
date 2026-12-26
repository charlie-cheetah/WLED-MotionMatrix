// Settled fluid has to be level and keep its volume, whichever side of the panel is down.
#define FLUID_HOT
#include "../fluid_core.h"
#include <cstdio>
#include <thread>
#include <vector>
using namespace tiltfluid;

struct Case { int w, h, sub; float fill, gx, gy, tilt; double bias = 0, lit = 0, rms = 0; };

static void run(Case &t) {
  const int SEEDS = 4;
  for (int seed = 0; seed < SEEDS; seed++) {
    const auto s = Fluid::sizesFor(t.w, t.h, 0.6f);
    std::vector<uint32_t> a(s.state / 4 + 1), b(s.grid / 4 + 1), c(s.ink / 4 + 1);
    Fluid f;
    f.attach((uint8_t *)a.data(), (uint8_t *)b.data(), (uint8_t *)c.data(), t.w, t.h, 0.6f, 77 + seed);
    f.fillBottom(f.countForFill(t.fill));
    const float g = 200.0f * (f.shape.nx + f.shape.ny) / 68.0f * t.tilt;
    auto frame = [&](float x, float y) {
      for (int i = 0; i < t.sub; i++) f.step({0.0238f / t.sub, x * g, y * g, 0.975f, 0.15f, 1.44f, 15});
      f.render(255.0f / 110.0f);
    };
    const float side = (seed & 1) ? 0.8f : -0.8f;   // arrive from both sides in turn
    for (int i = 0; i < 100 + 37 * (seed / 2); i++) frame(t.gx * 0.5f + t.gy * side, t.gy * 0.5f + t.gx * side);
    for (int i = 0; i < 800; i++) frame(t.gx, t.gy);
    const int W = t.gx == 0 ? t.w : t.h, N = 200;
    double low = 0, high = 0, lit = 0;
    for (int i = 0; i < N; i++) {
      frame(t.gx, t.gy);
      for (int y = 0; y < t.h; y++) for (int x = 0; x < t.w; x++) {
        if (f.pixel(y * t.w + x).level <= 127) continue;
        const int p = t.gx == 0 ? x : y;
        lit++; low += p < W / 8; high += p >= W - W / 8;
      }
    }
    t.bias += (low - high) / N / (W / 8) / SEEDS;
    t.lit  += lit / N / (t.fill * t.w * t.h) / SEEDS;
    double e = 0;
    for (unsigned i = 0; i < f.hd->count; i++) {
      const float x = f.vx[i] + f.hd->ax, y = f.vy[i] + f.hd->ay;
      e += x * x + y * y;
    }
    t.rms += sqrt(e / f.hd->count) / SEEDS;
  }
}

int main() {
  std::vector<Case> all;
  for (int h : {32, 64}) for (int sub : {1, 2}) for (float fill : {0.37f, 0.6f}) for (float tilt : {1.0f, 2.0f})
    for (auto d : {std::pair<float, float>{0, 1}, {0, -1}, {1, 0}, {-1, 0}})
      all.push_back({64, h, sub, fill, d.first, d.second, tilt});
  std::vector<std::thread> pool;
  for (unsigned k = 0; k < 6; k++) pool.emplace_back([&, k] { for (unsigned i = k; i < all.size(); i += 6) run(all[i]); });
  for (auto &t : pool) t.join();
  int bad = 0;
  for (auto &t : all) {
    const bool fail = fabs(t.bias) > 2.5 || t.lit < 0.88 || t.lit > 1.15;
    bad += fail;
    printf("%s %dx%d steps %d fill %.2f tilt %.0f down (%+.0f %+.0f): one side higher by %+5.1f px, volume %3.0f%%, rest %4.1f\n",
           fail ? "BAD" : "ok ", t.w, t.h, t.sub, t.fill, t.tilt, t.gx, t.gy, t.bias, 100 * t.lit, t.rms);
  }
  printf("level: %d bad\n", bad);
  return bad != 0;
}
