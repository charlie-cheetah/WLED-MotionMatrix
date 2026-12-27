#pragma once
/*
 * A magic drawing board for small LED matrices: a ball that rolls where the panel is tilted and leaves
 * a coloured line. Shaking the panel wipes the board.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * The board keeps two bytes per pixel: how much of it the line covers, and which colour it has there, as a
 * place in the palette. So another palette also recolours what is already drawn.
 *
 * What counts as a shake: with a gyroscope the panel has to be pushed to and fro, SWINGS pushes, each against the one
 * before it. Lifting it is only one push and one stop. Without a gyroscope nobody knows the direction of a push, and
 * SHAKES jolts, one soon after the other, have to do. A single knock, lifting the panel or putting it down wipes
 * nothing. While it is shaken the readings say nothing about the tilt, so the ball gets no pull then.
 *
 * With a gyroscope the ball also stays behind when the panel is turned under it, like a real one on a plate: turning
 * a panel that lies flat draws an arc.
 *
 * The head of the state and the random numbers come from grid_core.h, shared with the games.
 * y grows DOWN, like the screen. The state survives between frames and holds no pointers,
 * because WLED copies effect data with memcpy.
 */
#include "grid_core.h"

namespace tiltsketch {

constexpr uint32_t MAGIC     = 0x534B4531;
constexpr float    DEAD_G    = 0.09f;   // room for the offset of the sensor, as in the maze
constexpr float    WIPE_TIME = 0.7f;    // seconds
constexpr unsigned SHAKES    = 3;       // jolts that make a shake
constexpr float    JOLT_GAP  = 0.08f;   // seconds; what comes sooner is still the same jolt
constexpr float    JOLT_LONG = 0.25f;   // a jolt that lasts counts again after this time: not every shake has pauses. Lifting the
                                        // panel briskly is one long push and one long stop, and must not count as three
constexpr float    JOLT_LAST = 0.6f;    // this long without a jolt, and the count starts over
constexpr float    CALM      = 0.3f;    // after a jolt the tilt counts again only after this time
constexpr unsigned SWINGS    = 4;       // pushes to and fro that make a shake
constexpr float    SWING_G   = 0.4f;    // how hard a push has to be
constexpr float    LAG       = 5.0f / 7.0f;   // share of a movement of the ground that a rolling ball does not follow
constexpr float    DEAD_TURN = 0.08f;   // rad/s: what the gyroscope may show at rest
constexpr float    HOLD_TIME = 3.0f;    // how long Demo shows a finished figure

struct Params {
  float dt     = 0.0f;    // seconds, scaled by speed
  float gx     = 0.0f, gy = 0.0f;   // pull along the panel, in g
  float force  = 1.0f;    // 1 = normal
  float speed  = 1.0f;    // what dt is scaled by: shaking and wiping go by real time
  float jolt   = 0.0f;    // strength of a shake in g, 0 = none
  bool  feels  = false;   // is there a gyroscope? Then turn and push are used, and jolt is not
  float turn   = 0.0f;    // how fast the panel is turned in its plane, rad/s in real time, > 0 = clockwise as seen
  float push[3] = { 0.0f, 0.0f, 0.0f };   // how the panel is pushed, without gravity, in g. Any axes that stay with the panel
  float change = 0.4f;    // how much of the palette goes by while the ball rolls the length of the panel, 0 = one colour per drawing
  bool  demo   = false;   // draw figures instead of following the tilt
};

enum Phase : uint8_t { DRAW, WIPE };

struct SketchHeader : tiltgrid::Header {
  float   x, y, u, v;   // ball: pixels and pixels per second
  float   px, py;       // how far the line is drawn
  float   hue;          // colour of the line, 0..256
  float   quiet;        // seconds since the last jolt that was counted
  float   still;        // seconds since the last reading that was a jolt
  float   swing[3];     // direction of the last push that was counted
  uint8_t jolts;        // counted so far
  bool    drawn;        // is there anything on the board?
  bool    demo;
  bool    pen;          // Demo: is it drawing, or on its way to the start of the figure?
  uint8_t figure;
  float   angle, turned, held;   // Demo: place on the figure, how the figure is turned, seconds since it was finished
};

class Sketch : public tiltgrid::Grid<SketchHeader> {
  public:
    typedef SketchHeader Header;

    // Bytes for a panel, 0 if it is too small
    static size_t stateSize(int w, int h) { return w >= 4 && h >= 4 ? sizeof(Header) + size_t(w) * h * 2 : 0; }

