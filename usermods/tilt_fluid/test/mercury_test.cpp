// Checks of the mercury: drops run together, a shake bursts them, the metal lies still with every side
// down and at every frame rate, none of it gets lost, and broken input does no harm.
// Argument 0-5 runs one part, none runs all.
#include "../mercury_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltmercury;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }

struct Rig {
  int w, h; unsigned n; float force = 100; std::vector<uint32_t> state, work; Mercury m;   // exact size, so that ASan sees every overrun
  Rig(int w_, int h_, float fill) : w(w_), h(h_), n(Mercury::countFor(w_, h_, fill)), state(Mercury::stateSize(w_, h_) / 4), work(Mercury::workSize(w_, h_) / 4) {}
  bool attach(uint32_t seed = 5) { return m.attach((uint8_t *)state.data(), (uint8_t *)work.data(), w, h, n, seed); }
  void run(float secs, float gx, float gy, float dt = 1 / 43.0f, float jolt = 0, float splash = 1, float drip = 0, float real = 0) {
    for (float t = 0; t < secs; t += dt) {
      CHECK(!attach(), "state lost");
      for (uint32_t &x : work) x = 0x7FC00000;   // NaN: nothing may be left over from the frame before
      m.step({ dt, n, gx, gy, force * (w > h ? w : h) / 64, jolt, splash, drip, real });
    }
    m.render();
  }
  // separate pieces of metal in the picture
  int pieces() const {
    std::vector<int> seen(w * h), todo;
    int found = 0;
    for (int s = 0; s < w * h; s++) {
      if (seen[s] || m.cover[s] < 100) continue;
      found++;
      todo.push_back(s); seen[s] = 1;
      while (!todo.empty()) {
        const int c = todo.back(), x = c % w, y = c / w; todo.pop_back();
        for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
          const int nx = x + dx, ny = y + dy;
          if (nx < 0 || ny < 0 || nx >= w || ny >= h || seen[ny * w + nx] || m.cover[ny * w + nx] < 100) continue;
          seen[ny * w + nx] = 1; todo.push_back(ny * w + nx);
        }
      }
    }
    return found;
  }
  float area() const { float a = 0; for (int i = 0; i < w * h; i++) a += m.cover[i] / 255.0f; return a; }
  void middle(float &x, float &y) const { x = y = 0; for (unsigned i = 0; i < m.hd->count; i++) { x += m.x[i] / m.hd->count; y += m.y[i] / m.hd->count; } }
  bool sane() const {
    if (m.hd->count > Mercury::capacityFor(w, h)) return false;
    for (unsigned i = 0; i < m.hd->count; i++)
      if (!(m.x[i] >= 0 && m.x[i] <= w && m.y[i] >= 0 && m.y[i] <= h && fabsf(m.u[i]) < 1e5f && fabsf(m.v[i]) < 1e5f)) return false;
    return fabsf(m.hd->upX * m.hd->upX + m.hd->upY * m.hd->upY - 1) < 0.01f;
  }
};

// every size, any input
static void anything() {
  static const int sizes[][2] = { {64,64}, {64,32}, {32,64}, {8,8}, {2,2}, {1,1}, {1,64}, {64,1}, {3,5}, {16,16}, {8,64}, {128,64}, {255,255}, {33,17} };
  for (auto &s : sizes) {
    Rig r(s[0], s[1], 0.12f);
    CHECK(r.attach(), "not fresh");
    CHECK(r.m.hd->count == r.n, "%dx%d starts with %u of %u", s[0], s[1], r.m.hd->count, r.n);
    const int frames = s[0] > 200 ? 300 : 1200;
    for (int i = 0; i < frames; i++) {
      CHECK(!r.attach(), "state lost");
      if (i % 90 == 0) r.n = i % 180 ? 0 : rand() % (2 * Mercury::capacityFor(s[0], s[1]));
      if (i % 200 == 50) r.m.splash();
      const float odd = i % 7 == 0 ? NAN : i % 11 == 0 ? INFINITY : rf(-9, 9);
      const bool wild = i < frames / 2;
      r.m.step({ wild && i % 13 == 0 ? NAN : rf(-0.1f, 0.3f), r.n, wild ? odd : rf(-1, 1), rf(-1, 1), wild && i % 17 == 0 ? NAN : rf(-10, 800),
                 i % 50 < 9 ? (wild && i % 3 == 0 ? INFINITY : rf(0, 9)) : 0.0f, wild && i % 19 == 0 ? NAN : rf(-1, 3), wild && i % 23 == 0 ? NAN : rf(-1, 40), wild && i % 29 == 0 ? NAN : rf(-0.1f, 0.2f) });
      if (!r.sane()) { CHECK(false, "%dx%d: insane at %d", s[0], s[1], i); break; }
      r.m.render();
    }
  }
}

