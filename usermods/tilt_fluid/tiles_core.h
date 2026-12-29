#pragma once
/*
 * The game 2048 on 4 x 4 cells. A quick movement of the panel to one of the four sides slides all tiles there; two equal
 * ones that meet become one of the next colour. There are no numbers: every value has a colour of its own.
 *
 * What the sensor adds: the gyroscope tells how fast the panel is tipped, whether it lies flat, leans or stands upright, and
 * tells a tilt from a shove to the side, which counts as well. Until it knows its zero, the accelerometer alone has to do.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test. The head of the state and the random
 * numbers come from grid_core.h. y grows DOWN, like the screen. The state survives between frames and holds no
 * pointers, because WLED copies effect data with memcpy.
 */
#include "grid_core.h"

namespace tilttiles {

constexpr uint32_t MAGIC     = 0x32303438;
constexpr int      N         = 4, CELLS = N * N;
constexpr uint8_t  GOAL      = 11;      // 2^11 = 2048
constexpr uint8_t  HIGHEST   = 17;      // more is not possible on 16 cells
constexpr float    SLIDE_TIME = 0.14f, POP_TIME = 0.16f, BUMP_TIME = 0.16f, THINK_TIME = 0.22f;
constexpr float    OVER_SHOW = 1.2f;    // seconds until the points are shown and a movement starts the next game
constexpr float    OVER_TIME = 12.0f, OVER_DEMO = 5.0f;
constexpr float    RING_TIME = 1.2f;

struct Params {
  float dt     = 0.0f;              // seconds, scaled by speed
  float speed  = 1.0f;              // what dt is scaled by: the hand moves in real time
  float gx     = 0.0f, gy = 0.0f, gz = 0.0f;   // which way is down: right, down, into the panel, in g
  bool  feels  = false;             // does the gyroscope know its zero?
  float turnX  = 0.0f, turnY = 0.0f, turnZ = 0.0f;   // rad/s in real time, as tiltmotion::Turning
  float pushX  = 0.0f, pushY = 0.0f;   // how the panel is accelerated to the right and down, in g, without gravity
  float reach  = 0.175f;            // how far it has to be tipped, rad
  bool  demo   = false;             // play by itself
};

// Finds quick movements to one side. The hand comes back after each one, often just as quickly, and that must not count as a
// movement to the other side. So it keeps in mind how far the panel is from where the hand rests, and only movements away
// from there count. Slow movements do not count; they move the place of rest.
//
// A tilt goes to the side whose edge moves away from the viewer, or to the side that dips. A shove is added as if
// it was a tilt: SHOVE radians for a metre. The angle comes from the gyroscope and can be kept for long. The way of a shove is
// the push summed up twice, which is soon wrong, so it is forgotten within a moment.
struct Flick {
  static constexpr float START = 0.70f;   // rad/s: faster is a quick movement
  static constexpr float STOP  = 0.35f;
  static constexpr float SHOVE = 3.0f;
  static constexpr float RETURN = 0.8f;   // seconds: a shove back within this time is the hand coming back
  static constexpr float HOLD  = 2.5f;    // seconds: held longer than this, a new position becomes the place of rest

  float leanX, leanY;       // angle from the place of rest, rad
  float offX, offY;         // the same for a shove
  float wayX, wayY;         // of this movement, rad
  float fromX, fromY;       // the lean when it began
  float rateX, rateY;       // rad/s in the step before
  float velX, velY, quiet;  // of a shove, m/s; seconds without a push
  float still, pause;       // seconds since the last quick movement; the same when this one began
  float partX, partY;       // the part of this movement that was a shove, rad
  float wasX, wasY, wasZ;   // gravity in the step before
  int8_t shoved;            // the direction of the last move if it was a shove, or -1
  bool  moving, spent, known;

  void reset() { memset(this, 0, sizeof(*this)); shoved = -1; }