    // Call on every frame, only if stateSize() is not 0. width: of the line, in tenths of a pixel.
    // Returns true if the board is new.
    bool attach(uint8_t *state, int w, int h, int width, float, uint32_t seed) {
      const bool fresh = claim(state, MAGIC, w, h, w, h, seed);
      cover = state + sizeof(Header);
      color = cover + size_t(w) * h;
      length = w > h ? w : h;
      const float most = (w < h ? w : h) * 0.25f;
      radius = width * 0.05f;
      if (!(radius > 0.5f)) radius = 0.5f;
      if (radius > most) radius = most;
      if (fresh) {
        clean();
        hd->x = hd->px = w * 0.5f;
        hd->y = hd->py = h * 0.5f;
        hd->hue = dice(256);
        hd->quiet = hd->still = 60.0f;
      }
      return fresh;
    }

    // Wipes the board, if there is anything on it
    void again(float) {
      if (!hd->drawn || hd->phase == WIPE) return;
      enter(WIPE);
      hd->u = hd->v = 0.0f;
    }

    // Without a sensor it draws figures
    void autopilot(Params &p) const { p.demo = true; }

    void step(const Params &p) {
      const float dt = frame(p.dt), real = frame(p.speed > 0.01f ? dt / p.speed : dt);
      hd->clock += real;
      if (p.feels) feelSwing(p.push, real);
      else         feel(p.jolt, real);
      if (p.demo != hd->demo) {
        hd->demo = p.demo;
        hd->u = hd->v = 0.0f;
        lift();
        if (p.demo) { plan(); again(0.0f); }
      }
      if (hd->phase == WIPE) {
        if (hd->clock < WIPE_TIME) return;
        clean();
        hd->solved++;
        turnHue(256.0f * 0.382f);   // the next drawing starts in another colour
        lift();
        if (hd->demo) plan();
        enter(DRAW);
      }
      const float change = p.change > 0.0f && p.change < 100.0f ? p.change * 256.0f / length : 0.0f;
      if (hd->demo) figure(dt, real, change);
      else {
        if (p.feels && hd->still >= CALM) stayBehind(spin(p.turn) * real, change);
        roll(p, dt, change);
      }
    }

    // ---- what the picture is made of ----

    // How much of a pixel the line covers, 0..255, and its colour as a place in the palette
    uint8_t lineAt(int x, int y, uint8_t &place) const {
      const size_t i = size_t(y) * hd->w + x;
      place = color[i];
      if (hd->phase != WIPE || !cover[i]) return cover[i];
      // the line crumbles: every pixel goes at its own moment
      uint32_t r = (uint32_t(x) * 0x9E3779B1u) ^ (uint32_t(y) * 0x85EBCA77u);
      r ^= r >> 15; r *= 0x2C1B3C6Du; r ^= r >> 13;
      const float left = 1.0f - (hd->clock / WIPE_TIME - (r & 255) * (0.7f / 255.0f)) / 0.3f;
      return left <= 0.0f ? 0 : left >= 1.0f ? cover[i] : uint8_t(cover[i] * left);
    }

    // How much of a pixel the ball covers, 0..255. rim: this much larger, for the shadow around it
    uint8_t ballAt(int x, int y, float rim = 0.0f) const {
      const float dx = x + 0.5f - hd->x, dy = y + 0.5f - hd->y;
      float r = length / 40.0f;
      r = (r < 1.1f ? 1.1f : r > 4.0f ? 4.0f : r) + rim + 0.5f;
      const float d2 = dx * dx + dy * dy;
      return d2 >= r * r ? 0 : level(r - sqrtf(d2));
    }

    float lineRadius() const { return radius; }

  private:
    uint8_t *cover = nullptr, *color = nullptr;
    float length = 64.0f, radius = 1.0f;

    static uint8_t level(float c) { return c <= 0.0f ? 0 : c >= 1.0f ? 255 : uint8_t(c * 255.0f); }
    static float   clip(float a, float lo, float hi) { return a < lo ? lo : a > hi ? hi : a; }

    void clean() {
      memset(cover, 0, size_t(hd->w) * hd->h * 2);
      hd->drawn = false;
    }

    void turnHue(float by) {
      hd->hue += by;
      hd->hue -= 256.0f * floorf(hd->hue / 256.0f);
      if (!(hd->hue >= 0.0f && hd->hue < 256.0f)) hd->hue = 0.0f;
    }

    // The next line starts where the ball is
    void lift() { hd->px = hd->x; hd->py = hd->y; }

    // Nothing at rest, and never more than a hand can do
    static float spin(float w) {
      if (!(w > -100.0f && w < 100.0f)) return 0.0f;   // broken input
      return clip(w > DEAD_TURN ? w - DEAD_TURN : w < -DEAD_TURN ? w + DEAD_TURN : 0.0f, -20.0f, 20.0f);
    }

