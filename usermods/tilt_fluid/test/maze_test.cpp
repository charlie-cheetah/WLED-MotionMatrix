// Checks of the maze: every cell can be reached, the ball never enters a wall or leaves the panel,
// it can be brought to the goal by tilting alone, broken input does no harm.
#include "../maze_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltmaze;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }

struct Rig {
  int w, h; size_t size; std::vector<uint32_t> mem; Maze m;
  Rig(int w_, int h_) : w(w_), h(h_), size(Maze::stateSize(w_, h_)), mem(size / 4 + 1) {}   // exact size, so that ASan sees every overrun
  bool attach(int c, float loops, uint32_t seed = 5) { return m.attach((uint8_t *)mem.data(), w, h, c, loops, seed); }
};

static void structure(Rig &r, const char *what, bool perfect) {
  const Maze::Header &d = *r.m.hd;
  const int n = d.nx * d.ny;
  std::vector<int> dist(n, -1), q{ d.start };
  dist[d.start] = 0;
  int doors = 0;
  for (size_t i = 0; i < q.size(); i++) for (int k = 0; k < 4; k++) if (r.m.isOpen(q[i], k)) {
    doors++;
    const int to = r.m.next(q[i], k);
    CHECK(to >= 0 && to < n, "%s: door to nowhere", what);
    if (dist[to] < 0) { dist[to] = dist[q[i]] + 1; q.push_back(to); }
  }
  CHECK(int(q.size()) == n, "%s: %d of %d cells reached", what, int(q.size()), n);
  if (perfect) CHECK(doors == 2 * (n - 1), "%s: %d doors for %d cells", what, doors / 2, n);
  CHECK(d.goal != d.start && dist[d.goal] == dist[q.back()], "%s: goal is not the farthest cell", what);
  CHECK(int(r.m.wayLength()) == dist[d.goal], "%s: way %u, should be %d", what, r.m.wayLength(), dist[d.goal]);
}

static float depth(const Maze &m) {   // how deep the ball is in a wall
  float worst = 0;
  const float x = m.hd->x, y = m.hd->y, r = m.ballRadius();
  for (int j = int(y) - 5; j <= int(y) + 5; j++) for (int i = int(x) - 5; i <= int(x) + 5; i++) if (m.isWall(i, j)) {
    const float px = x < i ? i : x > i + 1 ? i + 1 : x, py = y < j ? j : y > j + 1 ? j + 1 : y;
    const float d = r - sqrtf((x - px) * (x - px) + (y - py) * (y - py));
    if (d > worst) worst = d;
  }
  return worst;
}

static void picture(const Maze &m, int w, int h) {   // reads every pixel, for the sanitizers
  volatile unsigned sum = 0;
  bool walls;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) sum = sum + m.isWall(x, y) + m.trailAt(x, y) + m.goalAt(x, y) + m.ballAt(x, y) + m.ringAt(x, y, walls);
}