  // Returns the direction of tiltgrid::DX, DY, or -1. dt: real seconds
  int feed(const Params &p, float dt) {
    float rx, ry;
    if (p.feels) {
      rx = -p.turnY + p.turnZ * p.gy;
      ry =  p.turnX - p.turnZ * p.gx;
      shove(p, dt);
      rx += SHOVE * velX;
      ry += SHOVE * velY;
      known = false;
    } else fromGravity(p, dt, rx, ry);

    const float dx = 0.5f * (rx + rateX) * dt, dy = 0.5f * (ry + rateY) * dt, fast = sqrtf(rx * rx + ry * ry);
    rateX = rx; rateY = ry;
    const float sx = SHOVE * velX * dt, sy = SHOVE * velY * dt, fade = 1.0f - dt / 0.5f;
    offX = (offX + sx) * fade; offY = (offY + sy) * fade;
    if (!moving) { if (fast > START) begin(); }
    else if (fast < STOP) moving = false;
    else if (rx * wayX + ry * wayY < 0.0f) begin();   // it turned round

    if (!moving) {
      if (still < 60.0f) still += dt;
      settle(leanX, dx - sx, dt, p.reach);
      settle(leanY, dy - sy, dt, p.reach);
      return -1;
    }
    still = 0.0f;
    wayX  += dx; wayY  += dy;
    partX += sx; partY += sy;
    leanX += dx - sx; leanY += dy - sy;
    if (spent) return -1;

    const bool  across = fabsf(wayX) >= fabsf(wayY);
    const float way = across ? wayX : wayY, other = fabsf(across ? wayY : wayX), side = way < 0.0f ? -1.0f : 1.0f;
    const float far = fabsf(way), lean = side * (across ? leanX + offX : leanY + offY), from = side * (across ? fromX : fromY);
    if (far < p.reach || (far < 1.4f * other && far < 1.8f * p.reach)) return -1;   // too short, or not clear yet which side
    // coming back a hand swings past the place of rest, the more the farther it was away
    const float least = 0.8f * p.reach, swing = -0.55f * from;
    if (lean < (swing > least ? swing : least)) return -1;
    spent = true;
    const int d = across ? (side > 0.0f ? 0 : 2) : (side > 0.0f ? 1 : 3);
    // how far a shove went is known less well than an angle, so after one the way back is known by the time, too
    const bool shove = side * (across ? partX : partY) > 0.5f * far, back = shove && shoved == (d ^ 2) && pause < RETURN;
    shoved = shove && !back ? d : -1;
    return back ? -1 : d;
  }

  private:
    void begin() { moving = true; spent = false; wayX = wayY = partX = partY = 0.0f; pause = still; fromX = leanX + offX; fromY = leanY + offY; }

    // While it is slow: coming closer to the place of rest is followed, going away from it takes the place along
    void settle(float &lean, float d, float dt, float reach) const {
      if (lean * d < 0.0f) lean = fabsf(d) < fabsf(lean) ? lean + d : 0.0f;
      // a small rest is an error of the hand or of the sensor. A large one means that the panel is still held to the side
      lean *= 1.0f - dt / (still > HOLD ? 0.6f : fabsf(lean) < 0.5f * reach ? 1.0f : 15.0f);
    }

    // Speed of a shove. The zero of the sensor is a little off and that must not add up, so it fades, and quickly without a push
    void shove(const Params &p, float dt) {
      if (p.pushX * p.pushX + p.pushY * p.pushY < 0.1f * 0.1f) quiet += dt; else quiet = 0.0f;
      if (!(quiet < 1.0f)) quiet = 1.0f;
      const float keep = 1.0f - dt / (quiet > 0.04f ? 0.09f : 0.6f);
      velX = (velX + p.pushX * 9.81f * dt) * keep;
      velY = (velY + p.pushY * 9.81f * dt) * keep;
    }

    // Without a gyroscope: how fast gravity turns. A turn about gravity itself cannot be felt then
    void fromGravity(const Params &p, float dt, float &rx, float &ry) {
      velX = velY = rx = ry = 0.0f;
      const float n = sqrtf(p.gx * p.gx + p.gy * p.gy + p.gz * p.gz);
      if (!(n > 0.3f)) { known = false; return; }
      float x = p.gx / n, y = p.gy / n, z = p.gz / n;
      if (known) {
        // every push looks like a tilt to the other side, so quick changes count less
        const float k = dt / (dt + 0.08f);
        x = wasX + (x - wasX) * k; y = wasY + (y - wasY) * k; z = wasZ + (z - wasZ) * k;
        const float ax = (x - wasX) / dt, ay = (y - wasY) / dt, az = (z - wasZ) / dt;
        const float tx = ay * z - az * y, ty = az * x - ax * z, tz = ax * y - ay * x;
        rx = -ty + tz * y;
        ry =  tx - tz * x;
      }
      wasX = x; wasY = y; wasZ = z;
      known = true;
    }
};

struct Colors { uint32_t tile[HIGHEST + 1]; };   // [0] = an empty cell

enum Phase : uint8_t { PLAY, SLIDE, POP, BUMP, OVER };

struct TilesHeader : tiltgrid::Header {   // solved = the record, falls = games over
  Flick    flick;
  uint32_t score;
  float    ringAge, ringX, ringY;   // the ring around the first 2048
  float    colour;                  // turns, for the rainbow
  uint16_t merged;                  // cells where two tiles became one, a bit each
  uint8_t  cell[CELLS];             // 0 = empty, n = 2^n
  uint8_t  old[CELLS], to[CELLS];   // before the last move, and where each tile went
  uint8_t  dir;
  int8_t   wish;                    // the next move, felt while the last one was still sliding
  int8_t   born;                    // the cell with the new tile
  bool     dead, won, demo, record;
};

class Tiles : public tiltgrid::Grid<TilesHeader> {
  public:
    typedef TilesHeader Header;

