// Checks of the lava lamp: the wax keeps circulating with every side down, stays in the lamp,
// never jumps, uses the whole width, and broken input does no harm.
#include "../lava_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltlava;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }

struct Rig {
  int w, h; std::vector<uint32_t> mem; Lava l;
  Rig(int w_, int h_) : w(w_), h(h_), mem(Lava::stateSize(w_) / 4) {}   // exact size, so that ASan sees every overrun
  bool attach(uint32_t seed = 5) { return l.attach((uint8_t *)mem.data(), w, h, seed); }
  // share of the panel covered by wax; also remembers the picture
  std::vector<float> pic;
  float draw(float *change = nullptr) {
    std::vector<float> now(w * h);
    float lit = 0, most = 0;
    for (int y = 0; y < h; y++) {
      l.row(y);
      for (int x = 0; x < w; x++) {
        CHECK(l.field[x] >= 0 && l.field[x] < 100 && l.heat[x] >= 0 && l.heat[x] <= l.field[x] * 1.001f, "field %f heat %f", l.field[x], l.heat[x]);
        now[y * w + x] = fminf(l.field[x], 1.0f);
        lit += l.field[x] > EDGE;
        if (!pic.empty()) most = fmaxf(most, fabsf(now[y * w + x] - pic[y * w + x]));
      }
    }
    if (change) *change = most;
    pic = now;
    return lit / (w * h);
  }
  bool sane() const {
    for (unsigned i = 0; i < MAX_BLOBS; i++) {
      const Lava::Blob &b = l.blob[i];
      if (!(b.x >= 0 && b.x <= w && b.y >= 0 && b.y <= h && fabsf(b.u) < 1000 && fabsf(b.v) < 1000 && b.heat >= 0 && b.heat <= 1 && b.grown >= 0 && b.grown <= 1)) return false;
    }
    return true;
  }
};

