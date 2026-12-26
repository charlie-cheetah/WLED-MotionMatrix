// Checks of the board with holes: every level has more holes than the one before, the way to the goal
// never has one, a ball that falls comes back at the start of the same board, Demo gets through,
// broken input does no harm. Walls and ball are those of the maze, see maze_test.cpp.
#include "../holes_core.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
using namespace tiltmaze;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }

struct Rig {
  int w, h; size_t size; std::vector<uint32_t> mem; Board m;
  Rig(int w_, int h_) : w(w_), h(h_), size(Maze::stateSize(w_, h_)), mem(size / 4 + 1) {}
  bool attach(int c, float open, uint32_t seed = 5) { return m.attach((uint8_t *)mem.data(), w, h, c, open, seed); }
  void toLevel(unsigned level, float open) {   // as if the one before had just been solved
    m.hd->solved = level - 1;
    m.hd->phase  = WON;
    m.hd->clock  = 1000.0f;
    m.step({ 0.02f, 0, 0, 1, 0.3f, open });
    CHECK(m.hd->phase == GROW && m.level() == level, "level %u was not built", level);
  }
  void grow(float open) { for (int i = 0; i < 5000 && m.hd->phase != PLAY; i++) m.step({ 0.02f, 0, 0, 1, 0.3f, open }); }
  unsigned count() const { unsigned n = 0; for (int c = 0; c < m.hd->nx * m.hd->ny; c++) n += m.isHole(c); return n; }
  std::string look() const {   // walls, holes, line and goal, all that must survive a fall
    std::string s;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) s += m.isWall(x, y) ? '#' : m.goalAt(x, y) ? 'G' : m.holeAt(x, y) > 127 ? 'O' : m.lineAt(x, y) ? '+' : ' ';
    return s;
  }
};

// Can the goal be reached without a hole, and as fast as with none?
static void structure(const Rig &r, const char *what) {
  const Maze::Header &d = *r.m.hd;
  const int n = d.nx * d.ny;
  int len[2] = { -1, -1 };
  for (int k = 0; k < 2; k++) {
    std::vector<int> dist(n, -1), q{ d.start };
    dist[d.start] = 0;
    for (size_t i = 0; i < q.size(); i++) for (int j = 0; j < 4; j++) if (r.m.isOpen(q[i], j)) {
      const int to = r.m.next(q[i], j);
      CHECK(to >= 0 && to < n, "%s: door to nowhere", what);
      if (dist[to] < 0 && !(k && r.m.isHole(to))) { dist[to] = dist[q[i]] + 1; q.push_back(to); }
    }
    if (k == 0) CHECK(int(q.size()) == n, "%s: %d of %d cells reached", what, int(q.size()), n);
    len[k] = dist[d.goal];
  }
  CHECK(d.goal != d.start && len[0] == len[1] && int(r.m.wayLength()) == len[1], "%s: way %u, %d with and %d without holes", what, r.m.wayLength(), len[1], len[0]);
  CHECK(!r.m.isHole(d.start) && !r.m.isHole(d.goal), "%s: hole at the start or goal", what);
}

// The line has to run from the start to the goal without a gap, not over a hole or a wall
static void line(const Rig &r, const char *what) {
  const Maze::Header &d = *r.m.hd;
  std::vector<int> on;
  for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) if (r.m.lineAt(x, y)) {
    on.push_back(y * r.w + x);
    CHECK(!r.m.isWall(x, y) && (r.m.holeAt(x, y) == 0), "%s: line over a wall or hole at %d,%d", what, x, y);
  }
  std::vector<char> seen(r.w * r.h, 1);
  for (int i : on) seen[i] = 0;
  const int first = int(d.y) * r.w + int(d.x);   // the ball is at the start
  CHECK(seen[first] == 0, "%s: line does not begin at the ball", what);
  std::vector<int> q{ first };
  seen[first] = 1;
  bool goal = false;
  for (size_t i = 0; i < q.size(); i++) {
    const int x = q[i] % r.w, y = q[i] / r.w;
    goal |= r.m.goalAt(x, y);
    for (int k = 0; k < 4; k++) { const int j = (y + DY[k]) * r.w + x + DX[k]; if (!seen[j]) { seen[j] = 1; q.push_back(j); } }
  }
  CHECK(goal && q.size() == on.size(), "%s: line has gaps (%d of %d pixels)", what, int(q.size()), int(on.size()));
}