    // Bytes for a panel, 0 if it is too small
    static size_t stateSize(int w, int h) { return w >= 2 * N && h >= 2 * N ? sizeof(Header) : 0; }

    // Call on every frame, only if stateSize() is not 0. Returns true if the game is new.
    bool attach(uint8_t *state, int w, int h, int, float, uint32_t seed) {
      const bool fresh = claim(state, MAGIC, w, h, N, N, seed);
      pitch = (w < h ? w : h) / N;
      gap   = pitch < 5 ? 0 : (pitch + 8) / 16 > 1 ? (pitch + 8) / 16 : 1;
      left  = (w - N * pitch) / 2;
      top   = (h - N * pitch) / 2;
      if (fresh) { hd->flick.reset(); start(); }
      return fresh;
    }

    // A new game; the record stays
    void again(float) { start(); }

    void autopilot(Params &p) const { p.demo = true; }

    void step(const Params &q) {
      Params p = q;
      clean(p);
      const float dt = frame(p.dt), real = frame(dt / p.speed);
      hd->clock += hd->phase == OVER ? real : dt;
      hd->colour += real * 0.4f;
      if (hd->colour >= 1.0f) hd->colour -= 1.0f;
      if (hd->ringAge < RING_TIME) hd->ringAge += real;

      // the points of a game in which it has played by itself do not count, so a player gets a new one
      if (hd->demo && !p.demo) start();
      hd->demo = p.demo;
      int felt = -1;
      if (p.demo) hd->flick.reset(); else felt = hd->flick.feed(p, real);

      if (hd->phase == OVER) {
        if (hd->clock >= (p.demo ? OVER_DEMO : OVER_TIME) || (felt >= 0 && hd->clock >= OVER_SHOW)) start();
        return;
      }
      if (felt >= 0) hd->wish = felt;
      if (hd->phase == SLIDE && hd->clock >= SLIDE_TIME) enter(POP);
      if (hd->phase == POP && hd->clock >= POP_TIME) {
        if (hd->dead) { lose(); hd->wish = -1; enter(OVER); return; }
        enter(PLAY);
      }
      if (hd->phase == BUMP && hd->clock >= BUMP_TIME) enter(PLAY);
      if (p.demo && hd->phase == PLAY && hd->clock >= THINK_TIME) hd->wish = think();
      if (hd->wish >= 0 && hd->phase != SLIDE && !hd->dead) { const int d = hd->wish; hd->wish = -1; move(d); }
    }

    uint8_t largest() const { uint8_t m = 0; for (uint8_t c : hd->cell) if (c > m) m = c; return m; }

    // ---- the rules ----

    // Slides a board to a side. to: where each tile goes. merged: cells where two became one. Returns true if anything moved
    static bool slide(const uint8_t *in, int d, uint8_t *out, uint8_t *to, uint16_t &merged, uint32_t &gain) {
      bool moved = false;
      merged = 0; gain = 0;
      memset(out, 0, CELLS);
      for (int line = 0; line < N; line++) {
        int free = 0;          // the next free place, counted from the side they slide to
        bool open = false;     // may the tile before it still be joined?
        for (int k = 0; k < N; k++) {
          const int c = place(d, line, k);
          to[c] = c;
          if (!in[c]) continue;
          const int before = free ? place(d, line, free - 1) : 0;
          if (open && out[before] == in[c] && in[c] < HIGHEST) {
            out[before]++;
            merged |= 1u << before;
            gain += 1ul << out[before];
            to[c] = before;
            open = false;
          } else {
            to[c] = place(d, line, free++);
            out[to[c]] = in[c];
            open = true;
          }
          if (to[c] != c) moved = true;
        }
      }
      return moved;
    }

