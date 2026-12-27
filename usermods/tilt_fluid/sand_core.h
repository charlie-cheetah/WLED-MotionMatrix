#pragma once
/*
 * Coloured sand for small LED matrices: one grain is one pixel.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * A grain either flies (position and velocity, fractions of a pixel) or lies still. Where it
 * hits something it slides on if there is a free pixel far enough downhill, or if the surface
 * around it is steep enough, otherwise it comes to rest. Starting to slide takes a steeper
 * slope than going on sliding, which is what makes sand pile up, hold when the panel is
 * tilted a little, and then let go as an avalanche.
 *
 * y grows DOWN, like the screen. The grains survive between frames and hold no pointers,
 * because WLED copies effect data with memcpy. The work area carries nothing over.
 *
 * The sand can be shut in a vessel: then every row has a first and a last free pixel, and all
 * the others are wall (used by the hourglass).
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "motion_core.h"

#ifndef SAND_HOT
#define SAND_HOT
#endif

namespace tiltsand {

constexpr uint32_t MAGIC     = 0x53414E31;
constexpr float    MAX_SPEED = 220.0f;   // pixels/s
constexpr int      MAX_SUB   = 8;        // moves of one pixel per frame
constexpr float    STILL_G   = 0.12f;    // with less pull along the panel (lying flat) sand stays put
constexpr float    FASTEST   = 5.0f;     // rad/s: turning the panel faster has no more effect
constexpr float    HOLD      = 75.0f;    // pixels/s^2: a weaker push from turning does not move a grain that lies still
constexpr uint16_t WALL      = 0xFFFF;   // in the map of the grains: nothing can go here
constexpr float    V_UNIT    = 64.0f;    // stored speed units per pixel/s

struct Params {
  float dt;         // seconds
  float gx, gy;     // pull along the panel, in g
  float pull;       // pixels/s^2 for 1 g
  float grip;       // 0 = runs almost like water, 1 = stands up in steep heaps
  float jolt;       // strength of a shake in g, 0 = none
  bool  sortColors; // after a shake the colours slowly settle into layers again
  float turn = 0.0f; // how fast the panel is turned clockwise, rad/s
};

class Sand {
  public:
    struct Header {
      uint32_t magic;
      uint16_t w, h, capacity, count;
      uint32_t rng;
      uint32_t frame;
      uint32_t lastMs;       // owned by the caller
      float    stepMs;       // owned by the caller
      uint32_t again;        // owned by the caller
      float    downX, downY; // last clear direction of gravity
      float    pour;         // grains owed by the inlet
      float    hue;          // colour of the next grain, 0..1
      float    mixed;        // seconds left for sorting the colours after a shake
      float    tiredX, tiredY, tiredGrip;   // gravity and grip for which the tired grains gave up
      float    turned;       // how fast the panel was turned in the last step
    };

    static unsigned capacityFor(unsigned w, unsigned h, float maxFill) {
      const unsigned n = w * h * maxFill;
      return n < 1 ? 1 : n > 65000 ? 65000 : n;
    }
    static size_t stateSize(unsigned w, unsigned h, float maxFill) {
      return sizeof(Header) + capacityFor(w, h, maxFill) * (4 * sizeof(uint16_t) + 2);
    }
    static size_t workSize(unsigned w, unsigned h, float maxFill) {
      return (w * h + capacityFor(w, h, maxFill) + w + h + 4) * sizeof(uint16_t);
    }

    Header *hd = nullptr;

    // Returns true if the state was new and has been set up. Call on every frame.
    // spans: for a vessel, first free pixel and the one after the last, for every row
    bool attach(uint8_t *state, uint8_t *work, unsigned w, unsigned h, float maxFill, uint32_t seed, const uint8_t *spans = nullptr) {
      const unsigned cap = capacityFor(w, h, maxFill);
      hd = reinterpret_cast<Header *>(state);
      px = reinterpret_cast<uint16_t *>(state + sizeof(Header));
      py = px + cap;
      vx = reinterpret_cast<int16_t *>(py + cap);
      vy = vx + cap;
      color = reinterpret_cast<uint8_t *>(vy + cap);
      rest  = color + cap;
      occ    = reinterpret_cast<uint16_t *>(work);
      order  = occ + w * h;
      bucket = order + cap;
      const bool fresh = hd->magic != MAGIC || hd->w != w || hd->h != h || hd->capacity != cap || hd->count > cap;
      if (fresh) {
        memset(hd, 0, sizeof(Header));
        hd->magic = MAGIC;
        hd->w = w; hd->h = h;
        hd->capacity = cap;
        hd->rng = seed | 1;
        hd->downY = 1.0f;
      }
      // where the grains are; two can never share a pixel
      memset(occ, 0, w * h * sizeof(uint16_t));
      if (spans) for (unsigned y = 0; y < h; y++) for (unsigned x = 0; x < w; x++)
        if (x < spans[2 * y] || x >= spans[2 * y + 1]) occ[y * w + x] = WALL;
      for (unsigned i = 0; i < hd->count; ) {
        const unsigned x = px[i] >> 8, y = py[i] >> 8;
        if (x >= w || y >= h || occ[y * w + x]) { drop(i); continue; }   // only after damage
        occ[y * w + x] = ++i;
      }
      return fresh;
    }

    // Takes all the sand away; adjustCount() then pours it in from the first colour on
    void clear() {
      hd->count = 0;
      hd->pour = hd->hue = hd->mixed = 0.0f;
      for (unsigned i = 0; i < unsigned(hd->w) * hd->h; i++) if (occ[i] != WALL) occ[i] = 0;
    }

    // Index of the grain on a pixel, or -1
    int grainAt(unsigned x, unsigned y) const { const uint16_t o = occ[y * hd->w + x]; return o == WALL ? -1 : int(o) - 1; }
    bool isFree(int x, int y) const {
      return x >= 0 && y >= 0 && x < int(hd->w) && y < int(hd->h) && occ[y * hd->w + x] == 0;
    }
    unsigned rowOf(unsigned i) const { return py[i] >> 8; }

    // One more grain, lying still. The pixel has to be free
    bool add(int x, int y, uint8_t c) {
      if (hd->count >= hd->capacity || !isFree(x, y)) return false;
      const unsigned i = hd->count++;
      px[i] = (x << 8) | 128; py[i] = (y << 8) | 128;
      vx[i] = vy[i] = 0;
      color[i] = c;
      rest[i]  = 1;
      occ[y * hd->w + x] = i + 1;
      return true;
    }
    // Puts a grain on another, free pixel and lets it fall from there
    void carry(unsigned i, int x, int y, float u, float v) {
      occ[(py[i] >> 8) * hd->w + (px[i] >> 8)] = 0;
      px[i] = (x << 8) | 128; py[i] = (y << 8) | 128;
      limit(u, v);
      vx[i] = int16_t(u * V_UNIT); vy[i] = int16_t(v * V_UNIT);
      rest[i] = 0;
      occ[y * hd->w + x] = i + 1;
    }
    uint8_t colorOf(unsigned i) const { return color[i]; }
    bool resting(unsigned i) const { return rest[i]; }
    // Every grain has its own brightness, so that an area of one colour still looks like sand
    static uint8_t shadeOf(unsigned i) { return 255 - ((i * 2654435761u) >> 26) * 3 / 2; }

    // Pours grains in at the top or lets them out at the bottom until there are as many as wanted
    void adjustCount(unsigned wanted, float dt) {
      if (wanted > hd->capacity) wanted = hd->capacity;
      if (wanted == hd->count) { hd->pour = 0.0f; return; }
      const float rate = hd->capacity * 0.13f + 20.0f;   // a full panel takes about 8 s
      hd->pour += rate * dt;
      int todo = int(hd->pour);
      hd->pour -= todo;
      const int w = hd->w, h = hd->h;
      if (hd->count < wanted) {
        // the stream wanders, which gives dunes instead of a single cone
        const float sway = 0.28f * sinf(hd->frame * 0.021f) + 0.12f * sinf(hd->frame * 0.0083f);
        for (; todo > 0 && hd->count < wanted; todo--) {
          bool done = false;
          for (int tries = 0; tries < 24 && !done; tries++) {
            // when the inlet is buried, look further and further away from it
            const float wide = 0.03f + tries * tries * 0.002f;
            const float side = sway + (rnd() * 2.0f - 1.0f) * wide;
            int x, y;
            edge(-hd->downX, -hd->downY, side, x, y);
            const float speed = 40.0f + rnd() * 50.0f, ahead = tries ? 0.0f : rnd() * 3.0f;
            x += int(hd->downX * ahead); y += int(hd->downY * ahead);
            // taken: go on inwards. Matters while the panel lies flat and nothing flows away
            for (float fx = x + 0.5f, fy = y + 0.5f; tries > 8 && x >= 0 && y >= 0 && x < w && y < h && occ[y * w + x]; ) {
              fx += hd->downX; fy += hd->downY;
              x = int(floorf(fx)); y = int(floorf(fy));
            }
            if (x < 0 || y < 0 || x >= w || y >= h || occ[y * w + x]) continue;
            const unsigned i = hd->count++;
            px[i] = (x << 8) | 128; py[i] = (y << 8) | 128;
            vx[i] = int16_t(hd->downX * speed * V_UNIT);
            vy[i] = int16_t(hd->downY * speed * V_UNIT);
            color[i] = uint8_t(hd->hue * 255.0f);
            rest[i]  = 0;
            occ[y * w + x] = i + 1;
            hd->hue += 1.0f / wanted;            // one filling runs through all colours once
            if (hd->hue >= 1.0f) hd->hue = 0.0f;
            done = true;
          }
          if (!done) break;
        }
      } else {
        for (; todo > 0 && hd->count > wanted; todo--) {
          int x = -1, y = -1, found = -1;
          for (int tries = 0; tries < 12 && found < 0; tries++) {
            edge(hd->downX, hd->downY, (rnd() * 2.0f - 1.0f) * 0.06f, x, y);
            if (x >= 0 && y >= 0 && x < w && y < h) found = grainAt(x, y);
          }
          if (found < 0) found = int(rnd() * hd->count);
          remove(found);
        }
      }
    }

    SAND_HOT void step(const Params &p) {
      hd->frame++;
      const unsigned n = hd->count;
      if (n == 0) return;
      float dt = p.dt;
      if (!(dt > 0.0005f)) dt = 0.0005f;
      if (dt > 0.08f)      dt = 0.08f;
      float gx = p.gx, gy = p.gy;
      if (!(gx > -8.0f && gx < 8.0f) || !(gy > -8.0f && gy < 8.0f)) gx = gy = 0.0f;   // broken input
      const float g = sqrtf(gx * gx + gy * gy);
      const bool pulled = g > STILL_G;
      if (pulled) { hd->downX = gx / g; hd->downY = gy / g; }
      const float dx = hd->downX, dy = hd->downY;
      if (p.jolt > 0.0f) shake(p.jolt);
      setDirections(dx, dy, p.grip);
      if (hd->tiredX * dx + hd->tiredY * dy < 0.998f || hd->tiredGrip != p.grip) {   // turned by 3.6 degrees
        hd->tiredX = dx; hd->tiredY = dy; hd->tiredGrip = p.grip;
        for (unsigned i = 0; i < n; i++) if (rest[i]) rest[i] = 1;
      }
      if (hd->mixed > 0.0f && pulled && p.jolt <= 0.0f) {
        if (p.sortColors) sortColors(dt);
        hd->mixed -= dt;
      }
      sortDownhillFirst(dx, dy);

      const float ax = pulled ? gx * p.pull : 0.0f, ay = pulled ? gy * p.pull : 0.0f;
      crawl = 0.24f * p.pull * g;
      if (!(crawl < 120.0f)) crawl = 120.0f;
      const float stay = 1.0f - (pulled ? 0.6f : 8.0f) * dt;   // rubbing on the panel
      const float keep = stay > 0.0f ? stay : 0.0f;

      const tiltmotion::Swirl swirl(hd->turned, p.turn, g, dt, FASTEST, hd->w, hd->h);
      swirls = swirl.any();
      const float hold = HOLD * dt;

      // fast grains move several times, so that nobody jumps over a pixel
      float fastest = 0.0f;
      float tx, ty;
      for (unsigned k = 0; k < n; k++) {
        const unsigned i = order[k];
        const float x = px[i] * (1.0f / 256.0f), y = py[i] * (1.0f / 256.0f);
        if (rest[i] && swirls) {
          float du = 0.0f, dv = 0.0f;
          swirl.add(x, y, du, dv);
          if (du * du + dv * dv > hold * hold) rest[i] = 0;
        }
        if (rest[i]) {
          if (!pulled || !(lostSupport(i) || findWay(px[i] >> 8, py[i] >> 8, dirs[0], start, tx, ty, rest[i] == 2))) continue;
          rest[i] = 0;
        }
        float u = vx[i] / V_UNIT, v = vy[i] / V_UNIT;
        if (swirls) swirl.add(x, y, u, v);
        u = (u + ax * dt) * keep; v = (v + ay * dt) * keep;
        limit(u, v);
        vx[i] = int16_t(u * V_UNIT); vy[i] = int16_t(v * V_UNIT);
        const float s = fabsf(u) > fabsf(v) ? fabsf(u) : fabsf(v);
        if (s > fastest) fastest = s;
      }
      if (fastest > 0.0f && fastest < crawl) fastest = crawl;   // a slide can start in between
      int sub = int(fastest * dt / 0.95f) + 1;
      if (sub > MAX_SUB) sub = MAX_SUB;
      float sdt = dt / sub;
      if (fastest * sdt > 0.95f) sdt = 0.95f / fastest;
      for (int s = 0; s < sub; s++)
        for (unsigned k = 0; k < n; k++) {
          const unsigned i = order[k];
          if (!rest[i]) move(i, sdt, pulled);
        }
    }

  private:
    struct Dir { int8_t x, y; float ux, uy, down; };

    uint16_t *px, *py;      // 8.8 fixed point pixels
    int16_t  *vx, *vy;      // 1/64 pixel per second
    uint8_t  *color, *rest; // rest: 0 = moving, 1 = lies still, 2 = lies still and is tired of climbing
    uint16_t *occ, *order, *bucket;
    Dir dirs[2][16];        // steepest first; [1] has the pairs that are equally steep swapped
    float downX = 0.0f, downY = 1.0f;
    bool  swirls = false;             // the panel is being turned
    float crawl = 60.0f;              // slowest slide, pixels/s
    float start = 0.5f, go = 0.35f;   // sine of the slope that sets sand moving, and of the one that stops it

    uint32_t bits() {
      uint32_t r = hd->rng;
      r ^= r << 13; r ^= r >> 17; r ^= r << 5;
      return hd->rng = r;
    }
    float rnd() { return (bits() >> 8) * (1.0f / 16777216.0f); }

    static void limit(float &u, float &v) {
      const float s = u * u + v * v;
      if (s > MAX_SPEED * MAX_SPEED) { const float k = MAX_SPEED / sqrtf(s); u *= k; v *= k; }
    }

    // Pixel on the edge of the panel in direction (dx,dy) from the middle; side = shift across it, -0.5..0.5
    void edge(float dx, float dy, float side, int &x, int &y) const {
      const float w = hd->w, h = hd->h;
      const float len = fabsf(dy) * w + fabsf(dx) * h;   // width of the panel seen along the direction
      float cx = w * 0.5f - dy * side * len, cy = h * 0.5f + dx * side * len;
      if (cx < 0.5f) cx = 0.5f; else if (cx > w - 0.5f) cx = w - 0.5f;
      if (cy < 0.5f) cy = 0.5f; else if (cy > h - 0.5f) cy = h - 0.5f;
      const float tx = dx > 0.001f ? (w - 0.5f - cx) / dx : dx < -0.001f ? (0.5f - cx) / dx : 1e9f;
      const float ty = dy > 0.001f ? (h - 0.5f - cy) / dy : dy < -0.001f ? (0.5f - cy) / dy : 1e9f;
      const float t = tx < ty ? tx : ty;
      x = int(cx + dx * t);
      y = int(cy + dy * t);
    }

    // For damaged data only: takes the last grain instead of this one
    void drop(unsigned i) { copyGrain(--hd->count, i); }

    void copyGrain(unsigned from, unsigned to) {
      px[to] = px[from]; py[to] = py[from]; vx[to] = vx[from]; vy[to] = vy[from];
      color[to] = color[from]; rest[to] = rest[from];
    }

    void remove(unsigned i) {
      const unsigned w = hd->w, last = --hd->count;
      occ[(py[i] >> 8) * w + (px[i] >> 8)] = 0;
      if (i == last) return;
      copyGrain(last, i);
      occ[(py[i] >> 8) * w + (px[i] >> 8)] = i + 1;
    }

    // Loosens everything and swaps colours between neighbours, because deep inside a heap
    // there is no room to move
    void shake(float jolt) {
      if (jolt > 3.0f) jolt = 3.0f;
      hd->mixed = 20.0f;
      const int w = hd->w, h = hd->h;
      for (unsigned i = 0; i < hd->count; i++) {
        if (rnd() < jolt * 0.5f) {
          rest[i] = 0;
          float u = vx[i] / V_UNIT + (rnd() - 0.5f) * 90.0f * jolt, v = vy[i] / V_UNIT + (rnd() - 0.5f) * 90.0f * jolt;
          limit(u, v);
          vx[i] = int16_t(u * V_UNIT); vy[i] = int16_t(v * V_UNIT);
        }
        if (rnd() < jolt * 0.4f) {
          const uint32_t r = bits();
          const int x = (px[i] >> 8) + int((r >> 8) % 7) - 3, y = (py[i] >> 8) + int((r >> 16) % 7) - 3;
          if (x < 0 || y < 0 || x >= w || y >= h) continue;
          const int j = grainAt(x, y);
          if (j >= 0) { const uint8_t c = color[i]; color[i] = color[j]; color[j] = c; }
        }
      }
    }

    // Neighbours trade colours until the first ones poured are at the bottom again
    void sortColors(float dt) {
      const int w = hd->w, h = hd->h;
      for (int k = int(hd->count * 10.0f * dt); k >= 0; k--) {
        const uint32_t r = bits();
        const unsigned i = (r >> 8) % hd->count;
        const Dir &d = dirs[0][(r & 255) % 5];
        const int x = (px[i] >> 8) + d.x, y = (py[i] >> 8) + d.y;
        if (x < 0 || y < 0 || x >= w || y >= h) continue;
        const int j = grainAt(x, y);
        if (j >= 0 && color[i] < color[j]) { const uint8_t c = color[i]; color[i] = color[j]; color[j] = c; }
      }
    }

    // All ways to a neighbour, the steepest first
    void setDirections(float dx, float dy, float grip) {
      static const int8_t all[16][2] = { {0,1}, {1,1}, {1,0}, {1,-1}, {0,-1}, {-1,-1}, {-1,0}, {-1,1},
                                         {1,2}, {2,1}, {2,-1}, {1,-2}, {-1,-2}, {-2,-1}, {-2,1}, {-1,2} };
      grip = grip < 0.0f ? 0.0f : grip > 1.0f ? 1.0f : grip;
      start = 0.24f + 0.62f * grip;
      go    = start * 0.72f;
      downX = dx; downY = dy;
      Dir *const d = dirs[0];
      int n = 0;
      for (const auto &a : all) {
        Dir e;
        e.x = a[0]; e.y = a[1];
        const float k = a[0] * a[0] + a[1] * a[1] == 1 ? 1.0f : a[0] * a[0] == a[1] * a[1] ? 0.70710678f : 0.4472136f;
        e.ux = a[0] * k; e.uy = a[1] * k;
        e.down = e.ux * dx + e.uy * dy;
        int at = n++;
        for (; at > 0 && d[at - 1].down < e.down; at--) d[at] = d[at - 1];
        d[at] = e;
      }
      memcpy(dirs[1], dirs[0], sizeof(dirs[0]));
      for (int i = 0; i + 1 < n; i++)
        if (d[i].down - d[i + 1].down < 0.02f) { dirs[1][i] = d[i + 1]; dirs[1][i + 1] = d[i]; i++; }
    }

    // Slope of the sand around a pixel: the sine of its angle, and the direction that leads
    // downhill along the surface. Taken from where the empty pixels are.
    float slopeAt(int x, int y, float &tx, float &ty) const {
      const int w = hd->w, h = hd->h;
      int ex = 0, ey = 0;
      for (int oy = -2; oy <= 2; oy++) for (int ox = -2; ox <= 2; ox++) {
        int cx = x + ox, cy = y + oy;
        if (cx < 0 || cy < 0 || cx >= w || cy >= h) {
          const float below = ox * downX + oy * downY;
          if (below > 0.0f && below * below > 0.15f * (ox * ox + oy * oy)) continue;   // the floor counts as sand
          if (cx < 0) cx = -1 - cx; else if (cx >= w) cx = 2 * w - 1 - cx;             // a wall beside mirrors
          if (cy < 0) cy = -1 - cy; else if (cy >= h) cy = 2 * h - 1 - cy;
          if (cx < 0 || cy < 0 || cx >= w || cy >= h) continue;
        }
        if (occ[cy * w + cx] == 0) { ex += ox; ey += oy; }
      }
      if (ex == 0 && ey == 0) return 0.0f;
      const float k = 1.0f / sqrtf(float(ex * ex + ey * ey)), nx = ex * k, ny = ey * k;   // points out of the sand
      const float up = nx * downX + ny * downY;
      tx = downX - nx * up; ty = downY - ny * up;
      const float sine = sqrtf(tx * tx + ty * ty);
      if (sine < 0.02f) return 0.0f;
      tx /= sine; ty /= sine;
      return up > 0.0f ? 1.0f : sine;   // overhanging counts as vertical
    }

    // The steepest way on for a grain, or nullptr if it can lie here. On a steep surface it may
    // lead up over a neighbour first, without that a level bed would not start to flow. A tired
    // grain does not climb.
    const Dir *findWay(int x, int y, const Dir *list, float limit, float &tx, float &ty, bool tired = false) const {
      float slope = -1.0f;
      for (int k = 0; k < 16; k++) {
        const Dir &d = list[k];
        if (!open(x, y, d)) continue;
        if (d.down < -0.75f) return nullptr;
        if (d.down >= limit) { tx = d.ux; ty = d.uy; return &d; }
        if (slope < 0.0f) slope = slopeAt(x, y, tx, ty);
        if (slope < limit || (tired && d.down < 0.02f)) return nullptr;
        if (d.ux * tx + d.uy * ty > 0.6f) return &d;
      }
      return nullptr;
    }

    // Order of moving: the lowest grains first, so that a falling heap does not block itself
    SAND_HOT void sortDownhillFirst(float dx, float dy) {
      const unsigned n = hd->count, slots = hd->w + hd->h + 2;
      const int kx = int(-dx * 256.0f), ky = int(-dy * 256.0f);   // key = height above the lowest corner
      const int base = (dx > 0 ? -kx * hd->w : 0) + (dy > 0 ? -ky * hd->h : 0);
      auto slot = [&](unsigned i) -> unsigned {
        const int s = (int(px[i] >> 8) * kx + int(py[i] >> 8) * ky + base) >> 8;
        return s < 0 ? 0 : s >= int(slots) ? slots - 1 : s;
      };
      memset(bucket, 0, (slots + 1) * sizeof(uint16_t));
      for (unsigned i = 0; i < n; i++) bucket[slot(i) + 1]++;
      for (unsigned s = 0; s < slots; s++) bucket[s + 1] += bucket[s];
      // turn around on every frame, so that no side goes first for ever
      if (hd->frame & 1) for (unsigned i = 0; i < n; i++) order[bucket[slot(i)]++] = i;
      else               for (unsigned i = n; i-- > 0; )  order[bucket[slot(i)]++] = i;
    }

    // Is there room in this direction, including the pixel that is passed on the way
    bool open(int x, int y, const Dir &d) const {
      if (!isFree(x + d.x, y + d.y)) return false;
      const int ax = d.x < 0 ? -d.x : d.x, ay = d.y < 0 ? -d.y : d.y;
      if (ax + ay == 1) return true;
      if (ax == ay) return isFree(x + d.x, y) || isFree(x, y + d.y);
      return ax == 2 ? isFree(x + d.x / 2, y) : isFree(x, y + d.y / 2);
    }

    // Is the grain right below falling away? Then this one goes with it, in the same step
    bool lostSupport(unsigned i) const {
      const Dir &d = dirs[0][dirs[0][0].x * dirs[0][0].x + dirs[0][0].y * dirs[0][0].y > 2 ? 1 : 0];
      const int x = (px[i] >> 8) + d.x, y = (py[i] >> 8) + d.y;
      if (x < 0 || y < 0 || x >= int(hd->w) || y >= int(hd->h)) return false;
      const int j = grainAt(x, y);
      return j >= 0 && !rest[j] && vx[j] * d.ux + vy[j] * d.uy > 3.0f * V_UNIT;
    }

    SAND_HOT void move(unsigned i, float dt, bool pulled) {
      const int w = hd->w, h = hd->h;
      const int x = px[i] >> 8, y = py[i] >> 8;
      const float u = vx[i] / V_UNIT, v = vy[i] / V_UNIT;
      const float fx = px[i] * (1.0f / 256.0f) + u * dt, fy = py[i] * (1.0f / 256.0f) + v * dt;
      const int nx = int(floorf(fx)), ny = int(floorf(fy));
      if (nx == x && ny == y) {
        px[i] = uint16_t(fx * 256.0f); py[i] = uint16_t(fy * 256.0f);
        if (!pulled && u * u + v * v < 9.0f) rest[i] = 1;
        return;
      }

      // what is in the way: -2 nothing, -1 the edge, otherwise a grain
      int hit = -2;
      auto look = [&](int cx, int cy) { return cx < 0 || cy < 0 || cx >= w || cy >= h || occ[cy * w + cx] == WALL ? -1 : occ[cy * w + cx] ? int(occ[cy * w + cx]) - 1 : -2; };
      hit = look(nx, ny);
      if (hit == -2 && nx != x && ny != y) {
        const int a = look(nx, y), b = look(x, ny);
        if (a != -2 && b != -2) hit = a > b ? a : b;
      }
      if (hit == -2) {
        occ[y * w + x] = 0;
        occ[ny * w + nx] = i + 1;
        px[i] = uint16_t(fx * 256.0f); py[i] = uint16_t(fy * 256.0f);
        return;
      }

      if (hit >= 0 && !rest[hit]) {
        // the one in front is moving as well: go on together
        const float hu = vx[hit] / V_UNIT, hv = vy[hit] / V_UNIT;
        vx[i] = int16_t((u * 0.3f + hu * 0.7f) * V_UNIT);
        vy[i] = int16_t((v * 0.3f + hv * 0.7f) * V_UNIT);
        if ((pulled || swirls) && u * u + v * v > 25.0f) return;
      } else if (hit >= 0) {
        // a hit loosens the grain below, so that an avalanche grows deeper than one grain
        if (u * u + v * v > 400.0f && (bits() & 1)) {
          rest[hit] = 0;
          vx[hit] = int16_t(u * 0.5f * V_UNIT); vy[hit] = int16_t(v * 0.5f * V_UNIT);
        }
      }

      if (!pulled) { vx[i] = vy[i] = 0; rest[i] = 1; return; }

      // slide on, faster and faster
      float tx, ty;
      if (const Dir *d = findWay(x, y, dirs[bits() & 1], go, tx, ty)) {
        // climbing makes tired, or single grains would wander about for ever
        if (d->down < 0.02f && (bits() & 15) == 0) { vx[i] = vy[i] = 0; rest[i] = 2; return; }
        float along = (u * tx + v * ty) * 0.97f;
        if (along < crawl) along = crawl;
        vx[i] = int16_t(along * tx * V_UNIT); vy[i] = int16_t(along * ty * V_UNIT);
        const float reach = d->x * d->ux + d->y * d->uy;   // length of this move
        if (rnd() * reach < along * dt) {
          const int cx = x + d->x, cy = y + d->y;
          occ[y * w + x] = 0;
          occ[cy * w + cx] = i + 1;
          px[i] = (cx << 8) | 128; py[i] = (cy << 8) | 128;
        }
        return;
      }

      // nowhere to go: a fast one bounces a little, the others lie down
      if (u * u + v * v > 4900.0f && (bits() & 3) == 0) {
        vx[i] = int16_t((-0.12f * u + (rnd() - 0.5f) * 40.0f) * V_UNIT);
        vy[i] = int16_t((-0.12f * v + (rnd() - 0.5f) * 40.0f) * V_UNIT);
      } else {
        vx[i] = vy[i] = 0;
        rest[i] = 1;
      }
    }
};

}  // namespace tiltsand
