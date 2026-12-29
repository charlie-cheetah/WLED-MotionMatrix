#pragma once
/*
 * A double pendulum for small LED matrices. The point at the end of the second arm shines, and the way it went stays behind
 * as a neon line that dies away. The arms themselves can be faded, from bright to not there at all.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * How it works: two arms with a weight at the end of each, the first one hangs on the middle of the panel. The equations
 * are the real ones, solved in small steps (Runge-Kutta), so with enough energy the motion is chaotic: it never repeats.
 *
 * It should feel like a real pendulum on a board in the hand, as large as it is seen on a panel with 5 mm from LED to LED.
 * A push of the board moves the point the pendulum hangs on, which is the same as gravity from another side for a moment.
 * Tilting changes gravity itself. When the board is turned, the arms stay behind in the room, as they do on a good bearing;
 * only the friction in it drags them along a little. The second bearing rubs between the two arms. If wanted, a clockwork
 * makes up for the friction, so that the light never stops.
 *
 * The line is painted on the board: it stays on its LEDs, however the board is moved. It is kept as a list of points and
 * drawn anew in every frame, so it fades to real black and leaves nothing behind.
 *
 * Axes: x right, y DOWN. An angle of 0 is down, PI/2 is right. Lengths are parts of both arms together, so that all panels
 * swing alike. The state survives between frames and holds no pointers, because WLED copies effect data with memcpy.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

#ifndef PENDULUM_HOT
#define PENDULUM_HOT
#endif

namespace tiltpendulum {

constexpr uint32_t MAGIC    = 0x50454E32;
constexpr int      MAX_SIDE = 255;
constexpr int      POINTS   = 1000;    // of the line
constexpr float    PULL     = 66.0f;   // 1 g in lengths/s^2: real, for arms of 14.8 cm together, as on 64 x 64 LEDs 5 mm apart
constexpr float    ARM1     = 0.64f, ARM2 = 0.36f;   // the first one is longer
constexpr float    WEIGHT   = 2.0f;    // both weights together, the second one is 1
constexpr float    HANG     = WEIGHT * ARM1 + ARM2;
constexpr float    STEP     = 0.0025f;  // seconds, the longest step of the solver
constexpr float    MOST     = 120.0f;   // rad/s, never faster
// With the usual gamma of 2.2 an LED gives 3 to 6 of 255 for this. What is below 15 stays off
constexpr uint32_t FAINT_ARMS = 0x24282E;
constexpr float    QUIET    = 0.06f;   // rad/s: noise of the gyroscope, and a zero that is a little off

struct Params {
  float dt     = 0.023f;   // seconds, scaled by the speed
  float speed  = 1.0f;     // what it was scaled by
  float gx = 0.0f, gy = 1.0f;         // gravity along the panel, in g
  float pushX = 0.0f, pushY = 0.0f;   // what the panel feels on top of that because it is pushed, in g, same sign as gravity
  float turn   = 0.0f;     // how the panel is being turned, rad/s, clockwise as the viewer sees it
  float force  = 1.0f;     // how much a push counts, 1 = as in reality
  float rub    = 0.3f;     // friction 0..1, 0 = none at all
  float trail  = 0.6f;     // 0..1 how long the line stays
  float glow   = 0.0f;     // 0..1 light around the line, 0 = black right beside it
  bool  alive  = false;    // the clockwork never lets it stop
  bool  demo   = false;    // nobody holds the panel: it gets a push now and then
  float arms   = 0.157f;   // how bright the arms are, 0 = not drawn, 0.157 = can only just be seen, 1 = bright
  uint32_t armColor = FAINT_ARMS;   // 0xRRGGBB, only its hue counts, 0 = the usual grey
  const uint32_t *colors = nullptr;   // 256 colours, 0xRRGGBB
};

class Pendulum {
  public:
    struct Point { int16_t x, y; uint16_t t; uint8_t hue, spare; };
    struct Header {
      uint32_t magic;
      uint16_t w, h;
      uint32_t rng;
      uint32_t lastMs;      // owned by the caller
      float    stepMs;      // owned by the caller
      uint8_t  again;       // owned by the caller
      uint8_t  begun, spare[2];
      float    a1, a2;      // the angles of the arms on the panel
      float    w1, w2;      // how fast they turn in the room, rad/s
      float    energy;      // 1 = enough to stand on its head
      float    clock;       // ms, 0..65536, scaled by the speed
      float    hue;         // 0..256
      float    drift;       // of the weak gravity on a flat panel, radians
      float    wait;        // of the demo: seconds until the next push, below 0 while it lasts
      float    handX, handY;
      uint16_t first, count;
      Point    p[POINTS];
    };

    static bool   fits(int w, int h) { return w >= 4 && h >= 4 && w <= MAX_SIDE && h <= MAX_SIDE; }
    static size_t stateSize(int w, int h) { return fits(w, h) ? sizeof(Header) : 0; }
    // three bytes per pixel, and room for one blurred colour
    static size_t pictureSize(int w, int h) { return size_t(w) * h * 5; }

    Header *hd = nullptr;

    // Call on every frame, only if fits(). Returns true if the state is new. size and next are not used here
    bool attach(uint8_t *state, int w, int h, int, float, uint32_t seed) {
      hd = reinterpret_cast<Header *>(state);
      _w = w; _h = h;
      _unit  = w < h ? w : h;
      _reach = 0.5f * _unit - 1.0f - 0.022f * _unit;   // the point stays on the panel with its rim
      if (_reach < 1.0f) _reach = 1.0f;
      if (hd->magic == MAGIC && hd->w == w && hd->h == h) return false;
      memset(hd, 0, sizeof(Header));
      hd->magic = MAGIC;
      hd->w = w; hd->h = h;
      hd->rng = seed | 1;
      hd->hue = 256.0f * rnd();
      hd->wait = 4.0f;
      return true;
    }

    // Somebody hits both arms
    void again(float) {
      const float side = rnd() < 0.5f ? -1.0f : 1.0f;
      hd->w1 = limit(hd->w1 + side * (10.0f + 8.0f * rnd()), -MOST, MOST);
      hd->w2 = limit(hd->w2 - side * (14.0f + 12.0f * rnd()), -MOST, MOST);
    }

    // playGame() of the usermod calls this when there is no sensor
    void autopilot(Params &p) { p.demo = true; p.gx = 0.0f; p.gy = 1.0f; p.pushX = p.pushY = p.turn = 0.0f; }

    PENDULUM_HOT void step(const Params &p) {
      const float dt = limit(p.dt, 0.0005f, 0.08f), real = dt / limit(p.speed, 0.1f, 4.0f), force = limit(p.force, 0.0f, 4.0f);
      const float gx = number(p.gx, 2.0f), gy = number(p.gy, 2.0f), g = sqrtf(gx * gx + gy * gy);
      float px = number(p.pushX, 4.0f), py = number(p.pushY, 4.0f), turn = number(p.turn, 20.0f);
      if (fabsf(turn) < QUIET) turn = 0.0f;

      if (!hd->begun) {   // it starts lifted high, a little different every time
        const float down = g > 0.1f ? atan2f(gx, gy) : 0.0f, side = rnd() < 0.5f ? -1.0f : 1.0f;
        hd->a1 = down + side * (1.9f + 0.6f * rnd());
        hd->a2 = down + side * (2.3f + 0.7f * rnd());
        hd->begun = 1;
      }
      if (p.demo) shove(real, px, py);

      // The hand works in real time, so in slow motion a push is as strong as ever
      const float hand = PULL * force * real / dt;
      float ax = gx * PULL + px * hand, ay = gy * PULL + py * hand;
      if (p.alive && g < 0.25f) {   // without gravity it would draw the same rosette for ever: a weak "down" that goes round
        const float weak = 0.2f * PULL * (1.0f - g * 4.0f);
        hd->drift += dt * 0.7f; wrap(hd->drift);
        ax += weak * sinf(hd->drift); ay += weak * cosf(hd->drift);
      }
      const float seen = turn * real / dt;   // so fast do things that stay still in the room turn on the panel

      const float rub = limit(p.rub, 0.0f, 1.0f);
      const float loss = rub > 0.0f ? 0.005f * exp2f(rub * 8.0f) : 0.0f;
      // with the clockwork no friction between the arms: in the end that would leave them stretched out, going round in circles
      const float bearing = p.alive ? 0.0f : loss, even = loss - bearing;
      _panel = -seen; _rub1 = bearing * WEIGHT * ARM1 * ARM1; _rub2 = bearing * ARM2 * ARM2;
      const float ref = PULL * (g > 0.35f ? g : 0.35f), top = 2.0f * HANG * ref;

      const int n = int(dt / STEP) + 1;
      const float h = dt / n;
      for (int i = 0; i < n; i++) {
        solve(ax, ay, h);
        hd->a1 += seen * h; hd->a2 += seen * h;

        const float e = energy(gx * PULL, gy * PULL, g * PULL) / top;
        hd->energy = e;
        float c = e > WILD ? e - WILD : 0.0f;   // nobody shakes it that hard, but it must not run away
        if (e > CALM) c += even;
        if (p.alive && e < CALM) {
          c -= 1.0f - e / CALM;
          if (e < 0.02f) { hd->w1 += (rnd() - 0.5f) * 0.6f; hd->w2 += (rnd() - 0.5f) * 0.6f; }   // it has to begin somewhere
        }
        const float keep = expf(-(c < 8.0f ? c : 8.0f) * h);
        hd->w1 = limit(hd->w1 * keep, -MOST, MOST);
        hd->w2 = limit(hd->w2 * keep, -MOST, MOST);
        if (!(fabsf(hd->a1) < 1e4f && fabsf(hd->a2) < 1e4f)) { hd->a1 = hd->a2 = hd->w1 = hd->w2 = 0.0f; }

        hd->clock += h * 1000.0f;
        if (hd->clock >= 65536.0f) hd->clock -= 65536.0f;
        remember(h);
      }
      wrap(hd->a1); wrap(hd->a2);

      // what has died away
      _life = life(p.trail);
      while (hd->count && age(hd->p[hd->first]) >= _life) { hd->first = (hd->first + 1) % POINTS; hd->count--; }
    }

    // The place of the light on the panel, in pixels
    void tip(float &x, float &y) const {
      x = 0.5f * _w + _reach * (ARM1 * sinf(hd->a1) + ARM2 * sinf(hd->a2));
      y = 0.5f * _h + _reach * (ARM1 * cosf(hd->a1) + ARM2 * cosf(hd->a2));
    }

    static float life(float trail) { return 400.0f * powf(20.0f, limit(trail, 0.0f, 1.0f)); }   // ms: 0.4 to 8 s

    // What the arms are drawn with. Its brightest colour goes from DIMMEST to 212; the joints are 1.2 times as bright
    static uint32_t armInk(float level, uint32_t color) {
      if (!(color & 0xFFFFFF)) color = FAINT_ARMS;
      const int r = color >> 16 & 255, g = color >> 8 & 255, b = color & 255, top = r > g ? (r > b ? r : b) : (g > b ? g : b);
      const float k = (DIMMEST + (212 - DIMMEST) * limit(level, 0.0f, 1.0f)) / top;
      return uint32_t(lrintf(r * k)) << 16 | uint32_t(lrintf(g * k)) << 8 | uint32_t(lrintf(b * k));
    }

    // picture: pictureSize() bytes, may hold anything
    PENDULUM_HOT void render(const Params &p, uint8_t *picture) {
      _pic = picture;
      memset(_pic, 0, size_t(_w) * _h * 3);
      if (!p.colors) return;
      _life = life(p.trail);
      const float thick = _unit > 40 ? _unit / 64.0f : 0.625f;
      const float k = _reach / SCALE, mx = 0.5f * _w, my = 0.5f * _h;
      // when the list is full, its end has to fade before it is overwritten
      const int full = hd->count - POINTS * 3 / 4;
      float x1 = 0.0f, y1 = 0.0f, x2, y2;
      for (int i = 0; i <= hd->count; i++) {
        float old = 0.0f;
        uint8_t hue = uint8_t(int(hd->hue));
        if (i < hd->count) {
          const Point &q = hd->p[(hd->first + i) % POINTS];
          x2 = mx + k * q.x;
          y2 = my + k * q.y;
          old = age(q) / _life;
          hue = q.hue;
        } else tip(x2, y2);
        if (i > 0 && old < 1.0f) {
          float fresh = 1.0f - old;
          if (full > 0 && i < full) fresh *= float(i) / full;
          // bright for long, then gone soon; it gets thinner as well, so it stays clear until its end
          const float light = fresh * (2.0f - fresh), hot = fresh > 0.8f ? (fresh - 0.8f) * 4.0f : 0.0f;
          if (light > 0.10f) line(x1, y1, x2, y2, thick * (0.45f + 0.65f * fresh), p.colors[hue], light, hot);
        }
        x1 = x2; y1 = y2;
      }
      if (p.glow > 0.0f) shimmer(limit(p.glow, 0.0f, 1.0f));
      if (p.arms > 0.0f) {   // after the glow, so they stay thin
        const uint32_t ink = armInk(p.arms, p.armColor);
        const float ex = mx + _reach * ARM1 * sinf(hd->a1), ey = my + _reach * ARM1 * cosf(hd->a1);
        line(mx, my, ex, ey, thick * 0.55f, ink, 1.0f, 0.0f, true);
        line(ex, ey, x2, y2, thick * 0.55f, ink, 1.0f, 0.0f, true);
        line(mx, my, mx, my, thick * 1.1f, ink, 1.2f, 0.0f, true);   // what they turn on
        line(ex, ey, ex, ey, thick * 1.1f, ink, 1.2f, 0.0f, true);
      }
      // the light itself: white, with a coloured rim
      line(x2, y2, x2, y2, thick * 2.3f, p.colors[uint8_t(int(hd->hue))], 1.0f, 2.4f);
      const size_t all = size_t(_w) * _h * 3;
      for (size_t i = 0; i < all; i += 3) {   // what could hardly be seen is really off
        uint8_t *q = _pic + i;
        if (q[0] < FAINT && q[1] < FAINT && q[2] < FAINT) q[0] = q[1] = q[2] = 0;
      }
    }

    const uint8_t *pixel(int x, int y) const { return _pic + (y * _w + x) * 3; }

    // of the two arms, in lengths^2/s^2, 0 = hangs still
    float energy(float ax, float ay, float a) const {
      const float s1 = sinf(hd->a1), c1 = cosf(hd->a1), s2 = sinf(hd->a2), c2 = cosf(hd->a2);
      const float u = ARM1 * hd->w1, v = ARM2 * hd->w2;
      return 0.5f * WEIGHT * u * u + 0.5f * v * v + (c1 * c2 + s1 * s2) * u * v
           + HANG * a - WEIGHT * ARM1 * (s1 * ax + c1 * ay) - ARM2 * (s2 * ax + c2 * ay);
    }

  private:
    static constexpr float WILD  = 4.0f;     // energy above which it is slowed down
    static constexpr float CALM  = 0.6f;     // what the clockwork keeps
    static constexpr float SCALE = 30000.0f; // of the points of the line
    static constexpr int   FAINT = 12;
    static constexpr int   DIMMEST = 16;   // with the usual gamma of 2.2 an LED is off below 15

    uint8_t *_pic = nullptr;
    int      _w = 0, _h = 0, _unit = 0;
    float    _reach = 1.0f, _life = 1000.0f;
    float    _panel = 0.0f, _rub1 = 0.0f, _rub2 = 0.0f;   // how fast the panel turns, friction in the bearings

    static float limit(float v, float a, float b) { return v > a ? (v < b ? v : b) : a; }   // NAN becomes a
    static float number(float v, float most) { return v > -most ? (v < most ? v : v <= most * 1e6f ? most : 0.0f) : v >= -most * 1e6f ? -most : 0.0f; }
    static void  wrap(float &a) { constexpr float ALL = 6.28318531f; if (a > ALL || a < -ALL) a -= ALL * float(int(a / ALL)); }

    float rnd() {   // 0..1
      hd->rng ^= hd->rng << 13; hd->rng ^= hd->rng >> 17; hd->rng ^= hd->rng << 5;
      return (hd->rng >> 8) * (1.0f / 16777216.0f);
    }

    float age(const Point &q) const { return float(uint16_t(uint16_t(int(hd->clock)) - q.t)); }   // ms

    // How fast the speeds change. ax, ay: gravity and push
    void bend(float a1, float a2, float w1, float w2, float ax, float ay, float &b1, float &b2) const {
      const float s1 = sinf(a1), c1 = cosf(a1), s2 = sinf(a2), c2 = cosf(a2);
      const float s = s1 * c2 - c1 * s2, c = c1 * c2 + s1 * s2;
      const float f2 = _rub2 * (w1 - w2), f1 = _rub1 * (_panel - w1) - f2;   // what is lost in one arm pulls at the other
      const float a = WEIGHT * (ax * c1 - ay * s1) - ARM2 * s * w2 * w2 + f1 / ARM1;
      const float b = ax * c2 - ay * s2 + ARM1 * s * w1 * w1 + f2 / ARM2;
      const float d = 1.0f / (WEIGHT - c * c);
      b1 = (a - c * b) * d / ARM1;
      b2 = (WEIGHT * b - c * a) * d / ARM2;
    }

    PENDULUM_HOT void solve(float ax, float ay, float h) {
      const float a1 = hd->a1, a2 = hd->a2, w1 = hd->w1, w2 = hd->w2, half = 0.5f * h;
      float k1, k2, l1, l2, m1, m2, n1, n2;
      bend(a1, a2, w1, w2, ax, ay, k1, k2);
      const float u1 = w1 + half * k1, u2 = w2 + half * k2;
      bend(a1 + half * w1, a2 + half * w2, u1, u2, ax, ay, l1, l2);
      const float v1 = w1 + half * l1, v2 = w2 + half * l2;
      bend(a1 + half * u1, a2 + half * u2, v1, v2, ax, ay, m1, m2);
      const float x1 = w1 + h * m1, x2 = w2 + h * m2;
      bend(a1 + h * v1, a2 + h * v2, x1, x2, ax, ay, n1, n2);
      const float six = h / 6.0f;
      hd->a1 = a1 + six * (w1 + 2.0f * (u1 + v1) + x1);
      hd->a2 = a2 + six * (w2 + 2.0f * (u2 + v2) + x2);
      hd->w1 = w1 + six * (k1 + 2.0f * (l1 + m1) + n1);
      hd->w2 = w2 + six * (k2 + 2.0f * (l2 + m2) + n2);
    }

    // The demo pushes the panel for a moment, every few seconds
    void shove(float real, float &px, float &py) {
      hd->wait -= real;
      if (hd->wait < -0.16f) hd->wait = 4.0f + 5.0f * rnd();
      else if (hd->wait < 0.0f) {
        if (hd->handX == 0.0f && hd->handY == 0.0f) {
          const float a = 6.2832f * rnd(), much = 0.7f + 0.8f * rnd();
          hd->handX = much * sinf(a); hd->handY = much * cosf(a);
        }
        px = hd->handX; py = hd->handY;
        return;
      }
      hd->handX = hd->handY = 0.0f;
    }

    // Adds the place of the light to the line, when it is far enough from the last one
    void remember(float h) {
      const float x = ARM1 * sinf(hd->a1) + ARM2 * sinf(hd->a2), y = ARM1 * cosf(hd->a1) + ARM2 * cosf(hd->a2);
      hd->hue += h * 14.0f;
      if (hd->count) {
        const Point &q = hd->p[(hd->first + hd->count - 1) % POINTS];
        const float dx = (x - q.x / SCALE) * _reach, dy = (y - q.y / SCALE) * _reach, d = dx * dx + dy * dy;
        const float gap = _unit > 64 ? _unit / 32.0f : 2.0f;
        if (d < gap * gap && !(age(q) > 100.0f && d > 0.09f)) { if (hd->hue >= 256.0f) hd->hue -= 256.0f; return; }
        hd->hue += 4.0f * sqrtf(d) / _reach;   // fast: more colours in the line
      }
      while (hd->hue >= 256.0f) hd->hue -= 256.0f;
      if (hd->count == POINTS) { hd->first = (hd->first + 1) % POINTS; hd->count--; }
      Point &q = hd->p[(hd->first + hd->count++) % POINTS];
      q.x = int16_t(lrintf(x * SCALE)); q.y = int16_t(lrintf(y * SCALE));
      q.t = uint16_t(int(hd->clock));
      q.hue = uint8_t(int(hd->hue));
    }

    // A line with round ends. half: half its width. light: 0..1. hot: how white its middle is. even: its edges allow for the
    // gamma, and no colour that an LED can show gets lost in its middle; without that a dark line would flicker and have gaps
    PENDULUM_HOT void line(float ax, float ay, float bx, float by, float half, uint32_t color, float light, float hot, bool even = false) {
      const float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy, inv = l > 1e-6f ? 1.0f / l : 0.0f;
      const float r = (color >> 16 & 255) * light, g = (color >> 8 & 255) * light, b = (color & 255) * light, white = 255.0f * light;
      const float pad = half + 0.5f, pad2 = pad * pad, deep = 1.0f / half;
      const bool steep = fabsf(dy) > fabsf(dx);
      const float slope = steep ? dx / dy : dx != 0.0f ? dy / dx : 0.0f, wide = pad * sqrtf(1.0f + slope * slope);
      const float from = steep ? (ay < by ? ay : by) : (ax < bx ? ax : bx), to = steep ? (ay < by ? by : ay) : (ax < bx ? bx : ax);
      const int size = steep ? _h : _w, across = steep ? _w : _h;
      const int i0 = first(from - pad), i1 = last(to + pad, size);
      for (int i = i0; i <= i1; i++) {
        const float at = i + 0.5f, on = at < from ? from : at > to ? to : at;
        const float mid = steep ? ax + (on - ay) * slope : ay + (on - ax) * slope;
        const int j0 = first(mid - wide - 0.5f), j1 = last(mid + wide, across);
        for (int j = j0; j <= j1; j++) {
          const int x = steep ? j : i, y = steep ? i : j;
          const float ex = x + 0.5f - ax, ey = y + 0.5f - ay, t = limit((ex * dx + ey * dy) * inv, 0.0f, 1.0f);
          const float fx = ex - t * dx, fy = ey - t * dy, d2 = fx * fx + fy * fy;
          if (d2 >= pad2) continue;
          const float d = sqrtf(d2);
          float cover = pad - d < 1.0f ? pad - d : 1.0f;
          if (even) cover = sqrtf(cover);
          float w = hot > 0.0f ? hot * (1.0f - d * deep) : 0.0f;
          w = w < 0.0f ? 0.0f : w > 1.0f ? 1.0f : w;
          uint8_t *q = _pic + (y * _w + x) * 3;
          // the brighter one wins, so pieces that overlap do not show, and lines that cross mix like light
          if (even && d <= 0.5f) {
            if (r >= DIMMEST) brighter(q[0], DIMMEST);
            if (g >= DIMMEST) brighter(q[1], DIMMEST);
            if (b >= DIMMEST) brighter(q[2], DIMMEST);
          }
          brighter(q[0], (r + (white - r) * w) * cover);
          brighter(q[1], (g + (white - g) * w) * cover);
          brighter(q[2], (b + (white - b) * w) * cover);
        }
      }
    }

    static void brighter(uint8_t &q, float v) { const int i = int(v); if (i > q) q = uint8_t(i); }

    // Light around everything that shines: the picture blurred, one colour after another
    PENDULUM_HOT void shimmer(float glow) {
      uint16_t *soft = reinterpret_cast<uint16_t *>(_pic + ((size_t(_w) * _h * 3 + 1) & ~size_t(1)));
      const size_t all = size_t(_w) * _h;
      if (_w * _h & 1) return;   // no room for it on a panel with an odd number of pixels
      const float far = (1.0f + 2.5f * glow) * _unit / 64.0f;
      const int   keep = int(256.0f * expf(-1.0f / (far > 0.5f ? far : 0.5f))), take = 256 - keep, much = int(256.0f * (0.6f + 1.6f * glow));
      for (int c = 0; c < 3; c++) {
        for (size_t i = 0; i < all; i++) soft[i] = uint16_t(_pic[i * 3 + c] << 7);
        for (int y = 0; y < _h; y++) smear(soft + size_t(y) * _w, 1, _w, keep, take);
        for (int x = 0; x < _w; x++) smear(soft + x, _w, _h, keep, take);
        for (size_t i = 0; i < all; i++) {
          const int v = soft[i] * much >> 15;
          uint8_t &q = _pic[i * 3 + c];
          if (v > q) q = uint8_t(v < 255 ? v : 255);
        }
      }
    }

    static void smear(uint16_t *q, int step, int n, int keep, int take) {
      int v = 0;
      for (int i = 0; i < n; i++, q += step) *q = uint16_t(v = (v * keep + *q * take) >> 8);
      v = 0;
      for (int i = 0; i < n; i++) { q -= step; *q = uint16_t(v = (v * keep + *q * take) >> 8); }
    }

    static int first(float v) { return v > 0.0f ? int(v) : 0; }
    static int last(float v, int n) { return v < 0.0f ? -1 : v < n - 1 ? int(v) : n - 1; }
};

}  // namespace tiltpendulum