    static bool stuck(const uint8_t *b) {
      for (int c = 0; c < CELLS; c++)
        if (!b[c] || (c % N < N - 1 && b[c] == b[c + 1] && b[c] < HIGHEST) || (c < CELLS - N && b[c] == b[c + N] && b[c] < HIGHEST)) return false;
      return true;
    }

    // ---- what the picture is made of ----

    // Eight clear colours, each far from the ones next to it. After them they start again with a white core; 2048 is a rainbow
    static uint32_t defaultColor(int n) {
      static const uint32_t c[8] = { 0x0040FF, 0x00D8D8, 0x00B400, 0xFFD000, 0xFF5A00, 0xE00000, 0xFF30A0, 0x8000FF };
      return n < 1 ? 0 : c[(n - 1) & 7];   // empty cells are black
    }

    // Worked out once per frame, before pixel()
    void prepare() {
      shiftX = shiftY = 0;
      sliding = hd->phase == SLIDE;
      across  = !(hd->dir & 1);
      if (sliding) {
        float t = hd->clock / SLIDE_TIME;
        t = t < 1.0f ? t * (2.0f - t) : 1.0f;   // slows down towards the end
        for (int c = 0; c < CELLS; c++) {
          const int way = across ? hd->to[c] % N - c % N : hd->to[c] / N - c / N;
          at[c] = int(floorf(((across ? c % N : c / N) + way * t) * pitch + 0.5f));
        }
      } else if (hd->phase == BUMP && hd->clock < 0.5f * BUMP_TIME) {   // nothing can move there: a nudge says that it was felt
        const int s = gap ? gap : 1;
        shiftX = tiltgrid::DX[hd->dir] * s; shiftY = tiltgrid::DY[hd->dir] * s;
      }
      // the new tile grows, a joined one is larger for a moment
      const float t = hd->phase == POP ? hd->clock / POP_TIME : 1.0f;
      const int tile = pitch - 2 * gap;
      small = int((1.0f - t) * 0.4f * tile);
      large = t < 0.7f ? (gap + 1) / 2 : 0;

      over = hd->phase == OVER;
      points = over && hd->clock >= OVER_SHOW;
      two = points && !hd->demo && hd->h >= 32;
      if (points) {
        const int room = two ? hd->h / 2 : hd->h;
        a.set(hd->score, hd->w, room, 0, pitch / 4);
        if (two) b.set(hd->solved, hd->w, room, room, a.scale > 1 ? a.scale - 1 : 1);
      }
    }

    uint32_t pixel(int x, int y, const Colors &c) const {
      uint32_t o = board(x - left - shiftX, y - top - shiftY, x, y, c);
      if (over) {
        const float t = hd->clock / OVER_SHOW;
        o = mix(0, o, t < 1.0f ? 255 - int(t * 205.0f) : 50);
        if (points && a.at(x, y)) return hd->record ? rainbow(hd->colour + (x + y) * 0.012f) : 0xFFFFFF;
        if (two && b.at(x, y))    return 0xC08000;
      }
      if (hd->ringAge < RING_TIME) {
        const float dx = x + 0.5f - hd->ringX, dy = y + 0.5f - hd->ringY, size = hd->w > hd->h ? hd->w : hd->h;
        const float d = 1.0f - fabsf(sqrtf(dx * dx + dy * dy) - 1.4f * size * hd->ringAge / RING_TIME) / (0.07f * size);
        if (d > 0.0f) o = mix(o, rainbow(hd->colour + (x + y) * 0.02f), int(d * 255.0f));
      }
      return o;
    }

  private:
    // Up to six digits of 3 x 5 dots
    struct Number {
      uint8_t digit[6]; int n = 0, scale = 1, x0 = 0, y0 = 0;
      void set(uint32_t v, int w, int h, int up, int most) {
        if (v > 999999) v = 999999;
        n = 0;
        do { digit[n++] = v % 10; v /= 10; } while (v);
        const int sx = (w - 2) / (4 * n - 1), sy = (h - 2) / 5;
        scale = sx < sy ? sx : sy;
        if (scale > most) scale = most;
        if (scale < 1) scale = 1;
        x0 = (w - (4 * n - 1) * scale) / 2;
        y0 = up + (h - 5 * scale) / 2;
      }
      bool at(int x, int y) const {
        static const uint16_t dots[10] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717 };   // octal, a row each
        if (x < x0 || y < y0) return false;
        const int cx = (x - x0) / scale, cy = (y - y0) / scale;
        if (cy > 4 || cx / 4 >= n || cx % 4 == 3) return false;
        return dots[digit[n - 1 - cx / 4]] >> ((4 - cy) * 3 + 2 - cx % 4) & 1;
      }
    };