static float depth(const Board &m) {
  float worst = 0;
  const float x = m.hd->x, y = m.hd->y, r = m.ballRadius();
  for (int j = int(y) - 5; j <= int(y) + 5; j++) for (int i = int(x) - 5; i <= int(x) + 5; i++) if (m.isWall(i, j)) {
    const float px = x < i ? i : x > i + 1 ? i + 1 : x, py = y < j ? j : y > j + 1 ? j + 1 : y;
    worst = fmaxf(worst, r - hypotf(x - px, y - py));
  }
  return worst;
}

static void picture(const Rig &r) {   // reads every pixel, for the sanitizers
  volatile unsigned sum = 0;
  bool there;
  for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) sum = sum + r.m.isWall(x, y) + r.m.lineAt(x, y) + r.m.goalAt(x, y) + r.m.ballAt(x, y) + r.m.holeAt(x, y) + r.m.ringAt(x, y, there);
}

int main(int argc, char **argv) {
  const int part = argc > 1 ? atoi(argv[1]) : -1;   // 0..3 = only this part
  static const int sizes[][2] = { {64,64}, {64,32}, {32,64}, {128,64}, {32,32}, {16,16}, {8,8}, {8,32}, {5,5}, {3,5}, {5,3}, {33,17}, {255,255}, {255,3} };
  // levels
  if (part < 0 || part == 0) for (auto &s : sizes) for (int c = 2; c <= 8; c++) for (float open : { 0.0f, 0.58f, 1.0f }) {
    if (s[0] == 255 && s[1] == 255 && c < 7) continue;
    char what[80];
    Rig r(s[0], s[1]);
    CHECK(r.attach(c, open, 77 + c), "not fresh");
    unsigned last = 0;
    const int nx = r.m.hd->nx, ny = r.m.hd->ny, half = nx * ny / 2, room = (nx - 1) * (ny - 1);
    const unsigned most = half < room ? half : room;
    for (unsigned level = 1; level <= 30; level++) {
      if (level > 1) r.toLevel(level, open);
      snprintf(what, sizeof(what), "%dx%d corridor %d open %.2f level %u", s[0], s[1], c, open, level);
      const unsigned n = r.count();
      CHECK(n == r.m.holes(), "%s: %u holes, should be %u", what, n, r.m.holes());
      CHECK(n > last || (n == most && last == most), "%s: %u holes after %u", what, n, last);
      last = n;
      structure(r, what);
      line(r, what);
      picture(r);
    }
    if (s[0] == 64 && open == 0.58f && (c == 5 || c == 2 || c == 8)) {
      printf("%dx%d corridor %d: %dx%d cells, holes", s[0], s[1], c, nx, ny);
      for (unsigned l = 1; l <= 16; l++) printf(" %u", Board::holesFor(l, nx, ny));
      printf("\n");
    }
    for (unsigned l : { 1000u, 4000000000u, 4294967295u }) CHECK(Board::holesFor(l, nx, ny) == most, "level %u", l);
  }
  // a fall: same board, same level, ball back at the start, then the game goes on
  unsigned falls = 0;
  if (part < 0 || part == 1) for (auto &s : sizes) for (int c = 2; c <= 8; c++) for (float open : { 0.0f, 0.58f, 1.0f }) {
    if (s[0] == 255) continue;
    char what[80];
    snprintf(what, sizeof(what), "%dx%d corridor %d open %.2f", s[0], s[1], c, open);
    Rig r(s[0], s[1]);
    r.attach(c, open, 7 + c);
    r.toLevel(5, open);
    r.grow(open);
    float gx = 0, gy = 0;
    std::string before = r.look();
    for (int i = 0; i < 6000; i++) {
      CHECK(!r.attach(c, open), "%s: state lost", what);
      if (i % 20 == 0) { gx = rf(-1.5f, 1.5f); gy = rf(-1.5f, 1.5f); }
      const unsigned f = r.m.hd->falls, solved = r.m.hd->solved;
      const float dt = rf(0.004f, 0.08f);
      r.m.step({ dt, gx, gy, 2.0f, 0.4f, open });
      CHECK(depth(r.m) < 0.05f, "%s: ball %.3f deep in a wall", what, depth(r.m));
      if (r.m.hd->solved != solved) { r.grow(open); before = r.look(); continue; }
      if (r.m.hd->phase == PLAY) {   // never over a hole while playing
        const int x = int(r.m.hd->x), y = int(r.m.hd->y);
        const bool in = r.m.holeAt(x, y) == 255 && hypotf(x + 0.5f - r.m.hd->x, y + 0.5f - r.m.hd->y) < 0.3f && r.m.holeRadius() > 1.5f;
        CHECK(!in, "%s: ball rolls over a hole", what);
      }
      if (r.m.hd->falls == f) continue;
      falls++;
      bool drawn = false;   // the picture has to show a hole within a pixel of the ball
      const int px = int(r.m.hd->x), py = int(r.m.hd->y);
      for (int y = py - 1; y <= py + 1; y++) for (int x = px - 1; x <= px + 1; x++)
        drawn |= r.m.holeAt(x, y) && hypotf(x + 0.5f - r.m.hd->x, y + 0.5f - r.m.hd->y) < 1.0f;
      CHECK(r.m.hd->falls == f + 1 && r.m.hd->phase == FALL && drawn, "%s: strange fall", what);
      float t = 0;
      int lastSize = 0;
      bool back = false;
      while (r.m.hd->phase == FALL && t < 5) {
        r.m.step({ dt, gx, gy, 2.0f, 0.4f, open });
        t += dt;
        int size = 0;
        for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) size += r.m.ballAt(x, y);
        if (r.m.hd->clock >= DROP_TIME && !back) { back = true; CHECK(lastSize < 300, "%s: ball still %d large before it leaves the hole", what, lastSize); CHECK(r.look() == before, "%s: another board after the fall", what); }
        lastSize = size;
      }
      CHECK(back && r.m.hd->phase == PLAY && t > 0.8f && t < 1.3f, "%s: fall takes %.2f s", what, t);
      CHECK(r.m.hd->u == 0 && r.m.hd->v == 0, "%s: ball comes back rolling", what);
      const int at = int(r.m.hd->y) * r.w + int(r.m.hd->x);
      CHECK(before[at] == '+' && depth(r.m) < 0.01f, "%s: ball not back at the start", what);
      CHECK(r.m.hd->solved == solved, "%s: level changed by a fall", what);
    }
  }
  if (part < 0 || part == 1) printf("%u falls checked\n", falls);
  CHECK((part >= 0 && part != 1) || falls > 1000, "too few falls to say anything");
  // Demo gets through, at every frame time and force that the sliders can give
  if (part < 0 || part == 2) for (auto &s : sizes) {
    if (s[0] == 255) continue;
    for (int c = 2; c <= 8; c++) for (float open : { 0.0f, 0.58f, 1.0f }) for (float dt : { 0.005f, 0.023f, 0.08f }) for (float force : { 0.15f, 1.0f, 1.85f }) {
      Rig r(s[0], s[1]);
      float t = 0;
      r.attach(c, open, 9 + c);
      for (; t < 40000 && r.m.hd->solved < 15; t += dt) {
        r.attach(c, open);
        float gx, gy;
        r.m.autopilot(gx, gy, force);
        r.m.step({ dt, gx, gy, force, 0.3f, open });
      }
      CHECK(r.m.hd->solved == 15, "%dx%d corridor %d open %.2f dt %.3f force %.2f: Demo got to level %u with %u falls", s[0], s[1], c, open, dt, force, r.m.level(), r.m.hd->falls);
      CHECK(r.m.hd->falls <= 3, "%dx%d corridor %d open %.2f dt %.3f force %.2f: Demo fell %u times in 15 levels", s[0], s[1], c, open, dt, force, r.m.hd->falls);
      if (s[0] == 64 && dt == 0.023f && open == 0.58f && (c == 5 || c == 8)) printf("%dx%d corridor %d force %.2f: Demo solves 15 levels in %.0f s with %u falls\n", s[0], s[1], c, force, t, r.m.hd->falls);
    }
  }
  // put anywhere on the board, Demo finds its way too, if need be through a hole
  if (part < 0 || part == 3) for (int k = 0; k < 400; k++) {
    Rig r(64, 64);
    r.attach(2 + k % 7, 0.58f, 100 + k);
    r.toLevel(1 + k % 14, 0.58f);
    r.grow(0.58f);
    for (int i = 0; i < 100; i++) r.m.step({ 0.02f, rf(-1, 1), rf(-1, 1), 1.0f, 0.5f, 0.58f });
    const unsigned solved = r.m.hd->solved;
    float t = 0, gx, gy;
    for (; t < 200 && r.m.hd->solved == solved; t += 0.02f) { r.m.autopilot(gx, gy); r.m.step({ 0.02f, gx, gy, 1.0f, 0.3f, 0.58f }); }
    CHECK(t < 200, "Demo is stuck, corridor %d, seed %d", 2 + k % 7, 100 + k);
  }
  // also without any walls the way is not the same on every level
  if (part < 0 || part == 3) {
    Rig r(64, 64);
    r.attach(5, 1.0f);
    std::vector<std::string> seen;
    for (int level = 1; level <= 40; level++) {
      if (level > 1) r.toLevel(level, 1.0f);
      std::string way;
      for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) way += r.m.lineAt(x, y) ? '+' : ' ';
      bool is = false;
      for (auto &s : seen) is |= s == way;
      if (!is) seen.push_back(way);
    }
    CHECK(seen.size() > 25, "only %d different ways on 40 levels without walls", int(seen.size()));
  }
  // "New game" starts at level 1, another corridor width keeps the level
  if (part < 0 || part == 3) {
    Rig r(64, 64);
    r.attach(5, 0.58f);
    r.toLevel(6, 0.58f);
    r.m.hd->falls = 4;
    CHECK(r.attach(3, 0.58f) && r.m.level() == 6 && r.m.hd->falls == 4 && r.count() == r.m.holes(), "level lost with the corridor width");
    r.m.again(0.58f);
    CHECK(r.m.level() == 1 && r.m.hd->falls == 0 && r.count() == r.m.holes(), "New game does not start at level 1");
    // the memory of a maze is not taken for a board
    Maze maze;
    CHECK(maze.attach((uint8_t *)r.mem.data(), 64, 64, 3, 0.2f, 5) && r.attach(3, 0.58f), "maze and board mixed up");
  }
  // a broken reading, a new corridor width in mid game, "New game" at any moment
  if (part < 0 || part == 3) {
    Rig r(64, 32);
    for (int i = 0; i < 40000 && bad < 20; i++) {
      r.attach(i / 97 % 10, 0.5f);
      if (i % 61 == 0) r.m.again(rf(0, 1));
      const float n = i % 7 == 0 ? NAN : i % 11 == 0 ? INFINITY : rf(-9, 9);
      r.m.step({ i % 13 == 0 ? NAN : rf(-1, 1), n, rf(-1, 1), 1.0f, 0.3f, i % 17 == 0 ? NAN : 0.5f });
      CHECK(r.m.hd->x == r.m.hd->x && depth(r.m) < 0.05f, "broken input: %f %f", r.m.hd->x, r.m.hd->y);
      if (i % 10 == 0) picture(r);
    }
  }
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