    // Counts pushes to and fro and wipes the board when they are a shake
    void feelSwing(const float *push, float dt) {
      hd->quiet += dt;
      hd->still += dt;
      const float a2 = push[0] * push[0] + push[1] * push[1] + push[2] * push[2];
      if (a2 > SWING_G * SWING_G && a2 < 1e4f) {
        hd->still = 0.0f;
        if (hd->quiet > JOLT_LAST) hd->jolts = 0;
        const float *s = hd->swing;
        // the first one, or one against the last: more than 120 degrees away from it
        const float along = push[0] * s[0] + push[1] * s[1] + push[2] * s[2];
        if (hd->jolts == 0 || (along < -0.5f * sqrtf(a2) && hd->quiet >= JOLT_GAP)) {
          const float k = 1.0f / sqrtf(a2);
          for (int i = 0; i < 3; i++) hd->swing[i] = push[i] * k;
          hd->quiet = 0.0f;
          if (++hd->jolts >= SWINGS) { hd->jolts = 0; again(0.0f); }
        }
      }
      if (hd->quiet > 60.0f) hd->quiet = 60.0f;
      if (hd->still > 60.0f) hd->still = 60.0f;
    }

    // Counts jolts and wipes the board when they are a shake
    void feel(float jolt, float dt) {
      hd->quiet += dt;
      if (jolt > 0.0f) {
        const bool goesOn = hd->still == 0.0f;
        hd->still = 0.0f;
        if (hd->quiet > JOLT_LAST) hd->jolts = 0;
        else if (hd->quiet < (goesOn ? JOLT_LONG : JOLT_GAP)) return;
        hd->quiet = 0.0f;
        if (++hd->jolts >= SHAKES) { hd->jolts = 0; again(0.0f); }
      } else {
        hd->still += dt;
      }
      if (hd->quiet > 60.0f) hd->quiet = 60.0f;
      if (hd->still > 60.0f) hd->still = 60.0f;
    }

    // The panel turns under the ball, by this angle around its middle. The ball only takes part in the share that a
    // rolling one would; what it swings outwards is left out, or nobody could draw an arc
    void stayBehind(float angle, float change) {
      if (angle == 0.0f) return;
      angle *= -LAG;
      const float mx = hd->w * 0.5f, my = hd->h * 0.5f;
      const int n = int(fabsf(angle) * length) + 1;
      const float c = cosf(angle / n), s = sinf(angle / n);
      for (int i = 0; i < n; i++) {
        const float x = hd->x - mx, y = hd->y - my;
        hd->x = clip(mx + x * c - y * s, radius, hd->w - radius);
        hd->y = clip(my + x * s + y * c, radius, hd->h - radius);
        draw(change);
      }
    }

    // The ball follows the tilt
    void roll(const Params &p, float dt, float change) {
      float gx = p.gx, gy = p.gy;
      if (!(gx > -8.0f && gx < 8.0f) || !(gy > -8.0f && gy < 8.0f) || hd->still < CALM) gx = gy = 0.0f;   // broken input, or a shake
      const float force = p.force > 0.0f && p.force < 20.0f ? p.force : 0.0f;
      const float g = sqrtf(gx * gx + gy * gy);
      float grav = 0.0f, drag = 4.0f;   // speed that gravity adds in this step; without a tilt the ball stops soon
      if (g > DEAD_G) {
        // a small tilt of a panel lying flat has to be enough, a panel standing up must not be too fast
        const float a = 1.35f * (g - DEAD_G) / (0.35f + g - DEAD_G) * 1.6f * length * force / g;
        grav = g * a * dt;
        hd->u += gx * a * dt; hd->v += gy * a * dt;
        drag = 1.6f;
      }
      hd->u *= 1.0f - drag * dt; hd->v *= 1.0f - drag * dt;
      const float s = sqrtf(hd->u * hd->u + hd->v * hd->v), most = 3.0f * length;
      if (s > most) { hd->u *= most / s; hd->v *= most / s; }

      const int n = int((s < most ? s : most) * dt) + 1;
      for (int i = 0; i < n; i++) {
        hd->x += hd->u * dt / n;
        hd->y += hd->v * dt / n;
        bounce(hd->x, hd->u, radius, hd->w - radius, grav);
        bounce(hd->y, hd->v, radius, hd->h - radius, grav);
        draw(change);
      }
    }