int main() {
  // every size, any input
  static const int sizes[][2] = { {64,32}, {64,64}, {32,64}, {8,8}, {2,2}, {16,16}, {8,64}, {128,64}, {255,255}, {64,2}, {33,17} };
  for (auto &s : sizes) {
    Rig r(s[0], s[1]);
    CHECK(r.attach(), "not fresh");
    for (int i = 0; i < 1500; i++) {
      CHECK(!r.attach(), "state lost");
      const float odd = i % 7 == 0 ? NAN : i % 11 == 0 ? INFINITY : rf(-9, 9);
      r.l.step({ i % 13 == 0 ? NAN : rf(-0.1f, 0.3f), i < 700 ? odd : rf(-1, 1), rf(-1, 1), i % 50 < 5 ? rf(0, 4) : 0.0f, unsigned(i / 40 % 20), i % 17 == 0 ? NAN : rf(-0.1f, 1.0f) });
      if (!r.sane()) { CHECK(false, "%dx%d: insane at %d", s[0], s[1], i); break; }
      if (i % (s[0] > 200 ? 300 : 40) == 0) r.draw();
    }
  }
  // circulation: every blob reaches the top and the bottom again and again, with any side down
  for (auto &s : { std::pair<int,int>{64,32}, {64,64}, {32,64} }) for (int k = 0; k < 8; k++) for (float size : { 0.08f, 0.15f, 0.25f }) {
    Rig r(s.first, s.second);
    const float a = k * 0.7853982f, gx = cosf(a), gy = sinf(a);
    int trips[MAX_BLOBS] = {}, side[MAX_BLOBS] = {};
    float least = 1, most = 0, jump = 0, sumLit = 0; int pics = 0;
    std::vector<float> where(4);
    const unsigned n = 8;
    for (int i = 0; i < 180 * 43; i++) {
      r.attach(3 + k);
      r.l.step({ 1 / 43.0f, gx, gy, 0, n, size });
      for (unsigned b = 0; b < n; b++) {
        const float up = r.l.heightAt(r.l.blob[b].x, r.l.blob[b].y);
        const int now = up < 0.3f ? -1 : up > 0.7f ? 1 : side[b];
        if (now != side[b]) { side[b] = now; trips[b]++; }
        const float across = k % 4 == 0 ? r.l.blob[b].y / r.h : r.l.blob[b].x / r.w;
        where[int(fminf(across, 0.999f) * 4)]++;
      }
      if (i > 5 * 43 && i % 3 == 0) {
        float change;
        const float lit = r.draw(&change);
        least = fminf(least, lit); most = fmaxf(most, lit); sumLit += lit; pics++;
        if (pics > 1) jump = fmaxf(jump, change);
      }
    }
    CHECK(r.l.hd->clock > 1 && r.l.hd->clock < 65, "clock %f: sinf gets very slow on the ESP32 above 201", r.l.hd->clock);
    int fewest = 1000, all = 0;
    for (unsigned b = 0; b < n; b++) { fewest = trips[b] < fewest ? trips[b] : fewest; all += trips[b]; }
    const float total = where[0] + where[1] + where[2] + where[3];
    if (size == 0.15f) printf("%dx%d down %3d: trips %d (fewest %d), wax %.0f-%.0f %% (mean %.0f), jump %.2f, across %.0f %.0f %.0f %.0f\n", r.w, r.h, k * 45, all, fewest,
                              least * 100, most * 100, sumLit / pics * 100, jump, where[0] / total * 100, where[1] / total * 100, where[2] / total * 100, where[3] / total * 100);
    CHECK(fewest >= 4, "%dx%d down %d size %.2f: a blob made only %d trips in 3 minutes", r.w, r.h, k * 45, size, fewest);
    CHECK(most < 0.85f && least > 0.02f, "%dx%d down %d size %.2f: wax %.2f-%.2f", r.w, r.h, k * 45, size, least, most);
    CHECK(jump < (size == 0.15f ? 0.35f : 0.6f), "%dx%d down %d size %.2f: picture jumps by %.2f", r.w, r.h, k * 45, size, jump);
    if (k % 2 == 0) for (float q : where) CHECK(q / total > 0.08f, "%dx%d down %d size %.2f: a quarter of the width is empty (%.2f)", r.w, r.h, k * 45, size, q / total);
  }
  // standing a little crooked the pool still covers the whole bottom; a single blob does not keep to one column
  {
    Rig r(64, 32);
    float left = 64, right = 0;
    for (int i = 0; i < 43 * 600; i++) {
      r.attach();
      r.l.step({ 1 / 43.0f, 0.08f, 0.97f, 0, 1, 0.15f });
      left = fminf(left, r.l.blob[0].x); right = fmaxf(right, r.l.blob[0].x);
    }
    CHECK(fabsf(r.l.hd->down - 1.5708f) < 0.01f, "crooked by 5 degrees: down is %.2f", r.l.hd->down);
    CHECK(right - left > 32, "a single blob stays between %.0f and %.0f", left, right);
    r.l.row(31);
    for (int x = 0; x < 64; x++) CHECK(r.l.field[x] > EDGE, "no pool at column %d", x);
  }
  // more and fewer blobs, turning over, laying down
  {
    Rig r(64, 32);
    float t = 0;
    for (int i = 0; i < 43 * 60; i++, t += 1 / 43.0f) {
      r.attach();
      const bool flat = t > 30;
      r.l.step({ 1 / 43.0f, 0, flat ? -0.08f : t > 15 ? -1.0f : 1.0f, 0, unsigned(1 + int(t) * 7 % 16), 0.15f });
      float change;
      r.draw(&change);
      const bool turning = t > 15 && t < 16.5f;   // the pool sweeps along the edge
      CHECK(i == 0 || turning || change < 0.45f, "count change: picture jumps by %.2f at %.1f s", change, t);
    }
    CHECK(fabsf(r.l.hd->down + 1.5708f) < 0.05f, "lying flat the direction should stay, is %.2f", r.l.hd->down);
  }
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
