#pragma once
/*
 * The wooden labyrinth game: roll the ball to the goal past the holes. A ball that falls into a
 * hole comes back at the start of the same board; every board solved brings one with more holes.
 *
 * Walls, ball, way finding and the change from one board to the next come from maze_core.h, the
 * state too: a board takes the same memory as a maze. What is different here: far fewer walls,
 * a smaller ball, and holes in cells beside the shortest way. That way itself never has a hole,
 * so every board can be solved.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 */
#include "maze_core.h"

namespace tiltmaze {

constexpr float DROP_TIME = 0.5f;   // seconds for the ball to disappear in the hole
constexpr float BACK_TIME = 0.5f;   // and to appear at the start again

// Params::loops means here: at least this share of the walls that a maze would have is missing
class Board : public Maze {
  public:
    Board() { magic = 0x484F4C31; plump = 0.36f; posts = false; careful = true; vary = true; }

    unsigned level() const { return hd->solved + 1; }

    // Holes on a level: always more than on the one before, until half of the cells have one.
    // The second limit is what the shortest way leaves free on a board without walls.
    static unsigned holesFor(unsigned level, int nx, int ny) {
      const unsigned n = nx * ny, half = n / 2, room = (nx - 1) * (ny - 1), most = half < room ? half : room;
      const unsigned more = n < 25 ? 1 : n / 25;
      return level > most / more ? most : level * more;
    }
    unsigned holes() const { return holesFor(level(), hd->nx, hd->ny); }

    // A new game: level 1, with the ball where it is
    void again(float open) override {
      hd->solved = 0;
      hd->falls  = 0;
      Maze::again(open);
    }

    void step(const Params &p) override {
      if (hd->phase != FALL) { Maze::step(p); return; }
      const float dt = frame(p.dt);
      const bool dropping = hd->clock < DROP_TIME;
      hd->clock += dt;
      if (hd->clock < DROP_TIME) {
        settle(cellAt(hd->x, hd->y), dt * 12.0f);   // slides into the middle of the hole
      } else if (dropping) {
        toStart();
      } else if (hd->clock >= DROP_TIME + BACK_TIME) {
        hd->phase = PLAY;
        hd->clock = 0.0f;
      }
    }

    // ---- what the picture is made of, besides the walls, the goal and the ring of the maze ----

    // How much of a pixel the ball covers, 0..255. It shrinks into a hole and grows at the start.
    // more: how many pixels larger, for its shadow
    uint8_t ballAt(int x, int y, float more = 0.0f) const {
      if (hd->phase != FALL) return discAt(x, y, hd->x, hd->y, radius + more);
      const float k = hd->clock < DROP_TIME ? 1.0f - hd->clock / DROP_TIME : (hd->clock - DROP_TIME) / BACK_TIME;
      return k <= 0.0f ? 0 : uint8_t(discAt(x, y, hd->x, hd->y, (radius + more) * k) * (k < 1.0f ? k : 1.0f));
    }

    // How much of a pixel is hole, 0..255
    uint8_t holeAt(int x, int y) const {
      const int cx = column(x), cy = row(y);
      if (cx >= hd->nx || cy >= hd->ny || !(cell[cy * hd->nx + cx] & HOLE)) return 0;
      if (lineX(cx) == x || lineY(cy) == y) return 0;
      return discAt(x, y, middleX(cx), middleY(cy), holeRadius());
    }

    // The grain of the wood, 0..255: streaks along x, about two pixels thick
    static uint8_t grainAt(int x, int y) {
      const int u = x * 13, v = y * 150 + (x * y >> 2), fu = u & 255, fv = v & 255;
      const int a = knot(u >> 8, v >> 8) * (256 - fu) + knot((u >> 8) + 1, v >> 8) * fu;
      const int b = knot(u >> 8, (v >> 8) + 1) * (256 - fu) + knot((u >> 8) + 1, (v >> 8) + 1) * fu;
      return (a * (256 - fv) + b * fv) >> 16;
    }