// upright, everything runs together to one piece; a shake makes many of it; then it is one again
static void drops() {
  for (auto &s : { std::pair<int,int>{64,64}, {64,32}, {32,64}, {128,64} }) for (uint32_t seed = 1; seed <= 6; seed++) {
    Rig r(s.first, s.second, 0.127f);
    r.attach(seed);
    r.m.render();
    const int first = r.pieces();
    r.run(12, 0, 1);
    const int calm = r.pieces();
    r.m.splash();
    int most = 0;
    for (int i = 0; i < 25; i++) { r.run(0.04f, 0, 1); most = r.pieces() > most ? r.pieces() : most; }
    r.run(12, 0, 1);
    const int after = r.pieces();
    int shaken = 0;
    r.run(0.25f, 0, 1, 1 / 43.0f, 0.4f);   // the sensor instead of the button, a moderate shake
    for (int i = 0; i < 25; i++) { r.run(0.04f, 0, 1); shaken = r.pieces() > shaken ? r.pieces() : shaken; }
    r.run(12, 0, 1);
    r.run(0.25f, 0, 1, 1 / 43.0f, 2.0f, 0.0f);   // Splash at 0
    const int off = r.pieces();
    if (seed == 1) printf("%dx%d: %d drops at the start, %d at rest, %d after a splash, %d after a shake, %d at rest again\n", r.w, r.h, first, calm, most, shaken, after);
    CHECK(first >= 5, "%dx%d: only %d drops at the start", r.w, r.h, first);
    CHECK(calm == 1 && after == 1, "%dx%d seed %u: %d and %d pieces at rest", r.w, r.h, seed, calm, after);
    CHECK(most >= 5 && shaken >= 5, "%dx%d seed %u: a shake makes only %d or %d pieces", r.w, r.h, seed, most, shaken);
    CHECK(off == 1, "%dx%d seed %u: Splash 0 still bursts into %d", r.w, r.h, seed, off);
    CHECK(r.m.hd->count == r.n, "metal lost: %u of %u", r.m.hd->count, r.n);
  }
}

// at rest it lies at the side that is down, does not tremble and keeps its size, at every frame rate
static void rest() {
  for (auto &s : { std::pair<int,int>{64,64}, {64,32}, {16,16}, {128,64} }) for (float fill : { 0.03f, 0.127f, 0.3f }) for (float dt : { 0.008f, 1 / 43.0f, 0.04f, 0.0465f, 0.08f }) for (int side = 0; side < 5; side++) {   // the last one again with the strongest pull
    if (side && dt != 1 / 43.0f) continue;
    static const float dir[5][2] = { {0,1}, {1,0}, {0,-1}, {-1,0}, {0,1} };
    const float gx = dir[side][0], gy = dir[side][1];
    Rig r(s.first, s.second, fill);
    r.attach(3);
    if (side == 4) r.force = 200;
    r.run(14, gx, gy, dt);
    float cx, cy;
    r.middle(cx, cy);
    const float along = gx * (cx / r.w - 0.5f) + gy * (cy / r.h - 0.5f);
    std::vector<float> x(r.m.x, r.m.x + r.n), y(r.m.y, r.m.y + r.n);
    const int frames = 40;
    float moved = 0;
    for (int i = 0; i < frames; i++) {
      r.run(dt * 0.5f, gx, gy, dt);
      for (unsigned k = 0; k < r.n; k++) { moved += hypotf(r.m.x[k] - x[k], r.m.y[k] - y[k]) / r.n / frames; x[k] = r.m.x[k]; y[k] = r.m.y[k]; }
    }
    const float size = r.area() / (fill * r.w * r.h);
    if (s.first == 64 && s.second == 64 && side % 4 == 0) printf("%sfill %.2f at %3.0f fps: %.3f pixels per frame, area %.2f, lies at %.2f\n", side ? "strongest pull, " : "", fill, 1 / dt, moved, size, along);
    // a tenth of the size of a bead, in each of the steps that make a frame
    CHECK(moved < 0.12f * sqrtf(r.w * r.h * fill / r.n) * fminf(ceilf(dt / MAX_DT), MAX_STEPS), "%dx%d fill %.2f dt %.3f side %d: trembles by %.3f", r.w, r.h, fill, dt, side, moved);
    CHECK(along > 0.15f, "%dx%d fill %.2f dt %.3f side %d: lies at %.2f", r.w, r.h, fill, dt, side, along);
    CHECK(size > 0.75f && size < 1.45f, "%dx%d fill %.2f dt %.3f side %d: area %.2f", r.w, r.h, fill, dt, side, size);
  }
}

