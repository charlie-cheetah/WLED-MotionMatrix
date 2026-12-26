// Desktop test for sand_core.h: invariants, piles, all sides down, extremes. Build with ASan and UBSan too.
// The random angles take longest. Arguments 0..3 run a quarter of them each, 4 all the rest, none everything.
#include "../sand_core.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltsand;

static int bad = 0;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("  BAD %s: ", #c); printf(__VA_ARGS__); puts(""); } } while (0)

struct Box {
  int w, h; float fill; uint8_t *a, *b; Sand s;
  Box(int w, int h, float fill = 0.35f) : w(w), h(h), fill(fill) {
    a = (uint8_t *)calloc(1, Sand::stateSize(w, h, 0.6f));   // exact sizes: ASan sees every byte too far
    b = (uint8_t *)malloc(Sand::workSize(w, h, 0.6f));
    memset(b, 0xA5, Sand::workSize(w, h, 0.6f));
  }
  ~Box() { free(a); free(b); }
  void run(int frames, float gx, float gy, float grip = 0.5f, float jolt = 0, bool sort = false, float dt = 0.0233f, float pull = 250) {
    for (int i = 0; i < frames; i++) {
      s = Sand();
      s.attach(a, b, w, h, 0.6f, 7);
      s.adjustCount(w * h * fill, dt);
      s.step({dt, gx, gy, pull, grip, jolt, sort});
      if (i % 16 == 0) verify();
    }
    verify();
  }
  // every grain on its own pixel and the map right, checked by an independent count
  void verify() {
    std::vector<int> seen(s.hd->count, 0);
    int n = 0;
    for (int i = 0; i < w * h; i++) {
      const int g = s.grainAt(i % w, i / w);
      if (g < 0) continue;
      n++;
      if (g >= s.hd->count) { CHECK(false, "ghost grain"); return; }
      seen[g]++;
    }
    CHECK(n == s.hd->count, "%d pixels for %d grains", n, s.hd->count);
    for (int k : seen) if (k != 1) { CHECK(false, "a grain is on %d pixels", k); return; }
  }
  std::vector<int> picture() { std::vector<int> v(w * h); for (int i = 0; i < w * h; i++) v[i] = s.grainAt(i % w, i / w) + 1; return v; }
};

// Slope of the surface in degrees relative to the panel, for gravity straight down
static float surface(Box &b) {
  double sx = 0, sy = 0, sxx = 0, sxy = 0; int n = 0;
  for (int x = 4; x < b.w - 4; x++) {
    int c = 0;
    for (int y = 0; y < b.h; y++) c += b.s.grainAt(x, y) >= 0;
    if (c < 2 || c > b.h - 3) continue;
    n++; sx += x; sy += c; sxx += x * x; sxy += x * c;
  }
  return n < 8 ? 0 : atan((n * sxy - sx * sy) / (n * sxx - sx * sx)) * 57.3;
}

int main(int argc, char **argv) {
  const int part = argc > 1 ? atoi(argv[1]) : -1;
  if (part < 0 || part == 4) {
  const int sizes[][2] = { {2, 2}, {1, 16}, {16, 1}, {8, 8}, {16, 16}, {64, 32}, {32, 64}, {64, 64}, {128, 64}, {255, 20}, {255, 255} };
  puts("sizes: fill, turn, shake, drain");
  for (auto &z : sizes) {
    Box b(z[0], z[1]);
    const int k = z[0] * z[1] > 20000 ? 6 : 1;
    b.run(500 / k, 0, 1);
    CHECK(b.s.hd->count == int(z[0] * z[1] * 0.35f) || k > 1, "%dx%d count %d", z[0], z[1], b.s.hd->count);
    b.run(120 / k, 1, 0.3f); b.run(120 / k, -0.6f, -1); b.run(60 / k, 3, -3, 0.5f, 1.5f); b.run(30 / k, NAN, 1); b.run(30 / k, 0, INFINITY);
    b.run(60 / k, 0.02f, 0.03f);
    b.fill = 0.05f; b.run(300 / k, 0, 1);
    b.fill = 0.6f;  b.run(300 / k, 1, 1);
  }

  puts("comes to rest, on all sides, and stays where it is");
  const float side[8][2] = { {0, 1}, {1, 0}, {0, -1}, {-1, 0}, {.7f, .7f}, {-.7f, .7f}, {.4f, .92f}, {-.92f, -.4f} };
  for (auto &g : side) for (float grip : {0.0f, 0.5f, 1.0f}) {
    Box b(64, 32); b.run(400, 0, 1, grip); b.run(1100, g[0], g[1], grip);
    auto one = b.picture(); b.run(100, g[0], g[1], grip); auto two = b.picture();
    int moved = 0, inHalf = 0;
    for (size_t i = 0; i < one.size(); i++) {
      moved += one[i] != two[i];
      if (two[i] && ((int(i % 64) - 31.5f) * g[0] + (int(i / 64) - 15.5f) * g[1]) > 0) inHalf++;
    }
    printf("  down (%+.1f %+.1f) grip %.1f: %d pixels changed in 2 s, %d%% in the lower half\n", g[0], g[1], grip, moved, 100 * inHalf / b.s.hd->count);
    CHECK(moved < 8, "does not settle");
    CHECK(grip > 0.9f || inHalf > 0.80f * b.s.hd->count, "sand hangs in the air");
  }

  }
  if (part < 4) {
    puts("random angles: no grain wanders for ever");
    srand(3); int restless = 0, runs = 0;
    for (float grip : {0.0f, 0.1f, 0.3f, 0.5f, 0.8f}) for (int k = 0; k < 32; k++) {
      const float a = 6.2832f * rand() / float(RAND_MAX);
      if (part >= 0 && k / 2 % 4 != part) continue;
      runs++;
      Box b(64, k & 1 ? 64 : 32); b.run(400, 0, 1, grip); b.run(k & 1 ? 2600 : 1300, sinf(a), cosf(a), grip);
      int m = 0; for (int i = 0; i < 100; i++) { auto one = b.picture(); b.run(1, sinf(a), cosf(a), grip); m += one != b.picture(); }
      restless += m > 0;
    }
    printf("  %d of %d still moving after 30 s (64x32) or 60 s (64x64)\n", restless, runs);
    CHECK(restless == 0, "restless");
  }
  if (part < 0 || part == 4) {

  puts("poured while lying flat");
  for (int h : {32, 64}) { Box b(64, h, 0.6f); b.run(700, 0.0f, 0.05f); CHECK(b.s.hd->count == int(64 * h * 0.6f), "only %d grains", b.s.hd->count); }

  puts("poured again: starts empty, fills up as before");
  {
    Box b(64, 32); b.run(500, 0, 1); b.run(60, 0, 1, 0.5f, 1.0f); b.run(200, 0, 1);   // shaken, so mixed colours too
    const int full = b.s.hd->count;
    b.s.clear();
    CHECK(b.s.hd->count == 0, "%d grains left", b.s.hd->count);
    for (unsigned y = 0; y < 32; y++) for (unsigned x = 0; x < 64; x++) CHECK(b.s.grainAt(x, y) < 0, "ghost at %u,%u", x, y);
    b.run(3, 0, 1);
    CHECK(b.s.hd->count > 0 && b.s.hd->count < full / 4 && b.s.colorOf(0) < 8, "%d grains, colour %d", b.s.hd->count, b.s.colorOf(0));
    b.run(500, 0, 1);
    CHECK(b.s.hd->count == full, "%d of %d grains", b.s.hd->count, full);
  }

  puts("turned over: how long until 80 % has left the top half");
  for (int h : {32, 64}) {
    Box b(64, h); b.run(500, 0, 1);
    int f = 0;
    for (; f < 300; f++) { b.run(1, 0, -1); int low = 0; for (int i = 0; i < 64 * h / 2; i++) low += b.s.grainAt(i % 64, i / 64) >= 0; if (low > 0.8f * b.s.hd->count) break; }
    printf("  64x%d: %.1f s\n", h, f * 0.0233f);
    CHECK(f < 90, "%d frames", f);
  }

  puts("tilted slowly: slope at which it lets go, and the slope it stops at (relative to level)");
  for (float grip : {0.2f, 0.5f, 0.8f}) for (int dir : {-1, 1}) {
    Box b(64, 64); b.run(500, 0, 1, grip);
    // level the surface first by rocking
    for (int k = 0; k < 6; k++) { b.run(60, k & 1 ? 0.75f : -0.75f, 0.66f, grip); }
    b.run(100, 0, 1, 0.0f);
    auto start = b.picture(); float let = 0;
    for (float deg = 0; deg < 80; deg += 0.25f) {
      b.run(2, dir * sinf(deg / 57.3f), cosf(deg / 57.3f), grip);
      auto now = b.picture(); int m = 0; for (size_t i = 0; i < now.size(); i++) m += now[i] != start[i];
      if (!let && m > 0.15f * b.s.hd->count) let = deg;
    }
    Box c(64, 64); c.run(500, 0, 1, grip); c.run(500, dir * 0.94f, 0.34f, grip); c.run(500, 0, 1, grip);
    printf("  grip %.1f to the %s: lets go at %.0f deg, pile after righting %.0f deg\n", grip, dir < 0 ? "left " : "right", let, surface(c) * dir);
  }

  puts("lying flat: nothing moves");
  { Box b(64, 32); b.run(500, 0, 1); auto one = b.picture(); b.run(200, 0.06f, -0.08f); auto two = b.picture(); CHECK(one == two, "moved while flat"); }

  puts("a shake mixes, gentle turning does not");
  {
    auto order = [](Box &b) { double d = 0; int n = 0; for (int y = 0; y < b.h; y++) for (int x = 1; x < b.w; x++) { const int p = b.s.grainAt(x - 1, y), q = b.s.grainAt(x, y); if (p >= 0 && q >= 0) { d += abs(b.s.colorOf(p) - b.s.colorOf(q)); n++; } } return d / n; };
    Box b(64, 64); b.run(500, 0, 1); const double before = order(b); b.run(20, 0, 1, 0.5f, 1.0f); b.run(200, 0, 1); const double mixed = order(b);
    b.run(20, 0, 1, 0.5f, 1.0f); b.run(900, 0, 1, 0.5f, 0, true); const double sorted = order(b);
    printf("  colour difference between neighbours: poured %.0f, shaken %.0f, 20 s later with sorting %.0f\n", before, mixed, sorted);
    CHECK(mixed > 3 * before, "not mixed"); CHECK(sorted < 0.4 * mixed, "not sorted");
  }

  puts("random use");
  {
    srand(5); Box b(64, 32); float ang = 0, spin = 0, grip = .5f, dt = .02f, pull = 250; bool sort = false;
    auto rnd = [](float lo, float hi) { return lo + (hi - lo) * (rand() / float(RAND_MAX)); };
    for (int i = 0; i < 6000; i++) {
      if (i % 50 == 0) { spin = rnd(-.3f, .3f); grip = rnd(0, 1); dt = rnd(0, .1f); pull = rnd(0, 900); sort = rand() & 1; b.fill = rnd(.02f, .6f); }
      ang += spin; const float g = rand() % 30 ? rnd(0, 1.2f) : 4;
      b.run(1, g * sinf(ang), g * cosf(ang), grip, rand() % 60 ? 0 : rnd(0, 4), sort, dt, pull);
    }
  }
  { Box b(64, 64); b.run(500, 0, 1); const auto t = std::chrono::steady_clock::now(); for (int i = 0; i < 1000; i++) { const float a = i * 0.05f; b.s.step({.0233f, sinf(a), cosf(a), 250, .5f, 0, true}); }
    printf("speed on this PC: %.0f us per frame while turning\n", std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t).count() / 1000); }
  }
  printf(bad ? "FAILED %d\n" : "ALL OK\n", bad);
  return bad != 0;
}
