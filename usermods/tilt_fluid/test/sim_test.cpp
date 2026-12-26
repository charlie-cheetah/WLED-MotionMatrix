// Desktop test for fluid_core.h: runs scenarios, checks invariants, writes frames as PPM sheets.
//   g++ -O2 -std=c++17 -fsanitize=address,undefined -I.. sim_test.cpp -o sim_test && ./sim_test out/
#define FLUID_HOT
#include "../fluid_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <string>
#include <chrono>
#include <algorithm>

using namespace tiltfluid;
static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("  FAIL %s: ", #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

struct Img { int w, h; std::vector<uint8_t> d; Img(int w, int h) : w(w), h(h), d(w * h * 3) {} };

static void water(const Fluid::Pixel &p, uint8_t *c) {
  static const int k[5][3] = { {0, 20, 120}, {0, 60, 200}, {0, 130, 230}, {40, 200, 255}, {170, 240, 255} };
  int i = p.speed / 64, f = p.speed % 64;
  for (int q = 0; q < 3; q++) {
    int v = (k[i][q] * (64 - f) + k[i + 1][q] * f) / 64;
    v += (255 - v) * p.foam / 255;
    c[q] = v * p.level / 255;
  }
}

struct Stats { float ke, maxv, meanDens; int lit; };

struct Sim {
  std::vector<uint8_t> mem, grid, ink; Fluid f; int w, h; float g1;
  Sim(int w, int h, float fill) : w(w), h(h) {
    auto z = Fluid::sizesFor(w, h, 0.6f);
    mem.assign(z.state, 0xAA); grid.assign(z.grid, 0xAA); ink.assign(z.ink, 0xAA);   // dirty memory on purpose
    bool fresh = f.attach(mem.data(), grid.data(), ink.data(), w, h, 0.6f, 1234);
    CHECK(fresh, "attach should initialise");
    f.fillBottom(f.countForFill(fill));
    g1 = 200.0f * (f.shape.nx + f.shape.ny) / 68.0f;
  }
  double ms = 0; int steps = 0;
  void run(float gx, float gy, int frames, int sub = 1, float flip = 0.97f, float dt = 0.0238f, float drag = 0) {
    for (int i = 0; i < frames; i++) {
      // relocate the block every frame, as a WLED segment copy would
      std::vector<uint8_t> moved(mem); mem.swap(moved);
      std::fill(grid.begin(), grid.end(), 0xAA); std::fill(ink.begin(), ink.end(), 0xAA);   // nothing may survive here
      CHECK(!f.attach(mem.data(), grid.data(), ink.data(), w, h, 0.6f, 1), "attach must keep state");
      auto t0 = std::chrono::steady_clock::now();
      for (int s = 0; s < sub; s++) f.step({ dt / sub, gx * g1, gy * g1, flip, drag, 1.5f, 15 });
      f.render(255.0f / 120.0f);
      ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); steps++;
    }
  }
  Stats stats() {
    Stats s = {0, 0, 0, 0};
    for (int i = 0; i < f.hd->count; i++) {
      float mx = f.vx[i] + f.hd->ax, my = f.vy[i] + f.hd->ay, v2 = mx * mx + my * my;
      CHECK(std::isfinite(v2) && std::isfinite(f.px[i]) && std::isfinite(f.py[i]), "NaN at %d", i);
      CHECK(f.px[i] >= 1 && f.px[i] <= f.shape.nx - 1 && f.py[i] >= 1 && f.py[i] <= f.shape.ny - 1, "escaped %f %f", f.px[i], f.py[i]);
      s.ke += v2; s.maxv = std::max(s.maxv, sqrtf(v2));
    }
    s.ke = sqrtf(s.ke / std::max(1, (int)f.hd->count));
    for (int i = 0; i < w * h; i++) s.lit += f.pixel(i).level > 127;
    return s;
  }
  void blit(Img &im, int ox, int oy, int z) {
    for (int y = 0; y < h * z; y++) for (int x = 0; x < w * z; x++) {
      uint8_t c[3]; water(f.pixel((y / z) * w + x / z), c);
      if (z > 2 && (x % z == z - 1 || y % z == z - 1)) c[0] = c[1] = c[2] = 0;
      memcpy(&im.d[((oy + y) * im.w + ox + x) * 3], c, 3);
    }
  }
};

static void save(const Img &im, const std::string &p) {
  FILE *o = fopen(p.c_str(), "wb"); fprintf(o, "P6\n%d %d\n255\n", im.w, im.h); fwrite(im.d.data(), 1, im.d.size(), o); fclose(o);
}