// shaken for a long time the metal keeps flying about instead of sticking to the top, and in slow motion or
// at double speed a shake is as strong as at normal speed
static void shaking() {
  for (auto &s : { std::pair<int,int>{64,64}, {64,32}, {32,64} }) for (float speed : { 1.0f, 0.2f, 2.0f }) {
    float top = 0, low = 0;
    int pieces = 0, n = 0;
    for (uint32_t seed = 1; seed <= 5; seed++) {
      Rig r(s.first, s.second, 0.127f);
      r.attach(seed);
      r.run(8, 0, 1);
      for (int i = 0; i < 43 * 4; i++) {   // 4 seconds at 4 Hz: the reading passes 0 eight times a second
        r.run(0.001f, 0, 1, speed / 43, fmaxf(0.0f, 3.0f * fabsf(sinf(i / 43.0f * 25.13f)) - 0.8f), 1, 0, 1 / 43.0f);
        if (i < 43) continue;
        for (unsigned k = 0; k < r.n; k++) { top += r.m.y[k] < r.h * 0.2f; low += r.m.y[k] > r.h * 0.5f; }
        pieces += r.pieces(); n++;
      }
      CHECK(r.sane() && r.m.hd->count == r.n, "metal lost");
    }
    const float all = n * float(Mercury::countFor(s.first, s.second, 0.127f));
    printf("%dx%d speed %.1f, shaken for 4 s: %.0f %% in the top fifth, %.0f %% in the lower half, %.1f pieces\n", s.first, s.second, speed, 100 * top / all, 100 * low / all, float(pieces) / n);
    CHECK(top / all < 0.5f && low / all > 0.15f && pieces / n >= 5, "%dx%d speed %.1f: a long shake pins the metal to the top", s.first, s.second, speed);
  }
  for (float speed : { 0.2f, 0.4f, 0.6f, 1.0f, 2.0f }) {
    float sum = 0;
    for (uint32_t seed = 1; seed <= 8; seed++) {
      Rig r(64, 64, 0.127f);
      r.attach(seed);
      r.run(12, 0, 1);
      int most = 0;
      for (int i = 0; i < 43 * 5; i++) {
        r.run(0.001f, 0, 1, speed / 43, i < 43 ? fmaxf(0.0f, 2.0f * fabsf(sinf(i / 43.0f * 25.13f)) - 0.8f) : 0.0f, 1, 0, 1 / 43.0f);
        most = r.pieces() > most ? r.pieces() : most;
      }
      sum += most / 8.0f;
    }
    printf("speed %.1f, shaken for 1 s: up to %.1f pieces\n", speed, sum);
    CHECK(sum > 7, "speed %.1f: a shake makes only %.1f pieces", speed, sum);
  }
}

