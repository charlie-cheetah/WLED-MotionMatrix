#pragma once
/*
 * Coloured ink in water for small LED matrices.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * The whole panel is full of water. What is computed is how fast it spins at every place (the vorticity) on a grid of
 * about two pixels, and from that how it flows. Written this way the water can neither pile up nor vanish, and whirls
 * live long. Ink is a little heavier than water: where it is, the water is pulled down, and the edges of every streak
 * roll up into whirls. The ink itself has the full resolution of the panel, with its colour as red, green and blue, so
 * that inks mix where they meet.
 *
 * When the panel is turned, the water stays where it is in the room, so on the panel it spins the other way round.
 *
 * y grows DOWN, like the screen, so a positive spin is clockwise. The state survives between frames and holds no
 * pointers, because WLED copies effect data with memcpy.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

#ifndef INK_HOT
#define INK_HOT
#endif

namespace tiltink {

constexpr uint32_t MAGIC       = 0x494E4B31;
constexpr unsigned MAX_SOURCES = 5;
constexpr unsigned FULL        = 16384;    // ink that shines with full brightness
constexpr unsigned MOST        = 65000;    // rounding must not run over 65535
constexpr int      REACH       = 6;        // pixels that the ink can move in one step
constexpr unsigned ROWS        = 8;        // lines that wait until nobody reads the old ones any more: more than REACH + 1
constexpr unsigned MOVED       = 16;       // lines of the ink after the first step that are kept: at least 2 * REACH + 2
constexpr float    MAX_SPIN    = 60.0f;    // 1/s
constexpr float    MAX_TURN    = 12.0f;    // rad/s, turning the panel faster counts as this
constexpr float    CROWDED     = 0.30f;    // mean amount of ink above which less is added

struct Params {
  float dt      = 0.023f;   // seconds, scaled by the speed
  float real    = 0.023f;   // seconds, as the clock on the wall
  float gx = 0.0f, gy = 1.0f;   // pull along the panel, in g
  float force   = 60.0f;    // how fast pure ink is pulled, pixels/s^2 for 1 g
  float turn    = 0.0f;     // how the panel is being turned, rad/s, clockwise
  bool  feels   = false;    // turn comes from a gyroscope. Otherwise it is taken from the way gravity turns
  float jolt    = 0.0f;     // strength of a shake in g, 0 = none
  float ink     = 0.4f;     // 0..1 how much is poured in
  float fade    = 7.0f;     // seconds until a third is left
  float swirl   = 0.6f;     // 0..1 how long whirls live and how hard the ink shoots in
  const uint32_t *colors = nullptr;   // 256 colours of the ink, 0xRRGGBB
};

class Ink {
  public:
    struct Source {
      float   x, y;         // pixels
      float   side;         // -1..1 where along the upper edge
      float   angle;        // which way it shoots, while the panel lies flat
      float   left, age;    // seconds
      uint8_t color, on, spare[2];
    };
    struct Header {
      uint32_t magic;
      uint16_t w, h;
      uint32_t rng;
      uint32_t lastMs;      // owned by the caller
      float    stepMs;      // owned by the caller
      uint8_t  again;       // owned by the caller
      uint8_t  hue;         // of the next ink
      uint8_t  flip;        // direction of the next sweep
      uint8_t  known;       // was the direction of gravity seen before?
      float    dx, dy;      // smoothed direction of gravity
      float    ang;         // its angle in the step before
      float    turn;        // smoothed turning, when there is no gyroscope
      float    wasTurn;     // turning in the step before
      float    clock;
      float    rest;        // seconds until a shake counts again
      float    amount;      // mean amount of ink, 1 = everything full
      Source   source[MAX_SOURCES];
    };

    // Number of nodes along a side. The first and the last one lie on the glass
    static unsigned nodes(unsigned pixels, unsigned longest) {
      const unsigned cell = longest <= 72 ? 2 : (longest + 35) / 36;
      const unsigned n = pixels / cell + 1;
      return n < 5 ? 5 : n;
    }
    static size_t stateSize(unsigned w, unsigned h) {
      const size_t n = nodes(w, w > h ? w : h) * nodes(h, w > h ? w : h);
      return sizeof(Header) + 2 * n * sizeof(float) + 2 * w3(w) * h;
    }
    // Two blocks to work in. Small ones, because a large one ends up in slow memory on the ESP32
    static size_t waterSize(unsigned w, unsigned h) {
      const size_t nx = nodes(w, w > h ? w : h), n = nx * nodes(h, w > h ? w : h);
      return (4 * n + 2 * nx) * sizeof(float);
    }
    static size_t linesSize(unsigned w) { return 2 * (w3(w) * (MOVED + 3 * ROWS) + 2 * w * ROWS); }

    Header *hd = nullptr;

    // Call on every frame. state is kept, water and lines may hold anything. Returns true if the state was new and has been set up.
    bool attach(uint8_t *state, uint8_t *water, uint8_t *lines, unsigned w, unsigned h, uint32_t seed) {
      _w = w; _h = h; _s = w3(w);
      _nx = nodes(w, w > h ? w : h); _ny = nodes(h, w > h ? w : h);
      _cx = float(w) / (_nx - 1); _cy = float(h) / (_ny - 1);
      const size_t n = size_t(_nx) * _ny;
      hd    = reinterpret_cast<Header *>(state);
      _spin = reinterpret_cast<float *>(state + sizeof(Header));
      _psi  = _spin + n;
      _ink  = reinterpret_cast<uint16_t *>(_psi + n);
      _u    = reinterpret_cast<float *>(water);
      _v    = _u + n; _a = _v + n; _b = _a + n;
      _line = _b + n;
      _next = reinterpret_cast<uint16_t *>(lines);
      _wait = _next + size_t(_s) * MOVED;
      _low  = _wait + size_t(_s) * ROWS;
      _high = _low + size_t(_s) * ROWS;
      _way  = reinterpret_cast<int16_t *>(_high + size_t(_s) * ROWS);
      if (hd->magic == MAGIC && hd->w == w && hd->h == h) return false;
      memset(state, 0, stateSize(w, h));
      hd->magic = MAGIC;
      hd->w = w; hd->h = h;
      hd->rng = seed | 1;
      hd->hue = uint8_t(random() >> 24);
      hd->dy  = 1.0f;
      for (unsigned i = 0; i < MAX_SOURCES; i++) hd->source[i].left = 0.5f * i;   // one after another
      return true;
    }

    // Stirs the water in a few places. strength: 1 = well
    void stir(float strength) {
      const float side = _w < _h ? _w : _h;
      for (unsigned k = 0; k < 6; k++) {
        const float r = side * (0.10f + 0.10f * rnd()), x = _w * (0.1f + 0.8f * rnd()), y = _h * (0.1f + 0.8f * rnd());
        const float s = (k & 1 ? 1.0f : -1.0f) * (12.0f + 10.0f * rnd()) * strength;
        for (unsigned j = 1; j + 1 < _ny; j++)
          for (unsigned i = 1; i + 1 < _nx; i++) {
            const float ax = (i * _cx - x) / r, ay = (j * _cy - y) / r, q = 1.0f - 0.25f * (ax * ax + ay * ay);
            if (q > 0.0f) _spin[j * _nx + i] += s * q * q;
          }
      }
    }

    INK_HOT void step(const Params &p) {
      const float dt = limit(p.dt, 0.0005f, 0.08f), real = limit(p.real, 0.0005f, 0.08f);
      const float gx = p.gx == p.gx ? limit(p.gx, -3.0f, 3.0f) : 0.0f, gy = p.gy == p.gy ? limit(p.gy, -3.0f, 3.0f) : 0.0f;
      const float force = limit(p.force, 0.0f, 1000.0f), swirl = limit(p.swirl, 0.0f, 1.0f);
      hd->clock += dt;
      if (hd->clock > 62.831853f) hd->clock -= 62.831853f;   // sinf is slow for large numbers on the ESP32

      // which way is down. Lying flat it is nowhere, and the ink comes from the middle
      const float g = sqrtf(gx * gx + gy * gy);
      if (g > 0.12f) {
        const float k = 1.0f - expf(-real * 6.0f);
        float x = hd->dx + (gx / g - hd->dx) * k, y = hd->dy + (gy / g - hd->dy) * k;
        const float n = sqrtf(x * x + y * y);
        if (n > 0.05f) { hd->dx = x / n; hd->dy = y / n; }
        else           { hd->dx = gx / g; hd->dy = gy / g; }   // turned over at once
      }
      const float stand = smooth((g - 0.10f) / 0.15f);

      // the water does not turn with the panel
      float turn = 0.0f;
      if (p.feels) {
        turn = p.turn == p.turn ? limit(p.turn, -MAX_TURN, MAX_TURN) : 0.0f;
        hd->known = 0;
        hd->turn  = turn;
      } else if (g > 0.4f) {
        const float ang = atan2f(gy, gx);
        float d = hd->known ? hd->ang - ang : 0.0f;
        if (d > 3.1415927f)  d -= 6.2831853f;
        if (d < -3.1415927f) d += 6.2831853f;
        hd->ang = ang; hd->known = 1;
        hd->turn += (limit(d / real, -MAX_TURN, MAX_TURN) - hd->turn) * (1.0f - expf(-real * 12.0f));
        turn = hd->turn;
      } else {
        hd->known = 0;
        hd->turn *= expf(-real * 12.0f);
        turn = hd->turn;
      }
      const float slip = -2.0f * (turn - hd->wasTurn);
      hd->wasTurn = turn;

      if (hd->rest > 0.0f) hd->rest -= real;
      const float jolt = limit(p.jolt, 0.0f, 3.0f);
      if (jolt > 0.0f && hd->rest <= 0.0f) { stir(limit(0.4f + 0.8f * jolt, 0.0f, 1.5f)); hd->rest = 0.25f; }

      pull(gx * force * dt, gy * force * dt, slip, expf(-dt * (0.12f + 1.6f * (1.0f - swirl) * (1.0f - swirl))));
      pour(p, dt, stand, swirl);
      moveSpin(dt);
      solve();
      moveInk(dt, expf(-dt / limit(p.fade, 0.3f, 1000.0f)));
    }

    struct Pixel { uint8_t r, g, b; };

    // The picture. Where many inks have mixed they would all end as the same grey, so what is left of a colour is brought
    // out: a part of what red, green and blue have in common is taken away. White and grey ink stay as they are
    Pixel pixel(unsigned x, unsigned y) const {
      const uint16_t *c = _ink + size_t(y) * _s + 3 * x;
      const unsigned high = most(c);
      if (high < 60) return { 0, 0, 0 };
      const unsigned low = c[0] < c[1] ? (c[0] < c[2] ? c[0] : c[2]) : (c[1] < c[2] ? c[1] : c[2]);
      const unsigned grey = low - (low * low / high * 5 >> 3) - (low * 3 >> 3);   // 0 for pure and for grey ink
      // from ink to 0..255, 16 bits after the point. The brightness stays the same
      const unsigned light = high < FULL * 4 / 7 ? high * 7 / 4 : FULL;
      const unsigned k = light * 1020u / (high - grey);
      return { shine(c[0], grey, k), shine(c[1], grey, k), shine(c[2], grey, k) };
    }

    // for the tests
    float spinAt(unsigned i, unsigned j) const { return _spin[j * _nx + i]; }
    float flowX(unsigned i, unsigned j) const { return _u[j * _nx + i]; }
    float flowY(unsigned i, unsigned j) const { return _v[j * _nx + i]; }
    unsigned nx() const { return _nx; }
    unsigned ny() const { return _ny; }
    uint16_t *raw() { return _ink; }

  private:
    unsigned _w = 0, _h = 0, _s = 0, _nx = 0, _ny = 0;   // _s: numbers per line of the ink
    float    _cx = 1.0f, _cy = 1.0f;                      // size of a cell in pixels
    float    *_spin = nullptr, *_psi = nullptr, *_u = nullptr, *_v = nullptr, *_a = nullptr, *_b = nullptr, *_line = nullptr;
    uint16_t *_ink = nullptr, *_next = nullptr, *_wait = nullptr, *_low = nullptr, *_high = nullptr;
    int16_t  *_way = nullptr;

    // 3 numbers per pixel, an even count, so that whatever follows is aligned
    static unsigned w3(unsigned w) { return (3 * w + 1) & ~1u; }

    // broken input becomes the lower limit
    static float limit(float v, float lo, float hi) { return !(v > lo) ? lo : v > hi ? hi : v; }
    static float least(float a, float b) { return a < b ? a : b; }   // fminf is a call into a library on the ESP32
    static float largest(float a, float b) { return a > b ? a : b; }
    static float smooth(float t) { t = limit(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }
    uint32_t random() { uint32_t &r = hd->rng; r ^= r << 13; r ^= r >> 17; r ^= r << 5; return r; }
    float rnd() { return (random() >> 8) * (1.0f / 16777216.0f); }

    // Ink pulls the water along: it spins where there is more ink on one side than on the other
    INK_HOT void pull(float px, float py, float slip, float keep) {
      float *mass = _a;
      double sum = 0.0;
      for (unsigned j = 0; j < _ny; j++) {
        const unsigned y = unsigned(j * _cy + 0.5f), y1 = y < _h ? y : _h - 1, y0 = y ? (y - 1 < _h ? y - 1 : _h - 1) : 0;
        const uint16_t *r0 = _ink + size_t(y0) * _s, *r1 = _ink + size_t(y1) * _s;
        float row = 0.0f;
        for (unsigned i = 0; i < _nx; i++) {
          const unsigned x = unsigned(i * _cx + 0.5f), x1 = 3 * (x < _w ? x : _w - 1), x0 = 3 * (x ? (x - 1 < _w ? x - 1 : _w - 1) : 0);
          const unsigned m = most(r0 + x0) + most(r0 + x1) + most(r1 + x0) + most(r1 + x1);
          row += mass[j * _nx + i] = m * (0.25f / FULL);
        }
        sum += row;
      }
      hd->amount = float(sum / (_nx * _ny));
      const float ax = py * 0.5f / _cx, ay = px * 0.5f / _cy;
      for (unsigned j = 1; j + 1 < _ny; j++)
        for (unsigned i = 1; i + 1 < _nx; i++) {
          const unsigned k = j * _nx + i;
          _spin[k] = (_spin[k] + slip + ax * (mass[k + 1] - mass[k - 1]) - ay * (mass[k + _nx] - mass[k - _nx])) * keep;
        }
    }
    static uint8_t shine(unsigned c, unsigned grey, unsigned k) { const unsigned v = (c > grey ? c - grey : 0) * k >> 16; return v > 255 ? 255 : v; }
    static unsigned most(const uint16_t *c) { const unsigned a = c[0] > c[1] ? c[0] : c[1]; return a > c[2] ? a : c[2]; }

    // Where ink comes in at the upper edge
    void place(const Source &s, float stand, float &x, float &y) const {
      const float hw = 0.5f * _w, hh = 0.5f * _h, side = hw < hh ? hw : hh;
      const float ux = -hd->dx, uy = -hd->dy, ex = 0.86f * hw, ey = 0.86f * hh;
      const float half = 0.72f * (fabsf(uy) * hw + fabsf(ux) * hh);
      const float qx = limit(-uy * s.side * half, -ex, ex), qy = limit(ux * s.side * half, -ey, ey);
      // from there upwards until the edge
      float t = 1e6f;
      if (fabsf(ux) > 1e-3f) t = least(t, ((ux > 0.0f ? ex : -ex) - qx) / ux);
      if (fabsf(uy) > 1e-3f) t = least(t, ((uy > 0.0f ? ey : -ey) - qy) / uy);
      const float fx = -0.5f * side * cosf(s.angle), fy = -0.5f * side * sinf(s.angle);
      x = hw + fx + (qx + ux * t - fx) * stand;
      y = hh + fy + (qy + uy * t - fy) * stand;
    }

    void pour(const Params &p, float dt, float stand, float swirl) {
      const float amount = limit(p.ink, 0.0f, 1.0f), scale = (_w < _h ? _w : _h) / 64.0f;
      const unsigned count = amount <= 0.0f ? 0 : 1 + unsigned(amount * (MAX_SOURCES - 0.01f));
      const float room = limit(1.5f - hd->amount / CROWDED, 0.0f, 1.0f);
      float r = (1.7f + 1.3f * amount) * (0.4f + 0.6f * scale);
      if (r < 1.1f) r = 1.1f;
      for (unsigned i = 0; i < MAX_SOURCES; i++) {
        Source &s = hd->source[i];
        s.left -= dt;
        if (!s.on) {
          if (s.left > 0.0f || i >= count || room <= 0.0f) continue;
          s.on    = 1;
          s.age   = 0.0f;
          s.left  = 1.5f + 2.5f * rnd();
          s.side  = freeSide(i);
          s.angle = 6.2831853f * rnd();
          hd->hue += 97;   // far from the last one, and all colours have their turn
          s.color = hd->hue;
          place(s, stand, s.x, s.y);
        } else if (s.left <= 0.0f || i >= count) {
          s.on   = 0;
          s.left = 0.3f + 1.2f * rnd();
          continue;
        }
        s.age += dt;
        // it slides along the edge when another side comes up
        float x, y;
        place(s, stand, x, y);
        const float k = 1.0f - expf(-3.0f * dt);
        s.x = limit(s.x + (x - s.x) * k, 0.0f, _w); s.y = limit(s.y + (y - s.y) * k, 0.0f, _h);
        const float flow = smooth(s.age * 4.0f) * smooth(s.left * 3.0f) * room;

        // it swings to and fro, so the streaks are never straight
        const float swing = 0.7f * sinf(hd->clock * (1.7f + 0.3f * i) + 2.0f * i);
        float jx = hd->dx * stand + cosf(s.angle) * (1.0f - stand), jy = hd->dy * stand + sinf(s.angle) * (1.0f - stand);
        const float tx = jx - jy * swing, ty = jy + jx * swing;
        jet(s.x, s.y, 2.2f * r + 1.5f * _cx, tx, ty, flow * (0.3f + swirl) * (2.0f - 1.0f * stand) * 90.0f * scale * dt);
        if (p.colors) drop(s.x, s.y, r, p.colors[s.color], 1.0f - expf(-14.0f * flow * dt));
      }
    }

    // A place along the edge that is not next to another source
    float freeSide(unsigned self) {
      float best = 0.0f, most = -1.0f;
      for (unsigned k = 0; k < 4; k++) {
        const float side = 2.0f * rnd() - 1.0f;
        float near = 2.0f;
        for (unsigned i = 0; i < MAX_SOURCES; i++)
          if (i != self && hd->source[i].on) near = least(near, fabsf(hd->source[i].side - side));
        if (near > most) { most = near; best = side; }
      }
      return best;
    }

    // A push in one direction: water spins to one side on the left of it and to the other side on the right
    void jet(float x, float y, float r, float tx, float ty, float push) {
      const int i0 = int((x - r) / _cx), i1 = int((x + r) / _cx) + 1, j0 = int((y - r) / _cy), j1 = int((y + r) / _cy) + 1;
      const float inv = 1.0f / (r * r);
      for (int j = j0 < 1 ? 1 : j0; j <= j1 && j + 1 < int(_ny); j++)
        for (int i = i0 < 1 ? 1 : i0; i <= i1 && i + 1 < int(_nx); i++) {
          const float ax = i * _cx - x, ay = j * _cy - y, q = 1.0f - (ax * ax + ay * ay) * inv;
          if (q > 0.0f) _spin[j * _nx + i] += push * -4.0f * q * inv * (ty * ax - tx * ay);
        }
    }

    // Brings the ink at a place closer to a colour
    void drop(float x, float y, float r, uint32_t color, float share) {
      const float to[3] = { ((color >> 16) & 255) * (FULL * 1.15f / 255.0f), ((color >> 8) & 255) * (FULL * 1.15f / 255.0f), (color & 255) * (FULL * 1.15f / 255.0f) };
      const int x0 = int(x - r), x1 = int(x + r) + 1, y0 = int(y - r), y1 = int(y + r) + 1;
      for (int j = y0 < 0 ? 0 : y0; j <= y1 && j < int(_h); j++)
        for (int i = x0 < 0 ? 0 : x0; i <= x1 && i < int(_w); i++) {
          const float ax = i + 0.5f - x, ay = j + 0.5f - y, q = 1.0f - (ax * ax + ay * ay) / (r * r);
          if (q <= 0.0f) continue;
          uint16_t *c = _ink + size_t(j) * _s + 3 * i;
          for (unsigned n = 0; n < 3; n++) c[n] = uint16_t(c[n] + (to[n] - c[n]) * share * q);
        }
    }

    // One value between the nodes. x, y in cells
    float between(const float *f, float x, float y) const {
      x = limit(x, 0.0f, _nx - 1.001f); y = limit(y, 0.0f, _ny - 1.001f);
      const unsigned i = unsigned(x), j = unsigned(y);
      const float a = x - i, b = y - j;
      const float *q = f + j * _nx + i;
      const float up = q[0] + (q[1] - q[0]) * a, low = q[_nx] + (q[_nx + 1] - q[_nx]) * a;
      return up + (low - up) * b;
    }

    // Whirls are carried along by the flow. Looking up where the water came from blurs a little; going the same way
    // back shows how much, and that is put right (MacCormack)
    INK_HOT void moveSpin(float dt) {
      solveEdges();
      flow();
      const float sx = dt / _cx, sy = dt / _cy;
      for (unsigned j = 0, k = 0; j < _ny; j++)
        for (unsigned i = 0; i < _nx; i++, k++) _a[k] = between(_spin, i - _u[k] * sx, j - _v[k] * sy);
      for (unsigned j = 0, k = 0; j < _ny; j++)
        for (unsigned i = 0; i < _nx; i++, k++) {
          const float x = limit(i - _u[k] * sx, 0.0f, _nx - 1.001f), y = limit(j - _v[k] * sy, 0.0f, _ny - 1.001f);
          const float *q = _spin + unsigned(y) * _nx + unsigned(x);
          const float lo = least(least(q[0], q[1]), least(q[_nx], q[_nx + 1])), hi = largest(largest(q[0], q[1]), largest(q[_nx], q[_nx + 1]));
          const float s = _a[k] + 0.5f * (_spin[k] - between(_a, i + _u[k] * sx, j + _v[k] * sy));
          _b[k] = limit(s, lo, hi);
        }
      for (unsigned k = 0; k < _nx * _ny; k++) _spin[k] = limit(_b[k], -MAX_SPIN, MAX_SPIN);
      solveEdges();
    }

    // The glass does not brake, so next to it the water spins as it does one cell further in
    void solveEdges() {
      for (unsigned i = 0; i < _nx; i++) { _spin[i] = _spin[i + _nx]; _spin[(_ny - 1) * _nx + i] = _spin[(_ny - 2) * _nx + i]; }
      for (unsigned j = 0; j < _ny; j++) { _spin[j * _nx] = _spin[j * _nx + 1]; _spin[j * _nx + _nx - 1] = _spin[j * _nx + _nx - 2]; }
    }

    // From spin to flow: the lines of flow are the contour lines of psi, whose curvature is the spin. It changes little
    // from frame to frame, so a few rounds on top of the last result are enough
    INK_HOT void solve() {
      const float ax = 1.0f / (_cx * _cx), ay = 1.0f / (_cy * _cy);
      const unsigned longest = _nx > _ny ? _nx : _ny;
      const float over = 2.0f / (1.0f + 4.2f / longest), f = over / (2.0f * (ax + ay)), rest = 1.0f - over;
      const float fx = f * ax, fy = f * ay;
      const int n = int(_nx);
      for (unsigned round = 0; round < 10; round++, hd->flip ^= 1) {
        if (hd->flip & 1) {
          for (unsigned j = _ny - 2; j >= 1; j--) {
            float *q = _psi + j * _nx; const float *s = _spin + j * _nx;
            for (int i = n - 2; i >= 1; i--) q[i] = rest * q[i] + fx * (q[i - 1] + q[i + 1]) + fy * (q[i - n] + q[i + n]) + f * s[i];
          }
        } else {
          for (unsigned j = 1; j + 1 < _ny; j++) {
            float *q = _psi + j * _nx; const float *s = _spin + j * _nx;
            for (int i = 1; i < n - 1; i++) q[i] = rest * q[i] + fx * (q[i - 1] + q[i + 1]) + fy * (q[i - n] + q[i + n]) + f * s[i];
          }
        }
      }
      flow();
    }

    // Speed at the nodes in pixels per second. Along the glass only, never through it
    INK_HOT void flow() {
      const float ax = 0.5f / _cx, ay = 0.5f / _cy;
      const int n = int(_nx);
      for (unsigned j = 0, k = 0; j < _ny; j++)
        for (unsigned i = 0; i < _nx; i++, k++) {
          const float *q = _psi + k;
          _u[k] = j == 0 ? 2.0f * ay * q[n] : j + 1 == _ny ? -2.0f * ay * q[-n] : ay * (q[n] - q[-n]);
          _v[k] = i == 0 ? -2.0f * ax * q[1] : i + 1 == _nx ? 2.0f * ax * q[-1] : ax * (q[-1] - q[1]);
        }
    }

    // How far the water moves in the pixels of one line, in 1/256 pixel
    struct Line {
      const float *u, *v;
      float at, by, dt;
    };
    Line lineOf(unsigned y, float dt) {
      float t = (y + 0.5f) / _cy;
      unsigned j = unsigned(t);
      if (j > _ny - 2) j = _ny - 2;
      t -= j;
      const float *u = _u + j * _nx, *v = _v + j * _nx;
      float *a = _line, *b = _line + _nx;
      for (unsigned i = 0; i < _nx; i++) {
        a[i] = (u[i] + (u[i + _nx] - u[i]) * t) * dt * 256.0f;
        b[i] = (v[i] + (v[i + _nx] - v[i]) * t) * dt * 256.0f;
      }
      return { a, b, 0.5f / _cx, 1.0f / _cx, dt };
    }
    void way(const Line &l, unsigned x, int &mx, int &my) const {
      const float t = l.at + x * l.by;
      unsigned i = unsigned(t);
      if (i > _nx - 2) i = _nx - 2;
      const float a = t - i;
      mx = whole(l.u[i] + (l.u[i + 1] - l.u[i]) * a);
      my = whole(l.v[i] + (l.v[i + 1] - l.v[i]) * a);
    }
    static int whole(float v) {
      constexpr float MOSTWAY = REACH * 256.0f;
      v = v > MOSTWAY ? MOSTWAY : v < -MOSTWAY ? -MOSTWAY : v;
      return int(v + 4096.5f) - 4096;   // to the nearest, also below 0
    }

    // The four pixels around a place given in 1/256 pixel, and their weights. mask: the lines of f start over
    // after so many, minus 1
    struct Spot { const uint16_t *a, *b; unsigned right, w00, w10, w01, w11; };
    Spot spot(const uint16_t *f, int x, int y, unsigned mask) const {
      const int mx = int(_w - 1) << 8, my = int(_h - 1) << 8;
      x = x < 0 ? 0 : x > mx ? mx : x; y = y < 0 ? 0 : y > my ? my : y;
      const unsigned i = x >> 8, j = y >> 8, fx = x & 255, fy = y & 255, w11 = fx * fy;
      const uint16_t *a = f + (j & mask) * _s + 3 * i, *b = j + 1 < _h ? f + ((j + 1) & mask) * _s + 3 * i : a;
      return { a, b, i + 1 < _w ? 3u : 0u, 65536 - 256 * (fx + fy) + w11, 256 * fx - w11, 256 * fy - w11, w11 };
    }

    // First step of the ink in one line: what comes from where the water was. Keeps the way, and between which values
    // the result has to stay
    INK_HOT void fetch(unsigned y, float dt) {
      const Line l = lineOf(y, dt);
      uint16_t *to = _next + (y % MOVED) * _s, *low = _low + (y % ROWS) * _s, *high = _high + (y % ROWS) * _s;
      int16_t *w = _way + (y % ROWS) * 2 * _w;
      for (unsigned x = 0; x < _w; x++, to += 3, low += 3, high += 3, w += 2) {
        int mx, my;
        way(l, x, mx, my);
        w[0] = int16_t(mx); w[1] = int16_t(my);
        const Spot s = spot(_ink, int(x << 8) - mx, int(y << 8) - my, ~0u);
        for (unsigned n = 0; n < 3; n++) {
          const unsigned a = s.a[n], b = s.a[n + s.right], c = s.b[n], d = s.b[n + s.right];
          const unsigned l1 = a < b ? a : b, h1 = a < b ? b : a, l2 = c < d ? c : d, h2 = c < d ? d : c;
          to[n]   = uint16_t((s.w00 * a + s.w10 * b + s.w01 * c + s.w11 * d + 32768u) >> 16);
          low[n]  = uint16_t(l1 < l2 ? l1 : l2);
          high[n] = uint16_t(h1 > h2 ? h1 : h2);
        }
      }
    }

    // The same for the ink, which would otherwise be a grey fog within two seconds
    INK_HOT void moveInk(float dt, float keep) {
      const unsigned fade = unsigned(keep * 32768.0f);
      unsigned ready = 0;   // lines that went through the first step
      for (unsigned y = 0; y < _h + ROWS; y++) {
        // a finished line goes into the picture when no later line looks there any more
        if (y >= ROWS) {
          memcpy(_ink + size_t(y - ROWS) * _s, _wait + (y % ROWS) * _s, _s * sizeof(uint16_t));
        }
        if (y >= _h) continue;
        while (ready < _h && ready <= y + REACH + 1) fetch(ready++, dt);
        uint16_t *to = _wait + (y % ROWS) * _s;
        const uint16_t *was = _ink + size_t(y) * _s, *now = _next + (y % MOVED) * _s, *low = _low + (y % ROWS) * _s, *high = _high + (y % ROWS) * _s;
        const int16_t *w = _way + (y % ROWS) * 2 * _w;
        for (unsigned x = 0; x < _w; x++, to += 3, was += 3, now += 3, low += 3, high += 3, w += 2) {
          if (!(now[0] | now[1] | now[2])) { to[0] = to[1] = to[2] = 0; continue; }
          const Spot s = spot(_next, int(x << 8) + w[0], int(y << 8) + w[1], MOVED - 1);
          for (unsigned n = 0; n < 3; n++) {
            const int back = int((s.w00 * s.a[n] + s.w10 * s.a[n + s.right] + s.w01 * s.b[n] + s.w11 * s.b[n + s.right] + 32768u) >> 16);
            const int lo = low[n], hi = high[n];
            int v = now[n] + ((int(was[n]) - back) >> 1);
            v = v < lo ? lo : v > hi ? hi : v;
            to[n] = uint16_t((unsigned(v) * fade) >> 15);
          }
        }
      }
    }
};

}  // namespace tiltink