int main(int argc, char **argv) {
  std::string out = argc > 1 ? argv[1] : ".";
  struct { int w, h; } sizes[] = { {64, 64}, {64, 32}, {32, 32}, {16, 16}, {8, 8}, {128, 64}, {64, 48}, {17, 5}, {2, 2}, {1, 8}, {255, 255} };
  for (auto s : sizes) {
    auto sh = Fluid::shapeFor(s.w, s.h, 0.6f);
    printf("== %dx%d grid %dx%d cap %d mem %zu + %zu + %zu B\n", s.w, s.h, sh.nx, sh.ny, sh.capacity, Fluid::sizesFor(s.w, s.h, 0.6f).state, Fluid::sizesFor(s.w, s.h, 0.6f).grid, Fluid::sizesFor(s.w, s.h, 0.6f).ink);
    Sim m(s.w, s.h, 0.4f);
    m.run(0, 1, 250);
    Stats rest = m.stats();
    // flicker at rest: level changes per frame
    std::vector<int> prev(s.w * s.h); long flick = 0; int border = 0;
    for (int f = 0; f < 60; f++) {
      m.run(0, 1, 1);
      for (int i = 0; i < s.w * s.h; i++) { int l = m.f.pixel(i).level; if (f) { flick += abs(l - prev[i]) > 40; border += 1; } prev[i] = l; }
    }
    printf("  rest: rms v %.2f max %.2f lit %d (target %d) flicker %.4f%%\n", rest.ke, rest.maxv, rest.lit, int(0.4f * s.w * s.h), 100.0 * flick / std::max(1, border));
    // hard shaking
    for (int k = 0; k < 40; k++) m.run((k & 1) ? 4 : -4, (k & 2) ? 4 : -4, 3);
    m.stats();
    m.run(0, 1, 300);
    Stats after = m.stats();
    printf("  after shake: rms v %.2f lit %d, host %.3f ms/frame\n", after.ke, after.lit, m.ms / m.steps);
    if (s.w >= 32 && s.w <= 128 && s.h >= 32) {
      CHECK(fabsf(after.lit - 0.4f * s.w * s.h) < 0.10f * s.w * s.h, "volume drift: %d", after.lit);
      CHECK(after.ke < 6.0f, "does not settle: %f", after.ke);
      // the settled fluid must be at the bottom
      int top = 0; for (int i = 0; i < s.w * s.h / 3; i++) top += m.f.pixel(i).level > 127;
      CHECK(top < s.w * s.h / 100, "fluid at the top: %d", top);
    }
  }

  // contact sheets: tilt right, upside down, flat, shake
  auto sheet = [&](int w, int h, int sub, const char *name) {
    const int z = 4, cols = 8, rows = 6;
    Img im(cols * (w * z + 8), rows * (h * z + 8)); std::fill(im.d.begin(), im.d.end(), 40);
    Sim m(w, h, 0.4f);
    const float dir[rows][2] = { {0, 1}, {0.7f, 0.7f}, {1, 0}, {0, -1}, {0, 0.02f}, {-0.7f, 0.7f} };
    for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) { m.run(dir[r][0], dir[r][1], 5, sub); m.blit(im, c * (w * z + 8), r * (h * z + 8), z); }
    m.stats(); save(im, out + "/" + name);
  };
  sheet(64, 64, 1, "s64x64_1.ppm"); sheet(64, 64, 2, "s64x64_2.ppm"); sheet(64, 32, 2, "s64x32_2.ppm");

  // pouring and draining
  { Sim m(64, 64, 0.1f); unsigned n = m.f.countForFill(0.55f);
    for (int i = 0; i < 400; i++) { m.f.adjustCount(n, 0, 1); m.run(0, 1, 1); }
    CHECK(m.f.hd->count == n, "pour %d/%u", m.f.hd->count, n); m.stats();
    for (int i = 0; i < 400; i++) { m.f.adjustCount(0, 0, 1); m.run(0, 1, 1); }
    CHECK(m.f.hd->count == 0, "drain"); m.stats(); }
  // slider extremes: thick honey, frictionless, slow and fast time, long frames, full tank
  { struct { float flip, drag, dt; } e[] = { {0.35f, 6, 0.0238f}, {0.99f, 0, 0.0238f}, {0.97f, 0, 0.0012f}, {0.97f, 0, 0.08f} };
    for (auto &x : e) { Sim m(64, 64, 0.6f); m.run(0, 1, 100, 1, x.flip, x.dt, x.drag); m.run(1, 0, 100, 1, x.flip, x.dt, x.drag); m.run(2, -2, 100, 1, x.flip, x.dt, x.drag);
      Stats s = m.stats(); printf("extreme flip %.2f drag %.0f dt %.4f: lit %d of %d, rms %.1f\n", x.flip, x.drag, x.dt, s.lit, int(0.6 * 4096), s.ke);
      CHECK(s.lit > 0.8 * 0.6 * 4096, "fluid collapsed"); } }
  // no gravity at all
  { Sim m(64, 64, 0.4f); m.run(0, 0, 300); m.stats(); }
  // broken input must not spread
  { Sim m(64, 64, 0.4f); m.run(NAN, 1, 3); m.run(0, 1, 50); m.stats(); }
  printf(failures ? "FAILED %d\n" : "ALL OK\n", failures);
  return failures != 0;
}