// held crooked, the metal gathers in the corner and does not boil there
static void crooked() {
  for (auto &s : { std::pair<int,int>{64,64}, {64,32}, {32,64}, {128,64} }) for (float fill : { 0.127f, 0.23f, 0.3f }) for (float force : { 100.0f, 200.0f }) for (int deg : { 5, 20, 30, 45, 60, 135, 250 }) {
    const float gx = sinf(deg * 0.017453f), gy = cosf(deg * 0.017453f);
    Rig r(s.first, s.second, fill);
    r.attach(3);
    r.force = force;
    r.run(14, gx, gy);
    std::vector<float> x(r.m.x, r.m.x + r.n), y(r.m.y, r.m.y + r.n);
    float moved = 0;
    for (int i = 0; i < 80; i++) {
      r.run(0.01f, gx, gy);
      for (unsigned k = 0; k < r.n; k++) { moved += hypotf(r.m.x[k] - x[k], r.m.y[k] - y[k]) / r.n / 80; x[k] = r.m.x[k]; y[k] = r.m.y[k]; }
    }
    if (s.first == 64 && s.second == 64 && deg == 45) printf("45 degrees, fill %.2f, force %.0f: %.3f pixels per frame\n", fill, force, moved);
    CHECK(moved < 0.12f * sqrtf(r.w * r.h * fill / r.n), "%dx%d fill %.2f force %.0f at %d degrees: trembles by %.3f", r.w, r.h, fill, force, deg, moved);
  }
}

// lying flat, the amount, the drops from the top
static void amount() {
  {
    Rig r(64, 64, 0.06f);
    r.attach(9);
    r.run(20, 0.06f, -0.05f);   // as crooked as the sensor may be
    std::vector<float> x(r.m.x, r.m.x + r.n), y(r.m.y, r.m.y + r.n);
    r.run(20, 0.06f, -0.05f);
    float far = 0;
    for (unsigned k = 0; k < r.n; k++) far = fmaxf(far, hypotf(r.m.x[k] - x[k], r.m.y[k] - y[k]));
    printf("lying flat: %d drops stay, moved by up to %.2f pixels in 20 s\n", r.pieces(), far);
    CHECK(far < 6 && r.pieces() > 1, "drops wander by %.1f lying flat, %d left", far, r.pieces());
  }
  for (float g : { 0.0f, 1.0f }) {
    Rig r(64, 64, 0.05f);
    r.attach();
    r.run(5, 0, g);
    r.n = Mercury::countFor(64, 64, 0.3f);
    r.run(20, 0, g);
    CHECK(r.m.hd->count == r.n, "g %.0f: more metal: %u of %u after 20 s", g, r.m.hd->count, r.n);
    r.run(3, 0, g);
    r.n = Mercury::countFor(64, 64, 0.03f);
    r.run(3, 0, g);
    CHECK(r.m.hd->count == r.n, "g %.0f: less metal: %u of %u after 3 s", g, r.m.hd->count, r.n);
  }
  // drops come, from the side that is up, as often as announced, and nothing is lost
  static const float dir[4][2] = { {0,1}, {1,0}, {0,-1}, {-1,0} };
  for (auto &d : dir) {
    Rig r(64, 64, 0.127f);
    r.attach();
    r.run(8, d[0], d[1]);
    int came = 0;
    bool was = false, top = true;
    for (int i = 0; i < 43 * 60; i++) {
      r.run(0.01f, d[0], d[1], 1 / 43.0f, 0, 1, 1.2f);
      bool now = false;
      for (unsigned k = 0; k < r.n; k++) if (r.m.grown[k] < 25) {
        now = true;
        if ((r.m.x[k] - 32) * d[0] + (r.m.y[k] - 32) * d[1] > -20) top = false;
      }
      if (now && !was) came++;
      was = now;
    }
    CHECK(came > 40 && came < 90, "%d drops in a minute, 72 expected", came);
    CHECK(top, "a drop appeared away from the top");
    CHECK(r.m.hd->count == r.n, "metal lost");
  }
}

int main(int c, char **a) {
  void (*parts[])() = { anything, drops, rest, amount, shaking, crooked };
  for (int i = 0; i < 6; i++) if (c < 2 || atoi(a[1]) == i) parts[i]();
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
