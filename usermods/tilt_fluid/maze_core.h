#pragma once
/*
 * A maze with a rolling ball for small LED matrices.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * Walls are one pixel thick and stand on lines between the cells. The lines are spread over
 * the whole panel, so corridors can differ by one pixel in width. The ball is a circle with a
 * position in fractions of a pixel. When it reaches the goal, a ring wipes the walls away and
 * the next maze grows around the ball, with the goal in the cell that is farthest to reach.
 *
 * The board with holes (holes_core.h) is built on this maze and overrides the virtual functions.
 *
 * y grows DOWN, like the screen. The state survives between frames and holds no pointers,
 * because WLED copies effect data with memcpy.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

namespace tiltmaze {

constexpr uint32_t MAGIC        = 0x4D415A31;
constexpr int      MIN_CORRIDOR = 2;       // pixels; only panels too small for that get 1
constexpr int      MAX_CORRIDOR = 8;
constexpr float    DEAD_G       = 0.09f;   // room for the offset of the sensor: the test board read up to 0.08 g lying flat
constexpr float    STEP         = 0.2f;    // longest move between two looks at the walls, pixels

struct Params {
  float dt;       // seconds
  float gx, gy;   // pull along the panel, in g
  float force;    // 1 = normal
  float bounce;   // 0 = dead stop at a wall, 1 = keeps its speed
  float loops;    // share of the dead ends that get a second way out, used for the next maze
};

enum Phase : uint8_t { PLAY, WON, GROW, FALL };   // FALL: only on the board with holes

// The four ways out of a cell: right, down, left, up. Outside the class, C++11 needs no definition there
constexpr int8_t DX[4] = { 1, 0, -1, 0 }, DY[4] = { 0, 1, 0, -1 };

class Maze {
  public:
    struct Header {
      uint32_t magic;
      uint16_t w, h, nx, ny;
      uint32_t rng;
      uint32_t lastMs;      // owned by the caller
      float    stepMs;      // owned by the caller
      uint32_t again;       // owned by the caller
      uint32_t solved;      // mazes finished since the effect started
      float    x, y, u, v;  // ball: pixels and pixels per second
      float    clock;       // seconds in this phase
      uint16_t start, goal; // cells
      uint8_t  corridor;    // as asked for
      uint8_t  phase;
      uint16_t falls;       // balls lost, only on the board with holes
    };

    // Number of cells; false if the panel is too small for a maze
    static bool layout(int w, int h, int corridor, int &nx, int &ny) {
      if (corridor < 1) corridor = 1;
      if (corridor > MAX_CORRIDOR) corridor = MAX_CORRIDOR;
      for (int c = corridor; c >= 1; c--) {
        nx = (w - 1) / (c + 1); ny = (h - 1) / (c + 1);
        if (nx >= 2 && ny >= 2) return true;
      }
      nx = (w - 1) / 2; ny = (h - 1) / 2;
      return nx >= 1 && ny >= 1 && nx * ny >= 2;
    }

    // Bytes for any corridor width on this panel, 0 if it is too small
    static size_t stateSize(int w, int h) {
      int nx, ny;
      if (!layout(w, h, MIN_CORRIDOR, nx, ny)) return 0;
      return sizeof(Header) + size_t(nx) * ny * (sizeof(uint16_t) + 1);
    }

    Header *hd = nullptr;

    // Call on every frame, only if stateSize() is not 0. Returns true if a first maze was made.
    bool attach(uint8_t *state, int w, int h, int corridor, float loops, uint32_t seed) {
      if (corridor < MIN_CORRIDOR) corridor = MIN_CORRIDOR;
      if (corridor > MAX_CORRIDOR) corridor = MAX_CORRIDOR;
      int nx, ny;
      layout(w, h, corridor, nx, ny);
      hd    = reinterpret_cast<Header *>(state);
      queue = reinterpret_cast<uint16_t *>(state + sizeof(Header));
      cell  = reinterpret_cast<uint8_t *>(queue + nx * ny);
      const bool fresh = hd->magic != magic || hd->w != w || hd->h != h || hd->nx != nx || hd->ny != ny;
      if (fresh) {
        const bool known = hd->magic == magic;
        const uint32_t solved = known ? hd->solved : 0;
        const uint16_t falls  = known ? hd->falls : 0;
        memset(hd, 0, sizeof(Header));
        hd->magic = magic;
        hd->w = w; hd->h = h; hd->nx = nx; hd->ny = ny;
        hd->rng = seed | 1;
        hd->solved = solved;
        hd->falls = falls;
      }
      hd->corridor = corridor;
      const float cw = float(w - 1) / nx, ch = float(h - 1) / ny;
      pitch  = cw < ch ? cw : ch;
      narrow = (w - 1) / nx < (h - 1) / ny ? (w - 1) / nx - 1 : (h - 1) / ny - 1;
      radius = narrow * plump;
      if (radius < 0.42f) radius = 0.42f;
      if (fresh) build(0, loops);
      return fresh;
    }

    // Another maze, with the ball where it is
    virtual void again(float loops) { build(cellAt(hd->x, hd->y), loops); }

    virtual void step(const Params &p) {
      const float dt = frame(p.dt);
      hd->clock += dt;
      const float reach = sqrtf(float(hd->w) * hd->w + float(hd->h) * hd->h);
      if (hd->phase != PLAY) {
        // the ball settles in the middle of its cell while the walls change
        const int c = cellAt(hd->x, hd->y);
        settle(c, dt * 8.0f);
        hd->u = hd->v = 0.0f;
        if (hd->phase == WON && ring() > reach + 4.0f) build(c, p.loops);
        else if (hd->phase == GROW && ring() > reach)  { hd->phase = PLAY; hd->clock = 0.0f; }
        return;
      }

      float gx = p.gx, gy = p.gy;
      if (!(gx > -8.0f && gx < 8.0f) || !(gy > -8.0f && gy < 8.0f)) gx = gy = 0.0f;   // broken input
      const float g = sqrtf(gx * gx + gy * gy);
      float grav = 0.0f;   // speed that gravity adds in this step
      if (g > DEAD_G) {
        // a small tilt of a panel lying flat has to be enough, a panel standing up must not be too fast
        const float a = 1.35f * (g - DEAD_G) / (0.35f + g - DEAD_G) * 26.0f * pitch * p.force / g;
        grav = g * a * dt;
        hd->u += gx * a * dt; hd->v += gy * a * dt;
      }
      const float roll = g > DEAD_G ? 0.7f : 3.0f;
      hd->u *= 1.0f - roll * dt; hd->v *= 1.0f - roll * dt;
      const float s = sqrtf(hd->u * hd->u + hd->v * hd->v), most = 20.0f * pitch;
      if (s > most) { hd->u *= most / s; hd->v *= most / s; }

      const float reached = narrow > 1 ? narrow * 0.5f : 0.9f;   // in cells this small the ball can lie 0.82 off the middle
      const int n = int((s < most ? s : most) * dt / STEP) + 1;
      for (int i = 0; i < n; i++) {
        hd->x += hd->u * dt / n;
        hd->y += hd->v * dt / n;
        collide(p.bounce, grav);
        const int c = cellAt(hd->x, hd->y);
        cell[c] |= TRAIL;
        if (trap(c)) break;
        const float dx = hd->x - middleX(hd->goal % hd->nx), dy = hd->y - middleY(hd->goal / hd->nx);
        if (c == hd->goal && dx * dx + dy * dy < reached * reached) {
          hd->phase = WON;
          hd->clock = 0.0f;
          hd->solved++;
          break;
        }
      }
    }

    // The tilt that a player who knows the way would use, in g
    void autopilot(float &gx, float &gy, float force = 1.0f) const {
      const float pace = careful && force < 1.0f ? force : 1.0f;
      const int c = cellAt(hd->x, hd->y), cx = c % hd->nx, cy = c / hd->nx;
      float tx = middleX(cx), ty = middleY(cy);
      if (c != hd->goal) {
        const int d = (cell[c] >> WAY) & 3;
        // into the middle of the corridor first, then on to the next cell
        const float off = d & 1 ? hd->x - tx : hd->y - ty, slack = 0.35f * (narrow * 0.5f - radius) + 0.1f;
        if (fabsf(off) < slack) { tx = middleX(cx + DX[d]); ty = middleY(cy + DY[d]); }
      }
      const float ex = tx - hd->x, ey = ty - hd->y, e = sqrtf(ex * ex + ey * ey);
      const float fast = 5.0f * pitch, want = e < 0.01f ? 0.0f : pace * (e * 5.0f < fast ? e * 5.0f : fast) / e;
      gx = (ex * want - hd->u) / pitch * 0.2f;
      gy = (ey * want - hd->v) / pitch * 0.2f;
      const float g = sqrtf(gx * gx + gy * gy);
      if (g > 0.5f) { gx *= 0.5f / g; gy *= 0.5f / g; }
      else if (g > 0.001f) { const float k = (g + DEAD_G) / g; gx *= k; gy *= k; }
    }

    // ---- what the picture is made of ----

    // Everything outside the panel is wall
    bool isWall(int x, int y) const {
      if (x <= 0 || y <= 0 || x >= hd->w - 1 || y >= hd->h - 1) return true;
      const int cx = column(x), cy = row(y);
      const bool onX = lineX(cx) == x, onY = lineY(cy) == y;
      if (onX && onY) return posts || !(cell[(cy - 1) * hd->nx + cx - 1] & RIGHT) || !(cell[cy * hd->nx + cx - 1] & RIGHT)
                                   || !(cell[(cy - 1) * hd->nx + cx - 1] & DOWN)  || !(cell[(cy - 1) * hd->nx + cx] & DOWN);
      if (onX) return !(cell[cy * hd->nx + cx - 1] & RIGHT);
      if (onY) return !(cell[(cy - 1) * hd->nx + cx] & DOWN);
      return false;
    }

    // Has the ball been here? Not for walls
    bool trailAt(int x, int y) const {
      const int cx = column(x), cy = row(y), i = cy * hd->nx + cx;
      if (cx >= hd->nx || cy >= hd->ny || !(cell[i] & TRAIL)) return false;
      if (lineX(cx) == x) return cx > 0 && (cell[i - 1] & TRAIL);
      if (lineY(cy) == y) return cy > 0 && (cell[i - hd->nx] & TRAIL);
      return true;
    }

    bool goalAt(int x, int y) const {
      const int cx = hd->goal % hd->nx, cy = hd->goal / hd->nx;
      return x > lineX(cx) && x < lineX(cx + 1) && y > lineY(cy) && y < lineY(cy + 1);
    }

    // How much of a pixel the ball covers, 0..255
    uint8_t ballAt(int x, int y) const { return discAt(x, y, hd->x, hd->y, radius); }

    // The ring that wipes the old walls away and brings the new ones: strength 0..255 at a pixel,
    // and whether the walls of the maze are there
    uint8_t ringAt(int x, int y, bool &walls) const {
      walls = true;
      if (hd->phase == PLAY || hd->phase == FALL) return 0;
      const float dx = x + 0.5f - hd->x, dy = y + 0.5f - hd->y;
      const float d = sqrtf(dx * dx + dy * dy) - ring();   // below 0 = the ring has passed
      walls = (d < 0.0f) == (hd->phase == GROW);
      const float c = 1.0f - fabsf(d) / 3.0f;
      return c <= 0.0f ? 0 : uint8_t(c * 255.0f);
    }

    float ballRadius() const { return radius; }
    // Cells from the start to the goal along the shortest way
    unsigned wayLength() const {
      unsigned n = 0;
      for (int c = hd->start; c != hd->goal && n <= unsigned(hd->nx * hd->ny); n++) c = next(c, (cell[c] >> WAY) & 3);
      return n;
    }
    bool isOpen(int c, int d) const {
      const int x = c % hd->nx, y = c / hd->nx;
      switch (d) {
        case 0:  return cell[c] & RIGHT;
        case 1:  return cell[c] & DOWN;
        case 2:  return x > 0 && (cell[c - 1] & RIGHT);
        default: return y > 0 && (cell[c - hd->nx] & DOWN);
      }
    }
    int next(int c, int d) const { return c + DX[d] + DY[d] * hd->nx; }

  protected:
    // WAY = shift of the two bits that lead to the goal. HOLE and ROUTE: only on the board with holes
    enum : uint8_t { RIGHT = 1, DOWN = 2, SEEN = 4, TRAIL = 8, WAY = 4, HOLE = 64, ROUTE = 128 };

    // What the board with holes sets otherwise
    uint32_t magic = MAGIC;
    float    plump = 0.42f;   // radius of the ball, in corridors
    bool     careful = false; // does Demo roll slower when the tilt is weak, so that it can stop in time?
    bool     vary = false;    // is it left to chance which of several equally short ways is taken?
    bool     posts = true;    // is there a pixel of wall where four cells meet, also with no wall next to it?

    uint8_t  *cell;
    uint16_t *queue;
    float pitch = 4.0f, radius = 1.0f;
    int   narrow = 3;    // the narrowest corridor, pixels

    // Called for every bit of the way, with the cell of the ball: true if the ball is lost there
    virtual bool trap(int) { return false; }

    static float frame(float dt) { return dt > 0.0005f ? dt < 0.08f ? dt : 0.08f : 0.0005f; }

    // Brings the ball closer to the middle of a cell, k = 1: all the way
    void settle(int c, float k) {
      if (k > 1.0f) k = 1.0f;
      hd->x += (middleX(c % hd->nx) - hd->x) * k;
      hd->y += (middleY(c / hd->nx) - hd->y) * k;
    }

    // How much of a pixel a disc covers, 0..255
    static uint8_t discAt(int x, int y, float mx, float my, float r) {
      const float dx = x + 0.5f - mx, dy = y + 0.5f - my, far = r + 0.5f;
      if (dx > far || dx < -far || dy > far || dy < -far) return 0;
      const float c = far - sqrtf(dx * dx + dy * dy);
      return c <= 0.0f ? 0 : c >= 1.0f ? 255 : uint8_t(c * 255.0f);
    }

    uint32_t bits() {
      uint32_t r = hd->rng;
      r ^= r << 13; r ^= r >> 17; r ^= r << 5;
      return hd->rng = r;
    }
    unsigned dice(unsigned n) { return (bits() >> 8) % n; }

    int lineX(int i) const { return i * (hd->w - 1) / hd->nx; }
    int lineY(int i) const { return i * (hd->h - 1) / hd->ny; }
    // Last line at or before a pixel
    int column(int x) const { return ((x + 1) * hd->nx - 1) / (hd->w - 1); }
    int row(int y)    const { return ((y + 1) * hd->ny - 1) / (hd->h - 1); }
    float middleX(int cx) const { return 0.5f * (lineX(cx) + 1 + lineX(cx + 1)); }
    float middleY(int cy) const { return 0.5f * (lineY(cy) + 1 + lineY(cy + 1)); }

    int cellAt(float x, float y) const {
      int cx = x > 0.0f ? column(int(x)) : 0, cy = y > 0.0f ? row(int(y)) : 0;
      if (cx >= hd->nx) cx = hd->nx - 1;
      if (cy >= hd->ny) cy = hd->ny - 1;
      return cy * hd->nx + cx;
    }

    float ring() const { return hd->clock * (hd->w > hd->h ? hd->w : hd->h) * 1.3f; }

    bool inside(int c, int d) const {
      const int x = c % hd->nx + DX[d], y = c / hd->nx + DY[d];
      return x >= 0 && y >= 0 && x < hd->nx && y < hd->ny;
    }
    void open(int c, int d) {
      if (d == 0) cell[c] |= RIGHT;
      else if (d == 1) cell[c] |= DOWN;
      else if (d == 2) cell[c - 1] |= RIGHT;
      else cell[c - hd->nx] |= DOWN;
    }

    virtual void build(int start, float loops) {
      dig(start);
      // a second way out of some dead ends
      for (int c = 0; c < hd->nx * hd->ny; c++) {
        int shut[4], k = 0, ways = 0;
        for (int d = 0; d < 4; d++) {
          if (!inside(c, d)) continue;
          if (isOpen(c, d)) ways++; else shut[k++] = d;
        }
        if (ways == 1 && k > 0 && dice(1000) < loops * 1000.0f) open(c, shut[dice(k)]);
      }
      aim(start);
      begin();
    }

    // A maze with exactly one way between any two cells
    void dig(int start) {
      const int n = hd->nx * hd->ny;
      memset(cell, 0, n);
      // dig until stuck, then go back to the last cell that has a way on: long winding corridors
      int top = 0;
      queue[top++] = start;
      cell[start] |= SEEN;
      while (top > 0) {
        const int c = queue[top - 1];
        int ways[4], k = 0;
        for (int d = 0; d < 4; d++) if (inside(c, d) && !(cell[next(c, d)] & SEEN)) ways[k++] = d;
        if (k == 0) { top--; continue; }
        const int d = ways[dice(k)], to = next(c, d);
        open(c, d);
        cell[to] |= SEEN;
        queue[top++] = to;
      }
    }

    void aim(int start) {
      hd->start = start;
      hd->goal  = flood(start);   // the farthest cell
      flood(hd->goal);            // leaves in every cell the way to the goal
    }

    void toStart() {
      hd->x = middleX(hd->start % hd->nx);
      hd->y = middleY(hd->start / hd->nx);
      hd->u = hd->v = 0.0f;
    }

    void begin() {
      toStart();
      cell[hd->start] |= TRAIL;
      hd->phase = GROW;
      hd->clock = 0.0f;
    }

    // Visits all cells by distance and notes in each the way back. Returns the last one.
    // Holes are not entered; they, and cells that only a hole leads to, keep the way they had.
    int flood(int from) {
      const int n = hd->nx * hd->ny;
      for (int c = 0; c < n; c++) cell[c] &= ~(SEEN | TRAIL);
      int head = 0, tail = 0;
      queue[tail++] = from;
      cell[from] |= SEEN;
      while (head < tail) {
        const int c = queue[head++], turn = vary ? dice(4) : 0;
        for (int i = 0; i < 4; i++) {
          const int d = (i + turn) & 3;
          if (!isOpen(c, d)) continue;
          const int to = next(c, d);
          if (cell[to] & (SEEN | HOLE)) continue;
          cell[to] = (cell[to] & ~(3 << WAY)) | SEEN | (((d + 2) & 3) << WAY);
          queue[tail++] = to;
        }
      }
      return queue[tail - 1];
    }

    // Pushes the ball out of the walls, the deepest contact first
    void collide(float bounce, float grav) {
      for (int k = 0; k < 4; k++) {
        const int x0 = int(floorf(hd->x - radius)), x1 = int(floorf(hd->x + radius));
        const int y0 = int(floorf(hd->y - radius)), y1 = int(floorf(hd->y + radius));
        float best = radius * radius, nx = 0.0f, ny = 0.0f;
        for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
          if (!isWall(x, y)) continue;
          const float px = hd->x < x ? x : hd->x > x + 1 ? x + 1 : hd->x;
          const float py = hd->y < y ? y : hd->y > y + 1 ? y + 1 : hd->y;
          const float dx = hd->x - px, dy = hd->y - py, d = dx * dx + dy * dy;
          if (d < best) { best = d; nx = dx; ny = dy; }
        }
        if (best >= radius * radius - 1e-4f) return;
        const float d = sqrtf(best);
        if (d < 0.01f) {   // cannot happen with steps this short; back to the middle of the cell
          const int c = cellAt(hd->x, hd->y);
          hd->x = middleX(c % hd->nx); hd->y = middleY(c / hd->nx);
          hd->u = hd->v = 0.0f;
          return;
        }
        nx /= d; ny /= d;
        hd->x += nx * (radius - d);
        hd->y += ny * (radius - d);
        const float into = hd->u * nx + hd->v * ny;
        if (into < 0.0f) {
          const float back = into < -(pitch + 2.0f * grav) ? 1.0f + bounce : 1.0f;   // no trembling when it lies on a wall
          hd->u -= nx * into * back;
          hd->v -= ny * into * back;
        }
      }
    }
};

}  // namespace tiltmaze