    int  pitch = 16, gap = 1, left = 0, top = 0;   // pixels from cell to cell, free around a tile, beside the board
    int  at[CELLS] = {}, shiftX = 0, shiftY = 0, small = 0, large = 0;
    bool sliding = false, across = false, over = false, points = false, two = false;
    Number a, b;

    static float sane(float v, float most, float instead = 0.0f) { return v >= -most && v <= most ? v : instead; }

    static void clean(Params &p) {
      p.dt = sane(p.dt, 1.0f);
      p.speed = sane(p.speed, 10.0f, 1.0f);
      if (p.speed < 0.05f) p.speed = 0.05f;
      p.gx = sane(p.gx, 20.0f); p.gy = sane(p.gy, 20.0f); p.gz = sane(p.gz, 20.0f);
      p.turnX = sane(p.turnX, 40.0f); p.turnY = sane(p.turnY, 40.0f); p.turnZ = sane(p.turnZ, 40.0f);
      p.pushX = sane(p.pushX, 20.0f); p.pushY = sane(p.pushY, 20.0f);
      const float push = sqrtf(p.pushX * p.pushX + p.pushY * p.pushY);
      if (push > 1.5f) { p.pushX *= 1.5f / push; p.pushY *= 1.5f / push; }   // more is a knock
      p.reach = sane(p.reach, 2.0f, 0.175f);
      if (p.reach < 0.05f) p.reach = 0.05f;
    }

    // The cell that is k places away from the side d, on one of the four lines that lead there
    static int place(int d, int line, int k) {
      const int i = d < 2 ? N - 1 - k : k;
      return d & 1 ? i * N + line : line * N + i;
    }

    void start() {
      memset(hd->cell, 0, CELLS);
      hd->score = 0;
      hd->merged = 0;
      hd->wish = -1;
      hd->dead = hd->won = hd->record = false;
      hd->ringAge = RING_TIME;
      spawn();
      spawn();
      enter(PLAY);
    }

    void spawn() {
      int n = 0;
      for (uint8_t c : hd->cell) if (!c) n++;
      hd->born = -1;
      if (!n) return;
      int k = dice(n);
      for (int c = 0; c < CELLS; c++) if (!hd->cell[c] && k-- == 0) { hd->cell[c] = dice(10) ? 1 : 2; hd->born = c; return; }
    }

    void move(int d) {
      uint8_t out[CELLS], to[CELLS];
      uint16_t merged;
      uint32_t gain;
      hd->dir = d;
      if (!slide(hd->cell, d, out, to, merged, gain)) { enter(BUMP); return; }
      memcpy(hd->old, hd->cell, CELLS);
      memcpy(hd->to, to, CELLS);
      memcpy(hd->cell, out, CELLS);
      hd->merged = merged;
      hd->score += gain;
      if (!hd->demo && hd->score > hd->solved) { hd->solved = hd->score; hd->record = true; }
      if (!hd->won) for (int c = 0; c < CELLS; c++) if (out[c] >= GOAL) {
        hd->won = true;
        hd->ringAge = 0.0f;
        hd->ringX = left + (c % N + 0.5f) * pitch; hd->ringY = top + (c / N + 0.5f) * pitch;
      }
      spawn();
      hd->dead = stuck(hd->cell);
      enter(SLIDE);
    }

    // ---- Demo ----

    // How good a board is: free cells, and large tiles in a row along one edge
    static int worth(const uint8_t *b) {
      static const uint8_t weight[CELLS] = { 16, 14, 12, 10, 3, 4, 5, 7, 2, 2, 1, 1, 0, 0, 0, 0 };
      int free = 0, sum = 0;
      for (int c = 0; c < CELLS; c++) {
        if (!b[c]) { free++; continue; }
        sum += weight[c] * b[c] * b[c];
        if (c % N < N - 1 && b[c + 1]) sum -= 12 * (b[c] > b[c + 1] ? b[c] - b[c + 1] : b[c + 1] - b[c]);
        if (c < CELLS - N && b[c + N]) sum -= 12 * (b[c] > b[c + N] ? b[c] - b[c + N] : b[c + N] - b[c]);
      }
      return sum + 90 * (free < 7 ? free : 7);
    }