int main() {
  static const int sizes[][2] = { {64,32}, {64,64}, {32,64}, {128,64}, {16,16}, {8,8}, {8,32}, {5,5}, {3,5}, {5,3}, {33,17}, {255,255}, {255,3} };
  for (auto &s : sizes) for (int c = 0; c <= 9; c++) {
    if (s[0] == 255 && s[1] == 255 && c < 7) { if (c != 2) continue; }
    char what[64];
    snprintf(what, sizeof(what), "%dx%d corridor %d", s[0], s[1], c);
    for (float loops : { 0.0f, 0.4f, 1.0f }) {
      Rig r(s[0], s[1]);
      CHECK(r.attach(c, loops, 77 + c), "%s: not fresh", what);
      structure(r, what, loops == 0.0f);
      picture(r.m, r.w, r.h);
      // any tilt, speed and bounce
      float gx = 0, gy = 0, worst = 0, sumBounce = rf(0, 1);
      for (int i = 0; i < 1500; i++) {
        CHECK(!r.attach(c, loops), "%s: state lost", what);
        if (i % 20 == 0) { gx = rf(-1.5f, 1.5f); gy = rf(-1.5f, 1.5f); }
        r.m.step({ rf(0.004f, 0.08f), gx, gy, 2.0f, sumBounce, loops });
        const float d = depth(r.m);
        if (d > worst) worst = d;
        if (i % 300 == 0) picture(r.m, r.w, r.h);
      }
      CHECK(worst < 0.05f, "%s: ball %.3f deep in a wall", what, worst);
      CHECK(r.m.hd->x > 1 && r.m.hd->y > 1 && r.m.hd->x < r.w - 1 && r.m.hd->y < r.h - 1, "%s: ball left the panel", what);
    }
  }
  // brought to the goal by tilt alone, at every frame time and force that the sliders can give
  for (auto &s : sizes) {
    if (s[0] == 255) continue;
    for (int c = 2; c <= 8; c++) for (float dt : { 0.005f, 0.023f, 0.08f }) for (float force : { 0.15f, 1.0f, 1.85f }) {
      Rig r(s[0], s[1]);
      float t = 0, slowest = 0, last = 0;
      unsigned solved = 0, cells = 0;
      r.attach(c, 0.2f, 9 + c);
      cells = r.m.wayLength();
      for (; t < 4000 && solved < 3; t += dt) {
        r.attach(c, 0.2f);
        float gx, gy;
        r.m.autopilot(gx, gy);
        r.m.step({ dt, gx, gy, force, 0.3f, 0.2f });
        if (r.m.hd->solved != solved) { solved = r.m.hd->solved; slowest = fmaxf(slowest, (t - last) / cells); last = t; }
        if (r.m.hd->phase == GROW) cells = r.m.wayLength();
      }
      CHECK(solved == 3, "%dx%d corridor %d dt %.3f force %.2f: %u solved", s[0], s[1], c, dt, force, solved);
      if (s[0] == 64 && dt == 0.023f && (c == 3 || c == 8)) printf("%dx%d corridor %d force %.2f: 3 mazes in %.0f s\n", s[0], s[1], c, force, t);
    }
  }
  // a broken reading, a new corridor width in mid game, "New maze" at any moment
  {
    Rig r(64, 32);
    for (int i = 0; i < 20000; i++) {
      r.attach(i / 97 % 10, 0.5f);
      if (i % 61 == 0) r.m.again(rf(0, 1));
      const float n = i % 7 == 0 ? NAN : i % 11 == 0 ? INFINITY : rf(-9, 9);
      r.m.step({ i % 13 == 0 ? NAN : rf(-1, 1), n, rf(-1, 1), 1.0f, 0.3f, 0.5f });
      CHECK(r.m.hd->x == r.m.hd->x && depth(r.m) < 0.05f, "broken input: %f %f", r.m.hd->x, r.m.hd->y);
      if (bad > 20) break;
    }
  }
  // lies still on a table, rolls at a small tilt
  {
    for (float tilt : { 0.02f, 0.08f, 0.15f, 0.25f, 1.0f }) {
      float far = 0;
      for (int k = 0; k < 4; k++) {
        Rig r(64, 32);
        r.attach(3, 0);   // the same maze for all four ways, one of them is open
        while (r.m.hd->phase != PLAY) r.m.step({ 0.02f, 0, 0, 1, 0.3f, 0 });
        const float x = r.m.hd->x, y = r.m.hd->y;
        for (int i = 0; i < 25; i++) r.m.step({ 0.02f, k == 0 ? tilt : k == 1 ? -tilt : 0, k == 2 ? tilt : k == 3 ? -tilt : 0, 1, 0.3f, 0 });
        far = fmaxf(far, hypotf(r.m.hd->x - x, r.m.hd->y - y));
      }
      printf("tilt %.2f g: %.1f pixels in half a second\n", tilt, far);
      CHECK(tilt < DEAD_G ? far < 0.01f : far > 0.3f, "tilt %.2f moves the ball %.2f", tilt, far);
    }
  }
  // lies still against the walls when the tilt is steady, also with all sliders at the top
  for (int c : { 2, 3, 8 }) for (float dt : { 0.024f, 0.048f }) for (float force : { 1.0f, 1.85f }) for (float b : { 0.3f, 0.85f }) for (int k = 0; k < 24; k++) {
    Rig r(64, 32);
    r.attach(c, 0.2f, 3 + k);
    const float gx = cosf(k * 0.2618f), gy = sinf(k * 0.2618f);
    float path = 0, x = 0, y = 0, x0 = 0, y0 = 0;   // creeping slowly one way is fine, to and fro is not
    for (int i = 0; i < 1400 && r.m.hd->solved == 0; i++) {
      r.m.step({ dt, gx, gy, force, b, 0.2f });
      if (i == 1200) { x0 = x = r.m.hd->x; y0 = y = r.m.hd->y; }
      if (i > 1200) { path += hypotf(r.m.hd->x - x, r.m.hd->y - y); x = r.m.hd->x; y = r.m.hd->y; }
    }
    const float swing = path - hypotf(x - x0, y - y0);
    CHECK(swing < 0.01f, "corridor %d dt %.3f force %.2f bounce %.2f: trembles by %.2f", c, dt, force, b, swing);
  }
  for (auto &s : { std::pair<int,int>{2,2}, {64,1}, {1,64}, {4,3} }) CHECK(Maze::stateSize(s.first, s.second) == 0, "%dx%d should be too small", s.first, s.second);
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