    // The line reaches right up to the edge
    void bounce(float &at, float &speed, float lo, float hi, float grav) const {
      if (at >= lo && at <= hi) return;
      const bool out = at < lo ? speed < 0.0f : speed > 0.0f;
      at = clip(at, lo, hi);
      if (out) speed = fabsf(speed) > 0.15f * length + 2.0f * grav ? -0.35f * speed : 0.0f;   // no trembling when it lies there
    }

    // Draws on from the last place to the ball
    void draw(float change) {
      const float dx = hd->x - hd->px, dy = hd->y - hd->py, d2 = dx * dx + dy * dy;
      if (d2 < 0.0625f) return;   // a quarter of a pixel; what is left out is drawn next time
      turnHue(sqrtf(d2) * change);
      const uint8_t place = uint8_t(hd->hue);
      const float far = radius + 0.5f;
      const int x0 = first((hd->x < hd->px ? hd->x : hd->px) - far), x1 = last((hd->x > hd->px ? hd->x : hd->px) + far, hd->w);
      const int y0 = first((hd->y < hd->py ? hd->y : hd->py) - far), y1 = last((hd->y > hd->py ? hd->y : hd->py) + far, hd->h);
      for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        const float ax = x + 0.5f - hd->px, ay = y + 0.5f - hd->py;
        const float t = clip((ax * dx + ay * dy) / d2, 0.0f, 1.0f);
        const float ex = ax - t * dx, ey = ay - t * dy;
        const uint8_t c = level(far - sqrtf(ex * ex + ey * ey));
        if (!c) continue;
        const size_t i = size_t(y) * hd->w + x;
        // a pixel has only one colour: the new line takes it where it covers at least half, or more than the old one
        if (c >= 128 || c > cover[i]) color[i] = place;
        if (c > cover[i]) cover[i] = c;
      }
      hd->drawn = true;
      lift();
    }
    static int first(float at) { return at > 0.0f ? int(at) : 0; }
    static int last(float at, int n) { return at < n - 1 ? int(at) : n - 1; }

    // ---- Demo: flowers and stars, made of two circles, one rolling on the other ----

    struct Shape { int8_t p, q; float big; };   // the small circle turns p/q times as fast, so the line closes after q rounds
    static Shape shape(unsigned i) {
      static const Shape all[] = { {-2, 1, 0.62f}, {-7, 3, 0.62f}, {-4, 1, 0.68f}, {-3, 2, 0.55f}, {6, 1, 0.70f}, {-5, 2, 0.62f}, {-3, 1, 0.60f}, {-8, 3, 0.55f} };
      return all[i % 8];
    }

    // Another figure, never the same twice in a row
    void plan() {
      hd->figure = (hd->figure + 1 + dice(7)) & 7;
      hd->turned = dice(628) * 0.01f;
      hd->angle  = hd->held = 0.0f;
      hd->pen    = false;
    }

    void place(float angle, float &x, float &y, float &pace) const {
      const Shape s = shape(hd->figure);
      const float k = float(s.p) / s.q, small = 1.0f - s.big;
      const float a = angle + hd->turned, b = angle * k + hd->turned;
      const float rx = hd->w * 0.5f - radius, ry = hd->h * 0.5f - radius;
      x = hd->w * 0.5f + rx * (s.big * cosf(a) + small * cosf(b));
      y = hd->h * 0.5f + ry * (s.big * sinf(a) + small * sinf(b));
      const float dx = rx * (s.big * sinf(a) + small * k * sinf(b)), dy = ry * (s.big * cosf(a) + small * k * cosf(b));
      pace = sqrtf(dx * dx + dy * dy);   // pixels per radian
    }

    void figure(float dt, float real, float change) {
      float todo = 0.6f * length * dt;   // pixels in this frame
      const float end = 6.2831853f * shape(hd->figure).q;
      const int n = int(todo) + 1;
      todo /= n;
      for (int i = 0; i < n; i++) {
        float x, y, pace;
        place(hd->angle, x, y, pace);
        if (!hd->pen) {
          const float dx = x - hd->x, dy = y - hd->y, d = sqrtf(dx * dx + dy * dy);
          if (d > todo) { hd->x += dx * todo / d; hd->y += dy * todo / d; continue; }
          hd->pen = true;
        } else if (hd->angle < end) {
          // slower in the tips, where the figure turns back
          const float least = 0.1f * length;
          hd->angle += todo / (pace > least ? pace : least);
          if (hd->angle > end) hd->angle = end;
          place(hd->angle, x, y, pace);
        }
        hd->x = x; hd->y = y;
        if (hd->pen && hd->angle > 0.0f) draw(change); else lift();
      }
      if (hd->angle >= end && (hd->held += real) > HOLD_TIME) again(0.0f);
    }
};

}  // namespace tiltsketch
