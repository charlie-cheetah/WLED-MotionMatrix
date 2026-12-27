#pragma once
/*
 * Mercury for small LED matrices: silver drops that roll, run together and burst when shaken.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * The metal is made of up to MAX_PARTICLES small beads that push each other away when too close and pull
 * on each other when a little apart ("double density relaxation", Clavet, Beaudoin and Poulin 2005).
 * The pull is the surface tension: beads gather into round drops, drops that touch become one, and a
 * hard shake tears them apart. Nothing in the code knows what a drop is.
 *
 * The picture: beads are added up to a field, its edge is the outline of the metal, and the slope of a
 * blurred copy says where the surface faces. That is lit like chrome: bright sky, dark horizon.
 *
 * Units: pixels and seconds, y grows DOWN, like the screen. The state survives between frames and holds no
 * pointers, because WLED copies effect data with memcpy. The work area carries nothing over between frames.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "motion_core.h"

#ifndef MERCURY_HOT
#define MERCURY_HOT
#endif

namespace tiltmercury {

constexpr uint32_t MAGIC         = 0x4D455243;
constexpr unsigned MAX_PARTICLES = 600;
constexpr float    MAX_FILL      = 0.3f;    // largest share of the panel that the metal can take
constexpr float    MIN_AREA      = 1.5f;    // pixels covered by one bead; larger on large panels
constexpr float    REACH         = 2.8f;    // how far beads feel each other, in units of sqrt(area)
constexpr float    STILL_G       = 0.09f;   // smaller tilts do nothing: the sensor shows up to 0.08 g lying flat
constexpr float    MAX_DT        = 0.024f;  // longest step, seconds; step() divides longer ones
constexpr unsigned MAX_STEPS     = 3;
constexpr float    REST          = 2.2f;    // density at which beads neither push nor pull
constexpr float    PULL          = 110.0f;  // strength of the surface tension
constexpr float    PUSH          = 110.0f;  // how hard beads that are too close push back
constexpr float    TENSION       = 1700.0f;  // pull towards other metal farther away, which makes round drops of whole pools
constexpr float    FAR           = 4.6f;    // half width of the blur that says where other metal is, in units of sqrt(area)
constexpr float    VISC          = 3.0f;    // how much neighbours carry each other along, 1/s
constexpr float    HEAVY         = 700.0f;  // most fall (pixels/s^2) times the depth of the pool in beads: a deeper one would boil
constexpr float    KICK          = 28.0f;   // how hard a shake throws the metal, panel lengths/s^2
constexpr float    LIFT          = 0.45f;   // share of the kick that goes upwards at the start of a shake ...
constexpr float    LIFT_LATER    = 0.1f;    // ... and after LIFT_TIME: a long one would pin the metal to the top
constexpr float    LIFT_TIME     = 0.25f;
constexpr float    FASTEST       = 3.0f;    // rad/s: turning the panel faster has no more effect
constexpr float    GROW_TIME     = 0.9f;    // seconds in which a new drop appears

struct Params {
  float dt;       // seconds
  unsigned count; // beads wanted, from countFor()
  float gx, gy;   // pull along the panel, in g
  float force;    // pixels/s^2 for 1 g
  float jolt;     // strength of a shake in g, 0 = none
  float splash;   // how far a shake throws the metal, 1 = normal, 0 = not at all
  float drip;     // drops per second that run down from the top, taken from the pool
  float real = 0.0f;   // seconds, if dt is slowed down or sped up: a shake by hand lasts as long as it lasts. 0 = dt
  float turn = 0.0f;   // how fast the panel is turned clockwise, rad/s
};

class Mercury {
  public:
    struct Header {
      uint32_t magic;
      uint16_t w, h;
      uint16_t count;       // beads in use
      uint16_t again;       // owned by the caller
      uint32_t rng;
      uint32_t lastMs;      // owned by the caller
      float    stepMs;      // owned by the caller
      float    upX, upY;    // where the light comes from: away from gravity, follows with a delay
      float    loose;       // 1 right after a shake: the surface tension is weak
      float    burst;       // seconds left of a shake made by splash()
      float    gust;        // seconds until a shake pushes in other directions
      float    shaken;      // seconds that the present shake has lasted
      float    nextDrip;    // seconds
      float    nextShow;    // owned by the caller
      uint32_t pattern;     // of the present push
      float    turned;      // how fast the panel was turned in the last step
    };

    static unsigned capacityFor(unsigned w, unsigned h) { return unsigned(w * h * MAX_FILL / areaFor(w, h)) + 1; }
    static size_t stateSize(unsigned w, unsigned h) { Mercury m; return m.layoutState(nullptr, w, h); }
    static size_t workSize(unsigned w, unsigned h)  { Mercury m; m.layoutState(nullptr, w, h); return m.layoutWork(nullptr); }

    Header  *hd = nullptr;
    float   *x, *y, *u, *v;   // beads: place and speed
    float   *dens;            // how many others are around, about REST inside a drop
    uint8_t *grown;           // 0..255, new ones appear slowly and do not move before that
    // the picture, filled by render()
    uint8_t *cover, *shade;

    // Call on every frame. Returns true if the state was new and has been set up.
    bool attach(uint8_t *state, uint8_t *work, unsigned w, unsigned h, unsigned wanted, uint32_t seed) {
      const size_t bytes = layoutState(state, w, h);
      layoutWork(work);
      if (hd->magic == MAGIC && hd->w == w && hd->h == h && hd->count <= capacity) return false;
      memset(state, 0, bytes);
      hd->magic = MAGIC;
      hd->w = w; hd->h = h;
      hd->rng = seed | 1;
      hd->upY = -1.0f;
      hd->nextDrip = 2.0f;
      // drops of many sizes all over the panel
      if (wanted > capacity) wanted = capacity;
      while (hd->count < wanted) {
        unsigned n = 2 + unsigned(rnd() * rnd() * 40.0f);
        if (n > wanted - hd->count) n = wanted - hd->count;
        // a free place, if there is one: beads on top of each other would burst apart
        float px = 0.0f, py = 0.0f;
        const float r = unit * 0.58f * sqrtf(float(n)) + 0.8f * reach;
        for (unsigned tries = 0; tries < 30; tries++) {
          px = r + rnd() * (w - 2.0f * r); py = r + rnd() * (h - 2.0f * r);
          bool taken = false;
          for (unsigned i = 0; i < hd->count && !taken; i++) taken = (x[i] - px) * (x[i] - px) + (y[i] - py) * (y[i] - py) < r * r;
          if (!taken) break;
        }
        drop(px, py, n, 255);
      }
      return true;
    }

    static unsigned countFor(unsigned w, unsigned h, float fill) {
      const unsigned n = unsigned(w * h * fill / areaFor(w, h)), most = capacityFor(w, h);
      return n < 1 ? 1 : n > most ? most : n;
    }

    // Bursts the metal without a shake of the panel
    void splash() { hd->burst = 0.12f; hd->gust = 0.0f; }

    MERCURY_HOT void step(const Params &wanted) {
      Params p = wanted;
      if (!(p.dt > 0.001f)) p.dt = 0.001f;
      unsigned steps = 1;
      while (p.dt > MAX_DT * steps && steps < MAX_STEPS) steps++;
      if (!(p.real > 0.0f && p.real < 0.1f)) p.real = p.dt < 0.1f ? p.dt : 0.1f;
      p.dt /= steps; p.real /= steps;
      if (p.dt > MAX_DT) p.dt = MAX_DT;
      if (!(p.gx > -8.0f && p.gx < 8.0f) || !(p.gy > -8.0f && p.gy < 8.0f)) p.gx = p.gy = 0.0f;   // broken input
      if (!(p.jolt > 0.0f)) p.jolt = 0.0f;
      if (!(p.force > 0.0f)) p.force = 0.0f;

      float ax = 0.0f, ay = 0.0f;
      const float g = sqrtf(p.gx * p.gx + p.gy * p.gy);
      if (g > STILL_G) {
        float fall = p.force * ((g < 1.5f ? g : 1.5f) - STILL_G) / (1.0f - STILL_G);   // starts softly
        // the depth of the pool: an even layer on one side, or a triangle in a corner
        const float sx = fabsf(p.gx) / g, sy = fabsf(p.gy) / g, metal = hd->count * area;
        const float layer = metal / (sy * hd->w + sx * hd->h), corner = 0.95f * sqrtf(2.0f * metal * sx * sy);
        const float most = HEAVY * area / (layer > corner ? layer : corner);
        if (fall > most) fall = most;
        ax = p.gx / g * fall; ay = p.gy / g * fall;
        // the light turns with a delay, and the short way round
        const float toX = -p.gx / g, toY = -p.gy / g, follow = p.dt * steps * 4.0f;
        const float turn = hd->upX * toY - hd->upY * toX < 0.0f ? -1.0f : 1.0f;
        const bool  behind = hd->upX * toX + hd->upY * toY < 0.0f;   // more than a quarter turn: first a quarter
        const float nx = hd->upX + ((behind ? -hd->upY * turn : toX) - hd->upX) * follow;
        const float ny = hd->upY + ((behind ?  hd->upX * turn : toY) - hd->upY) * follow;
        const float l = 1.0f / sqrtf(nx * nx + ny * ny);   // the two are never opposite, so this is not 0
        hd->upX = nx * l; hd->upY = ny * l;
        drip(p.drip, p.dt * steps);
      }
      adjust(p.count, g > STILL_G);
      gather();
      for (unsigned s = 0; s < steps; s++) {
        shake(p);
        swirl(p, g);
        move(p, ax, ay);
        sort();
        relax(p);
        finish(p);
      }
    }

    // Fills cover[] and shade[]
    MERCURY_HOT void render() {
      const int w = hd->w, h = hd->h;
      const unsigned pixels = w * h;
      for (unsigned i = 0; i < pixels; i++) field[i] = 0.0f;
      const float R = 1.65f * unit, inv = 1.0f / (R * R), full = 3.0f / (3.1415927f * R * R) * area;
      const float *const X = x, *const Y = y;
      for (unsigned i = 0, n = hd->count; i < n; i++) {
        const float cx = X[i], cy = Y[i], much = full * grown[i] * (1.0f / 255.0f);
        int x0 = int(cx - R - 0.5f), x1 = int(cx + R + 0.5f), y0 = int(cy - R - 0.5f), y1 = int(cy + R + 0.5f);
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > w - 1) x1 = w - 1;
        if (y1 > h - 1) y1 = h - 1;
        for (int py = y0; py <= y1; py++) {
          const float oy = py + 0.5f - cy, rest = 1.0f - oy * oy * inv;
          if (rest <= 0.0f) continue;
          float *to = field + py * w + x0;
          for (int px = x0; px <= x1; px++, to++) {
            const float ox = px + 0.5f - cx, q = rest - ox * ox * inv;
            if (q > 0.0f) *to += much * q * q;
          }
        }
      }
      // the outline, about one pixel soft
      for (unsigned i = 0; i < pixels; i++) {
        float c = (field[i] - 0.24f) * 2.8f;
        c = c < 0.0f ? 0.0f : c > 1.0f ? 1.0f : c;
        cover[i] = uint8_t(c * 255.0f);
        field[i] = c;
      }
      // a rounded surface
      const int r = unit > 1.5f ? int(2.0f * unit) : 3;   // never above far
      blur(r);
      const float steep = 2.6f * r, ux = hd->upX, uy = hd->upY;
      const float lx = ux * 0.8f - uy * 0.6f, ly = uy * 0.8f + ux * 0.6f;   // light from above, a little from the side
      for (int py = 0; py < h; py++)
        for (int px = 0; px < w; px++) {
          const unsigned i = py * w + px;
          if (!cover[i]) { shade[i] = 0; continue; }
          const float nx = (at(px - 1, py) - at(px + 1, py)) * steep, ny = (at(px, py - 1) - at(px, py + 1)) * steep;
          const float up = nx * ux + ny * uy, light = nx * lx + ny * ly;
          const float len = 1.0f / (1.0f + nx * nx + ny * ny);   // cos^2 of the slope
          // mirrored sky: brightest where the surface faces up a little, dark at the lower rim
          float s = 0.50f + 0.6f * up * len;
          const float spec = light * len * 2.0f - 0.55f;
          if (spec > 0.0f) s += spec * 1.6f;
          s = s < 0.08f ? 0.08f : s > 1.0f ? 1.0f : s;
          shade[i] = uint8_t(s * 255.0f);
        }
    }

  private:
    unsigned capacity = 0, cols = 0, rows = 0, pix = 0, side = 0;
    int      far = 1;                                  // half width of the blur behind gather()
    float    area = 1.0f, unit = 1.0f, reach = 1.0f, perCell = 1.0f;   // of a bead, its square root, how far it feels others, 1/reach
    float   *oldX, *oldY, *du, *dv, *pullX, *pullY, *press, *tight, *field, *lineBuf;
    uint16_t *start, *order;

    static float areaFor(unsigned w, unsigned h) {
      const float a = w * h * MAX_FILL / MAX_PARTICLES;
      return a > MIN_AREA ? a : MIN_AREA;
    }

    template <typename T> static T *take(uint8_t *mem, size_t &at, size_t n) {
      at = (at + 3) & ~size_t(3);
      T *p = mem ? reinterpret_cast<T *>(mem + at) : nullptr;
      at += n * sizeof(T);
      return p;
    }

    size_t layoutState(uint8_t *mem, unsigned w, unsigned h) {
      capacity = capacityFor(w, h);
      area  = areaFor(w, h);
      unit  = sqrtf(area);
      reach = REACH * unit;
      perCell = 1.0f / reach;
      cols  = unsigned(w / reach) + 1;
      rows  = unsigned(h / reach) + 1;
      far   = int(FAR * unit + 0.5f);
      pix   = w * h;
      side  = w > h ? w : h;
      size_t at = 0;
      hd = take<Header>(mem, at, 1);
      x = take<float>(mem, at, capacity); y = take<float>(mem, at, capacity);
      u = take<float>(mem, at, capacity); v = take<float>(mem, at, capacity);
      dens  = take<float>(mem, at, capacity);
      grown = take<uint8_t>(mem, at, capacity);
      return (at + 3) & ~size_t(3);
    }

    size_t layoutWork(uint8_t *mem) {
      size_t at = 0;
      oldX = take<float>(mem, at, capacity); oldY = take<float>(mem, at, capacity);
      du = take<float>(mem, at, capacity);   dv = take<float>(mem, at, capacity);
      pullX = take<float>(mem, at, capacity); pullY = take<float>(mem, at, capacity);
      press = take<float>(mem, at, capacity); tight = take<float>(mem, at, capacity);
      field   = take<float>(mem, at, pix);
      lineBuf = take<float>(mem, at, 2 * side + 2 * far);
      start = take<uint16_t>(mem, at, cols * rows + 1);
      order = take<uint16_t>(mem, at, capacity);
      cover = take<uint8_t>(mem, at, pix);
      shade = take<uint8_t>(mem, at, pix);
      return (at + 3) & ~size_t(3);
    }

    float rnd() {   // 0..1, xorshift32
      uint32_t r = hd->rng;
      r ^= r << 13; r ^= r >> 17; r ^= r << 5;
      hd->rng = r;
      return (r >> 8) * (1.0f / 16777216.0f);
    }

    static float invSqrt(float a) {
      uint32_t i;
      float r;
      memcpy(&i, &a, 4);
      i = 0x5f3759df - (i >> 1);
      memcpy(&r, &i, 4);
      r *= 1.5f - 0.5f * a * r * r;
      return r;
    }

    void copy(unsigned to, unsigned from) {
      x[to] = x[from]; y[to] = y[from]; u[to] = u[from]; v[to] = v[from];
      dens[to] = dens[from]; grown[to] = grown[from];
    }

    // Puts bead i into place k of a round drop
    void put(unsigned i, float cx, float cy, unsigned k, uint8_t size) {
      const float r = unit * 0.58f * sqrtf(float(k)), a = 2.39996f * k;   // like the seeds of a sunflower
      x[i] = inside(cx + r * cosf(a), hd->w);
      y[i] = inside(cy + r * sinf(a), hd->h);
      u[i] = v[i] = 0.0f;
      dens[i]  = REST;
      grown[i] = size;
    }
    void drop(float cx, float cy, unsigned n, uint8_t size) {
      for (unsigned k = 0; k < n && hd->count < capacity; k++) put(hd->count++, cx, cy, k, size);
    }

    float inside(float a, float size) const {
      const float m = size > 1.4f * unit ? 0.7f * unit : 0.5f * size;
      return a >= m ? (a <= size - m ? a : size - m) : m;   // NaN ends up at the wall
    }

    // Looks for a free place for a new drop at the side that is up, or anywhere if the panel lies flat
    bool place(float &px, float &py, bool tilted) {
      const float w = hd->w, h = hd->h, edge = 3.0f * unit, clear = 2.5f * reach;
      for (unsigned tries = 0; tries < 4; tries++) {
        px = w * (0.05f + 0.9f * rnd()); py = h * (0.05f + 0.9f * rnd());
        if (tilted) {
          if (fabsf(hd->upX) * h > fabsf(hd->upY) * w) px = hd->upX > 0.0f ? w - edge : edge;
          else                                         py = hd->upY > 0.0f ? h - edge : edge;
        }
        bool taken = false;
        for (unsigned i = 0; i < hd->count && !taken; i++) taken = fabsf(x[i] - px) < clear && fabsf(y[i] - py) < clear;
        if (!taken) return true;
      }
      return false;
    }

    // Moves the amount of metal towards n: new drops appear at the top, or beads vanish here and there
    void adjust(unsigned n, bool tilted) {
      if (n > capacity) n = capacity;
      if (n < 1) n = 1;
      for (unsigned k = 0; k < 6 && hd->count > n; k++) { hd->count--; copy(unsigned(rnd() * (hd->count + 1)), hd->count); }
      float px, py;
      if (hd->count < n && place(px, py, tilted)) {
        const unsigned size = 6 + unsigned(rnd() * 10.0f), most = n - hd->count;
        drop(px, py, most < size ? most : size, 0);
      }
    }

    // Now and then a few beads of the pool come back as a drop at the top
    void drip(float perSecond, float dt) {
      if (!(perSecond > 0.0f)) return;
      hd->nextDrip -= dt;
      if (hd->nextDrip > 0.0f) return;
      hd->nextDrip = (0.4f + 1.2f * rnd()) / perSecond;
      float px, py;
      if (!place(px, py, true)) return;
      unsigned n = 4 + unsigned(rnd() * rnd() * 26.0f), k = 0;
      const unsigned most = hd->count / 6 + 1;
      if (n > most) n = most;
      for (unsigned tries = 0; tries < 60 && k < n; tries++) {
        const unsigned i = unsigned(rnd() * hd->count);
        if (dens[i] > 0.8f * REST && grown[i] == 255) put(i, px, py, k++, 0);
      }
    }

    // Beads are drawn towards where there is more metal within a few pixels. Seen from far away this is
    // surface tension: inside a drop the pulls cancel out, at its edge they point inwards
    MERCURY_HOT void gather() {
      const int w = hd->w, h = hd->h;
      for (unsigned i = 0; i < pix; i++) field[i] = 0.0f;
      for (unsigned i = 0; i < hd->count; i++) {
        const float fx = x[i] - 0.5f, fy = y[i] - 0.5f, much = area * grown[i] * (1.0f / 255.0f);
        const int cx = fx > 0.0f ? int(fx) : 0, cy = fy > 0.0f ? int(fy) : 0;
        const float tx = fx > cx ? fx - cx : 0.0f, ty = fy > cy ? fy - cy : 0.0f;
        const unsigned k = cy * w + cx, right = cx + 1 < w ? 1 : 0, down = cy + 1 < h ? w : 0;
        field[k]                += much * (1.0f - tx) * (1.0f - ty);
        field[k + right]        += much * tx * (1.0f - ty);
        field[k + down]         += much * (1.0f - tx) * ty;
        field[k + down + right] += much * tx * ty;
      }
      blur(far);
      const float s = 0.5f * TENSION * area * (1.0f - 0.9f * hd->loose);
      for (unsigned i = 0; i < hd->count; i++) {
        const float fx = x[i] - 0.5f, fy = y[i] - 0.5f;
        pullX[i] = s * (smooth(fx + 1.0f, fy) - smooth(fx - 1.0f, fy));
        pullY[i] = s * (smooth(fx, fy + 1.0f) - smooth(fx, fy - 1.0f));
      }
    }
    // between the middles of the pixels; nothing outside the panel
    float smooth(float fx, float fy) const {
      const int cx = int(fx + 4.0f) - 4, cy = int(fy + 4.0f) - 4;
      const float tx = fx - cx, ty = fy - cy;
      return (raw(cx, cy) * (1.0f - tx) + raw(cx + 1, cy) * tx) * (1.0f - ty) + (raw(cx, cy + 1) * (1.0f - tx) + raw(cx + 1, cy + 1) * tx) * ty;
    }
    float raw(int px, int py) const { return px < 0 || py < 0 || px >= hd->w || py >= hd->h ? 0.0f : field[py * hd->w + px]; }

    MERCURY_HOT void shake(const Params &p) {
      hd->loose -= p.dt * 0.8f;
      if (hd->loose < 0.0f) hd->loose = 0.0f;
      float jolt = p.jolt;
      const float time = jolt > 0.0f ? p.real : p.dt;
      if (hd->burst > 0.0f) { hd->burst -= p.dt; if (jolt < 1.0f) jolt = 1.0f; }
      if (jolt <= 0.0f || p.splash <= 0.0f) {   // the reading drops to 0 for moments during a shake too
        hd->shaken = hd->shaken > 0.5f * p.real ? hd->shaken - 0.5f * p.real : 0.0f;
        return;
      }
      const float lift = hd->shaken < LIFT_TIME ? LIFT : LIFT_LATER * (p.dt < p.real ? p.dt / p.real : 1.0f);   // in slow motion the metal falls more slowly too
      hd->shaken = hd->shaken + time < 2.0f * LIFT_TIME ? hd->shaken + time : 2.0f * LIFT_TIME;
      jolt = (jolt < 1.0f ? 0.3f + 0.7f * jolt : 1.0f) * p.splash;
      hd->loose = jolt < 1.0f ? jolt : 1.0f;
      hd->gust -= time;
      if (hd->gust <= 0.0f) {
        hd->gust = 0.15f;
        rnd();
        hd->pattern = hd->rng;
      }
      // neighbouring patches of metal are thrown in different directions, a little more upwards
      const float kick = jolt * KICK * side * time, patch = 1.0f / (1.3f * reach);
      const float ox = (hd->pattern & 255) * (1.0f / 256.0f), oy = (hd->pattern >> 8 & 255) * (1.0f / 256.0f);
      for (unsigned i = 0; i < hd->count; i++) {
        uint32_t c = hd->pattern + unsigned(x[i] * patch + ox) * 0x9E3779B1u + unsigned(y[i] * patch + oy) * 0x85EBCA77u;
        c ^= c >> 15; c *= 0x2C1B3C6Du; c ^= c >> 13;
        u[i] += (float(c & 1023) * (1.0f / 512.0f) - 1.0f + lift * hd->upX + 0.5f * (rnd() - 0.5f)) * kick;
        v[i] += (float(c >> 10 & 1023) * (1.0f / 512.0f) - 1.0f + lift * hd->upY + 0.5f * (rnd() - 0.5f)) * kick;
      }
    }

    void swirl(const Params &p, float g) {
      const tiltmotion::Swirl s(hd->turned, p.turn, g, p.dt, FASTEST, hd->w, hd->h);
      if (s.any()) for (unsigned i = 0; i < hd->count; i++) s.add(x[i], y[i], u[i], v[i]);
    }

    MERCURY_HOT void move(const Params &p, float ax, float ay) {
      const float most = 0.9f * reach / p.dt, most2 = most * most;
      const int more = int(p.dt * (255.0f / GROW_TIME)) + 1;
      for (unsigned i = 0; i < hd->count; i++) {
        oldX[i] = x[i]; oldY[i] = y[i];
        if (grown[i] < 255) { const int s = grown[i] + more; grown[i] = s < 255 ? s : 255; u[i] = v[i] = 0.0f; continue; }
        // small drops are held back more, so the large ones catch up with them
        float lone = 1.0f - dens[i] * (1.0f / REST);
        if (lone < 0.0f) lone = 0.0f;
        const float keep = 1.0f / (1.0f + (0.9f + 2.2f * lone) * p.dt);
        float a = (u[i] + (ax + pullX[i]) * p.dt) * keep, b = (v[i] + (ay + pullY[i]) * p.dt) * keep;
        const float s2 = a * a + b * b;
        if (!(s2 < most2)) { const float s = s2 < 1e30f ? most * invSqrt(s2) : 0.0f; a = s > 0.0f ? a * s : 0.0f; b = s > 0.0f ? b * s : 0.0f; }
        u[i] = a; v[i] = b;
        x[i] = inside(x[i] + a * p.dt, hd->w);
        y[i] = inside(y[i] + b * p.dt, hd->h);
      }
    }

    unsigned cellOf(float px, float py) const { return unsigned(py * perCell) * cols + unsigned(px * perCell); }

    MERCURY_HOT void sort() {
      const unsigned cells = cols * rows, n = hd->count;
      memset(start, 0, (cells + 1) * sizeof(uint16_t));
      for (unsigned i = 0; i < n; i++) start[cellOf(x[i], y[i])]++;
      unsigned sum = 0;
      for (unsigned c = 0; c < cells; c++) { sum += start[c]; start[c] = sum; }
      start[cells] = sum;
      for (unsigned i = n; i-- > 0; ) order[--start[cellOf(x[i], y[i])]] = i;
    }

    // Calls what(i, k, end, from, to) for every bead i. Its neighbours are order[k..end) and order[from..to), and
    // every pair of beads turns up once
    template <typename F> MERCURY_HOT __attribute__((always_inline)) void beads(F what) {
      const uint16_t *first = start, *id = order;
      const unsigned nc = cols, nr = rows;
      for (unsigned cy = 0; cy < nr; cy++) for (unsigned cx = 0; cx < nc; cx++) {
        const unsigned c = cy * nc + cx, right = cx + 1 < nc ? 1 : 0;
        // the rest of this cell and the next one, then three cells of the row below
        const unsigned mine = first[c + 1], end = first[c + right + 1];
        const unsigned from = cy + 1 < nr ? first[c + nc - (cx ? 1 : 0)] : 0, to = cy + 1 < nr ? first[c + nc + right + 1] : 0;
        for (unsigned k = first[c]; k < mine; k++) what(id[k], k + 1, end, from, to);
      }
    }

    // Pushes and pulls between neighbours. Both beads of a pair get the same share, so nothing moves the metal as a whole.
    // The compiler cannot know that j is never i and would load and store bead i again for every pair, so it is kept in locals
    MERCURY_HOT void relax(const Params &p) {
      const unsigned n = hd->count;
      const float reach2 = reach * reach, inv = 1.0f / reach, dt2 = 0.5f * p.dt * p.dt * unit;
      const uint16_t *const id = order;
      float *const X = x, *const Y = y, *const D = dens, *const T = tight, *const P = press, *const DU = du, *const DV = dv;
      const float *const U = u, *const V = v;
      for (unsigned i = 0; i < n; i++) D[i] = T[i] = DU[i] = DV[i] = 0.0f;
      // first how crowded it is around everyone
      beads([&](unsigned i, unsigned m, unsigned last, unsigned from, unsigned to) {
        const float xi = X[i], yi = Y[i];
        float di = D[i], ti = T[i];
        for (unsigned part = 0; part < 2; part++, m = from, last = to) for (; m < last; m++) {
          const unsigned j = id[m];
          const float ox = X[j] - xi, oy = Y[j] - yi, r2 = ox * ox + oy * oy;
          if (!(r2 < reach2)) continue;
          const float q = r2 > 1e-6f ? 1.0f - r2 * invSqrt(r2) * inv : 1.0f;
          if (q <= 0.0f) continue;
          const float q2 = q * q, q3 = q2 * q;
          di += q2; D[j] += q2;
          ti += q3; T[j] += q3;
        }
        D[i] = di; T[i] = ti;
      });
      for (unsigned i = 0; i < n; i++) {
        // limited, or beads that were pressed together would explode
        P[i] = PULL * ((D[i] < 10.0f ? D[i] : 10.0f) - REST) * dt2;
        T[i] = PUSH * (T[i] < 8.0f ? T[i] : 8.0f) * dt2;
      }
      beads([&](unsigned i, unsigned m, unsigned last, unsigned from, unsigned to) {
        const float ui = U[i], vi = V[i], pi = P[i], ti = T[i];
        float xi = X[i], yi = Y[i], dui = DU[i], dvi = DV[i];
        for (unsigned part = 0; part < 2; part++, m = from, last = to) for (; m < last; m++) {
          const unsigned j = id[m];
          const float ox = X[j] - xi, oy = Y[j] - yi, r2 = ox * ox + oy * oy;
          if (!(r2 < reach2)) continue;
          float dx = 0.6f, dy = 0.8f, q = 1.0f;   // in the same place: any direction will do
          if (r2 > 1e-6f) { const float s = invSqrt(r2); dx = ox * s; dy = oy * s; q = 1.0f - r2 * s * inv; }
          if (q <= 0.0f) continue;
          const float a = q * (U[j] - ui), b = q * (V[j] - vi);
          dui += a; DU[j] -= a;
          dvi += b; DV[j] -= b;
          const float d = (pi + P[j] + (ti + T[j]) * q) * q;
          X[j] += dx * d; Y[j] += dy * d;
          xi -= dx * d; yi -= dy * d;
        }
        X[i] = xi; Y[i] = yi; DU[i] = dui; DV[i] = dvi;
      });
    }

    MERCURY_HOT void finish(const Params &p) {
      const float inv = 1.0f / p.dt, thick = VISC * p.dt;
      for (unsigned i = 0; i < hd->count; i++) {
        if (grown[i] < 255) { x[i] = oldX[i]; y[i] = oldY[i]; continue; }
        const float wantU = u[i], wantV = v[i];
        const float nx = inside(x[i], hd->w), ny = inside(y[i], hd->h);
        const bool hitX = nx != x[i] || nx <= 0.7f * unit || nx >= hd->w - 0.7f * unit, hitY = ny != y[i] || ny <= 0.7f * unit || ny >= hd->h - 0.7f * unit;
        x[i] = nx; y[i] = ny;
        u[i] = (nx - oldX[i]) * inv + du[i] * thick;
        v[i] = (ny - oldY[i]) * inv + dv[i] * thick;
        if (hitX && fabsf(wantU) > 0.3f * side) u[i] = -0.3f * wantU;
        if (hitY && fabsf(wantV) > 0.3f * side) v[i] = -0.3f * wantV;
      }
    }

    float at(int px, int py) const {
      if (px < 0) px = 0;
      if (py < 0) py = 0;
      if (px >= hd->w) px = hd->w - 1;
      if (py >= hd->h) py = hd->h - 1;
      return field[py * hd->w + px];
    }

    // Twice the mean over 2r+1 pixels, across and down, exact also at the edges of the panel: what runs over
    // an edge counts on its way back. Otherwise the walls would push the metal away
    MERCURY_HOT void blur(int r) {
      const int w = hd->w, h = hd->h;
      for (int py = 0; py < h; py++) blurLine(field + py * w, w, 1, r);
      for (int px = 0; px < w; px++) blurLine(field + px, h, w, r);
    }
    MERCURY_HOT void blurLine(float *f, int n, int stride, int r) {
      const float inv = 1.0f / ((2 * r + 1) * (2 * r + 1));
      // once[k] is the sum of f over k - 2r .. k, so it belongs to place k - r; the second sum shifts it back
      float *was = lineBuf, *once = lineBuf + n, sum = 0.0f;
      const int wide = 2 * r + 1, all = n + 2 * r;
      const float *from = f;
      for (int k = 0; k < n; k++, from += stride) was[k] = *from;
      // three stretches: the window comes in, runs along, goes out. On tiny panels it is wider than the line
      const int in = n < wide ? n : wide;
      int k = 0;
      for (; k < in; k++) { sum += was[k]; once[k] = sum; }
      for (; k < wide && k < all; k++) once[k] = sum;
      for (; k < n; k++)   { sum += was[k] - was[k - wide]; once[k] = sum; }
      for (; k < all; k++) { sum -= was[k - wide]; once[k] = sum; }
      sum = 0.0f;
      for (k = 0; k < wide; k++) sum += once[k];
      for (k = 0; k < n - 1; k++, f += stride) {
        *f = sum * inv;
        sum += once[k + wide] - once[k];
      }
      *f = sum * inv;
    }
};

}  // namespace tiltmercury