    // The line from the start to the goal, one pixel wide. Not for walls
    bool lineAt(int x, int y) const {
      const int cx = column(x), cy = row(y);
      if (cx >= hd->nx || cy >= hd->ny) return false;
      const int c = cy * hd->nx + cx, mx = int(middleX(cx)), my = int(middleY(cy));
      if (!(cell[c] & ROUTE)) return false;
      if (x == mx) return y == my || joined(c, y > my ? 1 : 3);
      return y == my && joined(c, x > mx ? 0 : 2);
    }

    float holeRadius() const { return 0.25f + 0.4f * narrow; }   // more than the ball can keep away from the middle of a corridor
    bool  isHole(int c) const { return cell[c] & HOLE; }

  protected:
    // The ball falls as soon as its middle is past the edge
    bool trap(int c) override {
      if (!(cell[c] & HOLE)) return false;
      const float dx = hd->x - middleX(c % hd->nx), dy = hd->y - middleY(c / hd->nx);
      if (dx * dx + dy * dy >= holeRadius() * holeRadius()) return false;
      hd->phase = FALL;
      hd->clock = 0.0f;
      if (hd->falls < 65535) hd->falls++;
      hd->u = hd->v = 0.0f;
      return true;
    }

    void build(int start, float open) override {
      dig(start);
      thin(open);
      aim(start);
      const unsigned wanted = holes();
      // a long winding way can leave too few cells for the holes: fewer walls make it shorter
      for (float more = 0.25f; mark() < wanted && more < 1.1f; more += 0.25f) { thin(more); aim(start); }
      drill(wanted);
      flood(hd->goal);   // the way for Demo, now around the holes
      mark();            // it can be another one, just as short
      begin();
    }

  private:
    // A random number for each point of a grid, always the same one
    static int knot(uint32_t x, uint32_t y) {
      uint32_t r = x * 0x27D4EB2Du ^ y * 0xB5297A4Du;
      r ^= r >> 15; r *= 0x92C3412Bu; r ^= r >> 13;
      return r & 255;
    }

    // Takes away a share of the walls that are left
    void thin(float share) {
      for (int c = 0; c < hd->nx * hd->ny; c++) for (int d = 0; d < 2; d++)
        if (inside(c, d) && !isOpen(c, d) && dice(1000) < share * 1000.0f) open(c, d);
    }

    // Marks the way from the start to the goal, returns the number of cells beside it
    unsigned mark() {
      const int n = hd->nx * hd->ny;
      for (int c = 0; c < n; c++) cell[c] &= ~ROUTE;
      unsigned beside = n;
      for (int c = hd->start; ; c = next(c, (cell[c] >> WAY) & 3)) {
        cell[c] |= ROUTE;
        beside--;
        if (c == hd->goal) return beside;
      }
    }

    // Does the line go on from this cell to the next? The way is a shortest one, so two of its cells
    // with a door between them always follow each other
    bool joined(int c, int d) const { return isOpen(c, d) && (cell[next(c, d)] & ROUTE); }

    // A hole next to the way is what makes the game, one next to the start is a nuisance
    int worth(int c) const {
      int best = 1;
      for (int d = 0; d < 4; d++) if (isOpen(c, d)) {
        const int to = next(c, d);
        if (to == hd->start) return 0;
        if (cell[to] & ROUTE) best = 2;
      }
      return best;
    }

    void drill(unsigned count) {
      unsigned left = 0;
      for (int c = 0; c < hd->nx * hd->ny; c++) if (!(cell[c] & ROUTE)) queue[left++] = c;
      for (; count > 0 && left > 0; count--) {
        unsigned pick = dice(left);
        for (int i = 0; i < 2; i++) {
          const unsigned other = dice(left);
          if (worth(queue[other]) > worth(queue[pick])) pick = other;
        }
        cell[queue[pick]] |= HOLE;
        queue[pick] = queue[--left];
      }
    }
};

}  // namespace tiltmaze