    // Looks one move ahead, over every place where the new tile can come
    int think() const {
      uint8_t first[CELLS], second[CELLS], to[CELLS];
      uint16_t merged;
      uint32_t gain;
      int best = -1;
      float most = 0.0f;
      for (int d = 0; d < 4; d++) {
        if (!slide(hd->cell, d, first, to, merged, gain)) continue;
        float sum = 0.0f;
        int n = 0;
        for (int c = 0; c < CELLS; c++) {
          if (first[c]) continue;
          first[c] = 1;
          int top = -3000;   // no move left
          for (int e = 0; e < 4; e++) if (slide(first, e, second, to, merged, gain)) { const int v = worth(second); if (v > top) top = v; }
          first[c] = 0;
          sum += top;
          n++;
        }
        sum /= n ? n : 1;
        if (best < 0 || sum > most) { best = d; most = sum; }
      }
      return best;
    }

    // ---- drawing ----

    // x, y: on the board. sx, sy: on the panel
    uint32_t board(int x, int y, int sx, int sy, const Colors &c) const {
      if (x < 0 || y < 0 || x >= N * pitch || y >= N * pitch) return 0;
      const int cx = x / pitch, cy = y / pitch, ix = x % pitch, iy = y % pitch, cell = cy * N + cx;
      uint32_t o;
      if (sliding) {   // tiles stay on their line, so there are only four to look at. The later ones slide under the first
        for (int k = 0; k < N; k++) {
          const int s = place(hd->dir, across ? cy : cx, k);
          if (hd->old[s] && (across ? tile(x - at[s], iy, 0, hd->old[s], sx, sy, c, o) : tile(ix, y - at[s], 0, hd->old[s], sx, sy, c, o))) return o;
        }
      } else if (hd->cell[cell]) {
        const int in = hd->phase != POP ? 0 : cell == hd->born ? small : hd->merged >> cell & 1 ? -large : 0;
        if (tile(ix, iy, in, hd->cell[cell], sx, sy, c, o)) return o;
      }
      return inside(ix, iy, gap) ? c.tile[0] : 0;
    }

    // Is this pixel of a cell inside a square that leaves in pixels free all around? Its corners are cut off
    bool inside(int x, int y, int in) const {
      const int hi = pitch - 1 - in;
      if (x < in || y < in || x > hi || y > hi) return false;
      return hi - in < 5 || !((x == in || x == hi) && (y == in || y == hi));
    }

    // in: how much smaller the tile is on every side
    bool tile(int x, int y, int in, int n, int sx, int sy, const Colors &c, uint32_t &o) const {
      in += gap;
      if (!inside(x, y, in)) return false;
      const int size = pitch - 2 * in, rim = size < 6 ? 0 : (pitch + 8) / 16 > 1 ? (pitch + 8) / 16 : 1;
      o = n == GOAL ? rainbow(hd->colour + (sx + sy) * 0.6f / pitch) : c.tile[n];
      if (x < in + rim || y < in + rim || x >= pitch - in - rim || y >= pitch - in - rim) { o = mix(o, 0xFFFFFF, 120); return true; }
      if (n > 8 && n != GOAL) {   // the second round of colours
        const int core = size < 6 ? (size - 1) / 2 : size / 2 - (size + 4) / 8;
        if (x >= in + core && y >= in + core && x < pitch - in - core && y < pitch - in - core) o = 0xFFFFFF;
      }
      return true;
    }

    static uint32_t mix(uint32_t p, uint32_t q, int k) {   // k: 0..255 = p..q
      if (k <= 0) return p;
      if (k >= 255) return q;
      uint32_t o = 0;
      for (int s = 0; s < 24; s += 8) o |= uint32_t((int(p >> s & 255) * (255 - k) + int(q >> s & 255) * k) / 255) << s;
      return o;
    }
    static uint32_t rainbow(float t) {
      const float h = (t - floorf(t)) * 6.0f;
      uint32_t o = 0;
      for (int i = 0; i < 3; i++) {
        const float v = fabsf(fmodf(h + 6.0f - 2.0f * i, 6.0f) - 3.0f) - 1.0f;
        o = o << 8 | uint32_t((v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v) * 255.0f);
      }
      return o;
    }
};

}  // namespace tilttiles
