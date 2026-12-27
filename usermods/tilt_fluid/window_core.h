#pragma once
/*
 * A window for small LED matrices: behind the panel lies a room, or an endless tunnel, and tilting the panel
 * changes the perspective as if the panel had depth.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * How it works: the picture is what an eye in front of the panel would see through it. The panel is tilted, the
 * eye stays where it is, so seen from the panel the eye moves. Every pixel is a ray from the eye through that
 * pixel to a wall. What lies far behind the panel moves a lot in the picture, what lies close to it hardly moves.
 *
 * Where the eye is comes from how far gravity has turned since the panel was at rest. So it works lying flat,
 * leaning and standing up; the rest position follows slowly, and quickly after the panel was put down elsewhere.
 * An accelerometer cannot feel a turn about the vertical, that takes the gyroscope. Without one, for a panel that
 * stands upright, a turn like a steering wheel moves the eye sideways instead: a real window would not do that.
 * The gyroscope also makes the picture follow the hand at once and keeps it calm when the panel is only pushed.
 *
 * Axes: x right, y DOWN, z into the panel; z = 0 is the panel. Lengths are pixels. The room has axes of its own,
 * turned by quarter turns, so that its floor is on the side that is down.
 *
 * The head of the state comes from grid_core.h, shared with the games. The state survives between frames and
 * holds no pointers, because WLED copies effect data with memcpy.
 */
#include "grid_core.h"

#ifndef WINDOW_HOT
  #define WINDOW_HOT
#endif

namespace tiltwindow {

constexpr uint32_t MAGIC     = 0x57494E31;
constexpr int      MAX_SIDE  = 1024;
constexpr float    EYE       = 0.94f;   // distance of the eye, in short sides of the panel: 30 cm for one of 32 cm
constexpr float    REACH     = 0.8f;    // how far the eye can go to a side, the same way: it goes round the panel, so less than EYE
constexpr float    LEASH     = 0.95f;   // the view stops here however far the panel is tilted, about 57 degrees
constexpr float    HOLD_TIME = 4.0f;    // seconds in a new position until it becomes the rest position
constexpr float    WALK      = 0.9f;    // radians about the vertical: this far one turns with the panel, not only the panel
constexpr float    WALK_TIME = 0.7f;    // seconds as far as that
constexpr float    CALM_TIME = 4.0f;    // seconds without a tilt until the eye starts to sway
constexpr float    FADE_TIME = 0.35f;   // seconds to dim the room before its floor moves to another side
constexpr float    RING      = 0.3f;    // how much of the tunnel glows
constexpr float    STILL_G   = 0.015f;  // a hand trembles more than this, a table does not
constexpr float    STILL_TIME = 4.0f;   // seconds as still as that, and the panel was put down
constexpr int      SAMPLES   = 6;       // per pixel, for the rings of the tunnel and the tiles

struct Params {
  float dt     = 0.0f;    // seconds, scaled by speed
  float speed  = 1.0f;    // what dt is scaled by: the eye goes by real time
  float gx     = 0.0f, gy = 1.0f, gz = 0.0f;   // gravity along x, y and z, in g
  float wx     = 0.0f, wy = 0.0f, wz = 0.0f;   // how the panel is being turned about x, y and z, in rad/s, right-hand rule. All 0 = no gyroscope
  float force  = 1.0f;    // 1 = as strong as with a real window
  float depth  = 1.5f;    // of the room, in short sides of the panel; how far one can see in the tunnel
  float tiles  = 4.0f;    // along the short side of the panel
  float sway   = 0.3f;    // how far the eye sways when nobody tilts the panel, 0..1
  bool  tunnel = false;
  bool  demo   = false;   // the eye moves by itself. gx and gy then say where the floor is
};

struct Rgb { float r, g, b; };   // 0..255

// The colours of the room
struct Look { Rgb left, right, ceiling, back, floorA, floorB, cube[3]; };

// One column or one row of the picture
struct Line {
  float   d;        // from the eye to the pixel
  float   a, inv;   // how far it is to the wall on that side, 0 = at the eye, 1 = the wall touches the panel; and 1 / a
  float   z;        // depth at which the ray meets that wall
  float   reach;    // from the eye to that wall, along the panel
  float   dim;      // the far and the near corners are a little darker
  float   joint;    // how much of the pixel lies on a joint between tiles
  float   check;    // -1..1: which colour of the chequered floor
  float   back;     // how much of the pixel lies on the back wall, 0..1
  float   steep;    // how fast the size of a pixel on the wall grows, for the joints
  float   hill;     // height of the hills outside the window, for a column
  Rgb     ring;     // colour of the tunnel, and of the strips of light in it
  Rgb     strip;
  uint8_t far;      // which of the two walls
};

struct WindowHeader : tiltgrid::Header {
  float   rx, ry, rz;     // gravity at rest
  float   fx, fy, fz;     // gravity now, from both sensors
  float   yaw;            // how far the panel was turned about the vertical, radians
  float   sx, sy, sz, sw; // gravity and yaw when they last changed
  float   still;          // seconds since then
  float   ax, ay, az, aw; // gravity and yaw, the mean of the last seconds
  float   held;           // seconds for which that mean is away from rest
  float   gone;           // seconds for which the yaw is large
  float   there;          // seconds for which rest has caught up
  float   soon;           // seconds left in which it catches up again more easily
  float   ex, ey;         // the eye, in short sides of the panel
  float   turn, travel;   // of the cube (radians), of the tunnel (rings)
  float   wave, calm;     // clock of the sway, seconds without a tilt
  float   swing;          // strength of the sway, 0..1
  float   fade;           // brightness, for changes of the floor
  float   drawMs;         // owned by the caller
  uint8_t home, floor, wanted;  // side of the panel on which the floor is: 0 bottom, 1 left, 2 top, 3 right
  bool    gyro;           // there is a gyroscope
  bool    awake, demo, chase, walk;   // chase, walk: rest follows quickly, the yaw fades quickly
};

class Window : public tiltgrid::Grid<WindowHeader> {
  public:
    typedef WindowHeader Header;

    // Bytes for a panel, 0 if it is too small
    static size_t stateSize(int w, int h) {
      return w >= 8 && h >= 8 && w <= MAX_SIDE && h <= MAX_SIDE ? sizeof(Header) + sizeof(Line) * (w > h ? w : h) * 2 + sizeof(uint32_t) * w : 0;
    }

    // Call on every frame, only if stateSize() is not 0. home: the side on which the floor is
    // while the panel lies flat, counted like WindowHeader::floor. Returns true if the window is new.
    bool attach(uint8_t *state, int w, int h, int home, float, uint32_t seed) {
      const bool fresh = claim(state, MAGIC, w, h, w, h, seed);
      cols = reinterpret_cast<Line *>(state + sizeof(Header));
      rows = cols + (w > h ? w : h);
      out  = reinterpret_cast<uint32_t *>(rows + (w > h ? w : h));
      unit = w < h ? w : h;
      if (fresh) { hd->ry = 1.0f; hd->fade = 1.0f; hd->turn = 0.6f; }
      hd->home = home & 3;
      if (fresh) hd->floor = hd->wanted = hd->home;
      return fresh;
    }

    // The way the panel is held now is straight ahead from now on
    void again(float) { hd->awake = false; }

    void autopilot(Params &p) const { p.demo = true; }

    void step(const Params &p) {
      const float dt = frame(p.dt), real = frame(p.speed > 0.01f ? dt / p.speed : dt);
      hd->turn   = wrap(hd->turn + 0.7f * dt, 4.0f * PI2);   // two clocks in one: the cube also nods, at half the speed
      hd->travel = wrap(hd->travel + 1.6f * dt, 256.0f);
      hd->wave   = wrap(hd->wave + 0.5f * (p.demo ? dt : real), 6.0f * PI2);
      if (p.demo != hd->demo) { hd->demo = p.demo; hd->awake = false; }

      float tx = hd->ex, ty = hd->ey;   // where the eye should be
      const bool turning = !p.demo && (p.wx != 0.0f || p.wy != 0.0f || p.wz != 0.0f) && p.wx * p.wx + p.wy * p.wy + p.wz * p.wz < 1600.0f;
      if (feel(p, real, turning)) {
        if (!p.demo) lookFrom(p, real, tx, ty);
        hd->wanted = side(hd->fx, hd->fy, hd->wanted);
      }
      if (p.demo) {
        tx = 0.85f * REACH * sinf(hd->wave);
        ty = 0.60f * REACH * sinf(hd->wave * (4.0f / 3.0f) + 1.0f);
        hd->swing = 0.0f;
      }

      // the eye glides: slowly for small changes, so that noise of the sensor is not seen, quickly for large ones
      const float mx = tx - hd->ex, my = ty - hd->ey;
      const float quick = turning ? 1.6f : 1.0f;   // the gyroscope shows real movements, not noise
      float follow = real * quick * (2.5f + 45.0f * sqrtf(mx * mx + my * my));
      if (follow > real * quick * 16.0f) follow = real * quick * 16.0f;
      if (follow > 1.0f) follow = 1.0f;
      hd->ex += mx * follow; hd->ey += my * follow;
      if (!(fabsf(hd->ex) < 4.0f) || !(fabsf(hd->ey) < 4.0f)) hd->ex = hd->ey = 0.0f;

      // another side is down: dim the room, move the floor, light it again
      if (hd->floor != hd->wanted) {
        hd->fade -= real / FADE_TIME;
        if (hd->fade <= 0.0f || p.tunnel) { hd->fade = p.tunnel ? 1.0f : 0.0f; hd->floor = hd->wanted; }
      } else if (hd->fade < 1.0f) {
        hd->fade += real / FADE_TIME;
        if (hd->fade > 1.0f) hd->fade = 1.0f;
      }
      prepare(p);
    }

    // ---- the picture ----

    // The colours of the room while no palette is chosen
    static Look defaultLook() {
      return { {235, 45, 25}, {20, 95, 235}, {120, 105, 100}, {225, 165, 105}, {235, 170, 90}, {110, 45, 20}, { {255, 190, 20}, {30, 220, 120}, {250, 60, 170} } };
    }

    static Rgb rgb(uint32_t c) { return { float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255) }; }

    // One row of the panel with the room, as 0xRRGGBB; good until the next call. Before the first row of every frame call step()
    WINDOW_HOT const uint32_t *roomRow(int y, const Look &look) {
      for (int x = 0; x < hd->w; x++) {
        int c, r;
        place(x, y, c, r);
        Rgb sum = { 0, 0, 0 }, p = { 0, 0, 0 };
        const int hits = cubeAt(cols[c], rows[r], look, sum);
        if (hits < 4) p = roomAt(cols[c], rows[r], look);   // nothing is seen of the wall behind the cube
        if (hits) {
          const float rest = 0.25f * (4 - hits);
          p = { p.r * rest + 0.25f * sum.r, p.g * rest + 0.25f * sum.g, p.b * rest + 0.25f * sum.b };
        }
        out[x] = pack(p, hd->fade);
      }
      return out;
    }

    // The same for the tunnel
    WINDOW_HOT const uint32_t *tunnelRow(int y) {
      for (int x = 0; x < hd->w; x++) {
        int c, r;
        place(x, y, c, r);
        const Line &cx = cols[c], &cy = rows[r];
        const float s = seam(cx, cy);
        Rgb p = mix(cy.ring, cx.ring, s);
        // strips of light run along the walls into the depth
        const float side = s > 0.0f ? strips(cy.d * cx.inv + ey, hy, cx.inv, cx.a) * s : 0.0f;
        const float flat = s < 1.0f ? strips(cx.d * cy.inv + ex, hx, cy.inv, cy.a) * (1.0f - s) : 0.0f;
        p.r += cx.strip.r * side + cy.strip.r * flat;
        p.g += cx.strip.g * side + cy.strip.g * flat;
        p.b += cx.strip.b * side + cy.strip.b * flat;
        // light at the end
        const float a = cx.a > cy.a ? cx.a : cy.a, glow = 1.0f - a * 6.0f;
        if (glow > 0.0f) p = mix(p, { 255, 250, 235 }, glow * (2.0f - glow));
        out[x] = pack(p, 1.0f);
      }
      return out;
    }

    // Colours of the tunnel: call between step() and the first tunnelRow(). lut: 256 colours, its end next to its start
    void paintTunnel(const uint32_t *lut) {
      for (int i = 0; i < roomW; i++) paintRing(cols[i], lut, 1.0f);
      for (int i = 0; i < roomH; i++) paintRing(rows[i], lut, 0.72f);   // floor and ceiling a little darker, so that the walls stand apart
    }

    // The eye goes exactly where it is, and stops gently at REACH: the factor for its way to the side
    static float limit(float x, float y) { const float q = (x * x + y * y) / (REACH * REACH); return 1.0f / sqrtf(sqrtf(1.0f + q * q)); }
    // It stays as far from the middle of the panel, so seen from the side it is closer to its plane
    static float ahead(float x, float y) { const float q = EYE * EYE - x * x - y * y; return sqrtf(q > 0.16f ? q : 0.16f); }

    // for the tests and the Info page
    float eyeX() const { return hd->ex; }
    float eyeY() const { return hd->ey; }

  private:
    static constexpr float PI2 = 6.2831853f;
    Line *cols = nullptr, *rows = nullptr;
    uint32_t *out = nullptr;
    float unit = 64.0f;
    // of this frame, in the axes of the room
    int   roomW = 0, roomH = 0;
    float hx = 32.0f, hy = 32.0f, ex = 0.0f, ey = 0.0f, eye = 96.0f, deep = 96.0f;
    float tile = 16.0f, end = 0.5f, scale = 2.0f;   // tile: its size. end: a at the back wall, scale: 1 / end
    float toTile = 0.0f, toDeep = 0.0f, toEye = 0.0f, toX = 0.0f, toY = 0.0f, toShadow = 0.0f;   // 1 / what they are named after: this chip divides slowly
    float cz = 0.0f, cy = 0.0f, half = 0.0f;        // the cube: middle, half an edge
    float sx = 0.0f, sy = 0.0f, sr2 = 0.0f;         // where it is in the picture
    float m[3][3];                                  // its axes
    float ox = 0.0f, oy = 0.0f, oz = 0.0f;          // the eye, seen from the cube
    float front[3], lamp[3];                        // how far the eye is in front of each side; how bright the side is
    float beyond = 1.0f, toFar = 1.0f;              // outside the window: how much farther away it is, 1 / size of a pixel there

    static float clip(float a, float lo, float hi) { return a < lo ? lo : a > hi ? hi : a; }
    static float unity(float a) { return a <= 0.0f ? 0.0f : a >= 1.0f ? 1.0f : a; }
    static float wrap(float a, float n) { a -= n * floorf(a / n); return a >= 0.0f && a < n ? a : 0.0f; }
    static Rgb   mix(const Rgb &a, const Rgb &b, float k) { return { a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k }; }
    static Rgb   times(const Rgb &a, float k) { return { a.r * k, a.g * k, a.b * k }; }
    static uint32_t byte(float a) { const int n = int(a); return n < 0 ? 0 : n > 255 ? 255 : n; }
    static uint32_t pack(const Rgb &c, float k) { return byte(c.r * k) << 16 | byte(c.g * k) << 8 | byte(c.b * k); }

    // The side of the panel that is down. It changes only when another one is clearly lower, and only when the panel
    // stands rather than lies: tilting it in the hands must not turn the room over
    static uint8_t side(float gx, float gy, uint8_t now, float least = 0.75f) {
      const float low[4] = { gy, -gx, -gy, gx };
      uint8_t best = now & 3;
      for (uint8_t i = 0; i < 4; i++) if (low[i] > least && low[i] > low[best] + (best == (now & 3) ? 0.25f : 0.0f)) best = i;
      return best;
    }

    // Which way gravity points now: the accelerometer, and the gyroscope for quick movements.
    // Returns false if there is nothing to go by in this frame
    bool feel(const Params &p, float real, bool turning) {
      float gx = p.gx, gy = p.gy, gz = p.demo ? 0.0f : p.gz;
      const float g2 = gx * gx + gy * gy + gz * gz;
      const bool  ok = g2 > 0.25f && g2 < 4.0f;   // neither broken nor in the middle of a jolt (NAN is not ok)
      float size = 1.0f;
      if (ok) { size = sqrtf(g2); const float n = 1.0f / size; gx *= n; gy *= n; gz *= n; }
      if (!hd->awake) {
        if (!ok) return false;
        hd->awake = true; hd->chase = hd->walk = false;
        hd->rx = hd->fx = gx; hd->ry = hd->fy = gy; hd->rz = hd->fz = gz;
        hd->ax = gx; hd->ay = gy; hd->az = gz; hd->aw = 0.0f;
        hd->yaw = 0.0f; hd->still = hd->held = hd->gone = hd->there = hd->soon = 0.0f; hd->calm = CALM_TIME;
        // half way up is enough here: nobody is tilting it on purpose yet
        hd->wanted = hd->floor = side(gx, gy, hd->home, 0.5f); hd->fade = 1.0f;
      }
      if (turning) {
        hd->gyro = true;
        const float x = hd->fx, y = hd->fy, z = hd->fz;
        // the part of the turn that is not a tilt away from rest. Just the turn about gravity would add up when
        // the panel goes round in circles, although it comes back to where it was
        const Way r = rest();
        const float half = 1.0f + x * r.x + y * r.y + z * r.z;
        const float about = (p.wx * (x + r.x) + p.wy * (y + r.y) + p.wz * (z + r.z)) / (half > 0.3f ? half : 0.3f);
        hd->fx -= (p.wy * z - p.wz * y) * real; hd->fy -= (p.wz * x - p.wx * z) * real; hd->fz -= (p.wx * y - p.wy * x) * real;
        if (fabsf(about) > 0.01f) hd->yaw = clip(hd->yaw + about * real, -1.4f, 1.4f);   // less than this is an error of its zero
      } else if (!ok) return false;
      if (ok) {
        // with a gyroscope the accelerometer only corrects, and less so while the panel is being pushed
        const float push = 1.0f - 4.0f * fabsf(size - 1.0f), k = turning ? 2.5f * real * (push > 0.05f ? push : 0.05f) : 1.0f;
        hd->fx += (gx - hd->fx) * k; hd->fy += (gy - hd->fy) * k; hd->fz += (gz - hd->fz) * k;
      }
      const float n2 = hd->fx * hd->fx + hd->fy * hd->fy + hd->fz * hd->fz;
      if (!(n2 > 0.01f)) { hd->fx = 0.0f; hd->fy = 1.0f; hd->fz = 0.0f; hd->awake = false; return false; }
      const float n = 1.0f / sqrtf(n2);
      hd->fx *= n; hd->fy *= n; hd->fz *= n;
      return true;
    }

    static float length(float x, float y, float z) { return sqrtf(x * x + y * y + z * z); }

    struct Way { float x, y, z; };

    // The rest position for the view: on a leash, or the view would come back from the other side after 90 degrees.
    // The real one stays where it is, so that the view is straight again when a large tilt ends
    Way rest() const {
      const float dx = hd->fx - hd->rx, dy = hd->fy - hd->ry, dz = hd->fz - hd->rz, far = length(dx, dy, dz);
      const float by = far > LEASH ? 1.0f - LEASH / far : 0.0f;
      const Way r = { hd->rx + dx * by, hd->ry + dy * by, hd->rz + dz * by };
      const float n = length(r.x, r.y, r.z);
      if (!(n > 0.02f)) return { hd->fx, hd->fy, hd->fz };   // broken: even turned right over it is 0.05
      return { r.x / n, r.y / n, r.z / n };
    }

    // Where the tilt puts the eye
    void lookFrom(const Params &p, float real, float &tx, float &ty) {
      const float gx = hd->fx, gy = hd->fy, gz = hd->fz;
      // the rest position comes slowly after. Quickly only if the panel was put down, or is held in a new position for
      // a while, and then all the way. The mean counts, because nobody keeps still who plays with it
      const float dx = gx - hd->rx, dy = gy - hd->ry, dz = gz - hd->rz;
      const float far = length(dx, dy, dz), off = far + fabsf(hd->yaw);
      if (length(gx - hd->sx, gy - hd->sy, gz - hd->sz) + fabsf(hd->yaw - hd->sw) > STILL_G) { hd->sx = gx; hd->sy = gy; hd->sz = gz; hd->sw = hd->yaw; hd->still = 0.0f; }
      else if (hd->still < 60.0f) hd->still += real;
      const float k = (hd->chase ? 0.7f : 0.4f) * real;
      hd->ax += (gx - hd->ax) * k; hd->ay += (gy - hd->ay) * k; hd->az += (gz - hd->az) * k; hd->aw += (hd->yaw - hd->aw) * k;
      const float mean = length(hd->ax - hd->rx, hd->ay - hd->ry, hd->az - hd->rz) + fabsf(hd->aw);
      // for a while after it caught up a little is enough: perhaps the panel was on its way back meanwhile
      if (hd->soon > 0.0f) hd->soon -= real;
      const bool again = hd->soon > 0.0f;
      if (off < (again ? 0.12f : 0.20f) || mean < (again ? 0.15f : 0.30f)) hd->held = 0.0f;
      else if (hd->held < 60.0f) hd->held += real;
      if (hd->held > (again ? 1.0f : HOLD_TIME) || (hd->still > STILL_TIME && off > 0.15f)) {
        if (!hd->chase && !again) hd->soon = 15.0f;
        hd->chase = true;
      }
      // It goes to the mean, so it gets there also while somebody plays, and it ends when it stays there, not
      // when it only passes on the way back
      if (!hd->chase || mean > 0.18f) hd->there = 0.0f; else hd->there += real;
      if (hd->there > 0.7f || (off < 0.05f && mean < 0.12f)) hd->chase = false;
      const bool  quick = hd->chase || hd->still > STILL_TIME;
      const float slow = real * (quick ? 0.96f : far > 0.4f ? 0.024f / far : 0.06f);
      if (hd->chase && far > LEASH) { const Way r = rest(); hd->rx = r.x; hd->ry = r.y; hd->rz = r.z; }   // turned over there is no way along the straight line
      else if (hd->chase && hd->still < STILL_TIME) { hd->rx += (hd->ax - hd->rx) * slow; hd->ry += (hd->ay - hd->ry) * slow; hd->rz += (hd->az - hd->rz) * slow; }
      else { hd->rx += dx * slow; hd->ry += dy * slow; hd->rz += dz * slow; }
      // nothing corrects the yaw, so it always fades a little. After a large turn that lasts it fades at once: one has walked on with the panel
      if (fabsf(hd->yaw) < WALK) hd->gone = 0.0f; else if (hd->gone < 60.0f) hd->gone += real;
      if (hd->gone > WALK_TIME) hd->walk = true; else if (fabsf(hd->yaw) < 0.05f) hd->walk = false;
      const float fade = hd->walk ? 1.5f * real : quick ? 0.96f * real : 0.15f * real, turned = hd->yaw * fade;
      hd->yaw -= turned; hd->sw -= turned;   // that is no movement
      const float n2 = hd->rx * hd->rx + hd->ry * hd->ry + hd->rz * hd->rz;
      if (!(n2 > 0.01f)) { hd->rx = gx; hd->ry = gy; hd->rz = gz; }   // turned right over
      else { const float n = 1.0f / sqrtf(n2); hd->rx *= n; hd->ry *= n; hd->rz *= n; }

      // the eye was straight ahead, at -z. The turn that brings gravity from rest to now takes it along
      const Way r = rest();
      float vx = r.x * gz - gx * r.z, vy = r.y * gz - gy * r.z;
      // so does a turn about the vertical; without a gyroscope one like a steering wheel stands for it
      const float roll = hd->gyro ? sinf(hd->yaw) : r.x * gy - r.y * gx;
      vx += roll * r.y; vy -= roll * r.x;
      const float force = p.force > 0.0f && p.force < 20.0f ? p.force * EYE : 0.0f;
      vx *= force; vy *= force;

      // left alone, the eye sways
      const float v2 = vx * vx + vy * vy;
      if (v2 < 0.02f) hd->calm += real; else hd->calm = 0.0f;
      if (hd->calm > 60.0f) hd->calm = 60.0f;
      const float sway = p.sway > 0.0f && p.sway <= 1.0f ? p.sway : 0.0f, to = hd->calm >= CALM_TIME ? sway : 0.0f;
      const float by = real * (to > hd->swing ? 0.3f : 1.5f);
      hd->swing += clip(to - hd->swing, -by, by);
      vx += REACH * hd->swing * sinf(hd->wave); vy += 0.6f * REACH * hd->swing * sinf(hd->wave * (4.0f / 3.0f));

      // no sudden stop at the end
      const float soft = limit(vx, vy);
      tx = vx * soft; ty = vy * soft;
    }

    // Column and row of the room for a pixel of the panel
    void place(int x, int y, int &c, int &r) const {
      switch (hd->floor) {
        case 0:  c = x;             r = y;             break;
        case 1:  c = y;             r = hd->w - 1 - x; break;
        case 2:  c = hd->w - 1 - x; r = hd->h - 1 - y; break;
        default: c = hd->h - 1 - y; r = x;             break;
      }
    }

    // Everything that is the same for a whole column, row or frame
    void prepare(const Params &p) {
      float px = hd->ex, py = hd->ey;
      switch (hd->floor) {
        case 0:  ex =  px; ey =  py; break;
        case 1:  ex =  py; ey = -px; break;
        case 2:  ex = -px; ey = -py; break;
        default: ex = -py; ey =  px; break;
      }
      ex *= unit; ey *= unit;
      const bool lies = hd->floor & 1;
      roomW = lies ? hd->h : hd->w; roomH = lies ? hd->w : hd->h;
      hx = roomW * 0.5f; hy = roomH * 0.5f;
      eye  = ahead(hd->ex, hd->ey) * unit;
      deep = unit * (p.depth > 0.3f && p.depth < 20.0f ? p.depth : 0.3f);
      tile = unit / (p.tiles > 1.0f && p.tiles < 64.0f ? p.tiles : 1.0f);
      scale = (eye + deep) / eye; end = 1.0f / scale;
      toTile = 1.0f / tile; toDeep = 2.0f / deep; toEye = 1.0f / eye; toX = 1.0f / hx; toY = 1.0f / hy;
      for (int i = 0; i < roomW; i++) measure(cols[i], i + 0.5f - hx - ex, hx, ex);
      for (int i = 0; i < roomH; i++) measure(rows[i], i + 0.5f - hy - ey, hy, ey);
      if (p.tunnel) return;
      beyond = (eye + deep + 3.0f * unit) / (eye + deep); toFar = 1.0f / (scale * beyond);
      for (int i = 0; i < roomW; i++) cols[i].hill = hy * (0.55f + 0.18f * sinf((ex + cols[i].d * scale * beyond) * 2.3f * toX + 1.0f));
      turnCube();
    }

    void measure(Line &l, float d, float wall, float at) const {
      l.far = d > 0.0f;
      l.reach = l.far ? wall - at : wall + at;   // never less than d
      if (!(l.reach > 0.01f)) l.reach = 0.01f;
      const float to = 1.0f / l.reach;
      l.d = d;
      l.a = clip(fabsf(d) * to, 0.001f, 1.0f);
      l.inv = 1.0f / l.a;
      l.back = unity(0.5f + (end - l.a) * l.reach);
      l.steep = l.inv * to;
      l.z = eye * (l.inv - 1.0f);
      l.dim = l.z < deep ? corner((l.z - 0.5f * deep) * toDeep) : corner(1.0f);
      // tiles are finer than pixels far away, so look at several places inside the pixel
      float joint = 0.0f, check = 0.0f;
      const float wide = 0.7f * toTile, step = to / SAMPLES;
      for (int i = 0; i < SAMPLES; i++) {
        const float a = clip(fabsf(d) * to + (i - (SAMPLES - 1) * 0.5f) * step, 0.001f, 1.0f);
        const float t = eye * (1.0f / a - 1.0f) * toTile, part = t - floorf(t);
        if (part < wide || part > 1.0f - wide) joint += 1.0f / SAMPLES;
        check += (int(t) & 1) ? 1.0f / SAMPLES : -1.0f / SAMPLES;
      }
      l.joint = joint; l.check = check;
    }

    // How much of a pixel lies on the left or right wall, not on the floor or ceiling, if there were no back wall
    float seam(const Line &c, const Line &r) const {
      // both change evenly over the picture, by 1 / reach per pixel
      return unity(0.5f + (c.a - r.a) * (c.reach < r.reach ? c.reach : r.reach));
    }

    // The part of a pixel, 0..1, that a line of half the width hw covers at this distance. f: size of the pixel there, a: 1 / f
    static float line(float dist, float hw, float f, float a) {
      const float lo = dist - 0.5f * f > -hw ? dist - 0.5f * f : -hw, hi = dist + 0.5f * f < hw ? dist + 0.5f * f : hw;
      return hi > lo ? (hi - lo) * a : 0.0f;
    }

    // Joints between tiles across the view: at is the place on the wall
    float joints(float at, float f, float a) const {
      const float t = at * toTile + 0.5f, near = fabsf(t - floorf(t) - 0.5f) * tile;
      return line(near, 0.7f, f, a);
    }

    // Two strips on every wall of the tunnel
    float strips(float at, float wall, float f, float a) const { return line(fabsf(at) - 0.5f * wall, 0.045f * unit, f, a); }

    // Chequered: -1..1, soft where it changes
    float checks(float at, float a) const {
      const float t = at * 0.5f * toTile, part = t - floorf(t);   // 0..0.5 one colour, 0.5..1 the other
      const float d = part < 0.5f ? (part < 0.25f ? part : 0.5f - part) : (part < 0.75f ? 0.5f - part : part - 1.0f);
      return clip(d * 4.0f * tile * a, -1.0f, 1.0f);
    }

    // Light of the lamp in the middle of the ceiling
    float lit(float x, float y, float z, float nx, float ny, float nz) const {
      const float vx = -x, vy = -0.8f * hy - y, vz = 0.5f * deep - z;
      const float s = 0.5f * (hx + hy), n = vx * nx + vy * ny + vz * nz;
      return 0.28f + (n > 0.0f ? 1.5f * n * s / (vx * vx + vy * vy + vz * vz + 0.6f * s * s) : 0.0f);
    }

    // Corners are a little darker
    static float corner(float at) { const float k = unity((fabsf(at) - 0.7f) * (1.0f / 0.3f)); return 1.0f - 0.35f * k * k; }

    WINDOW_HOT Rgb roomAt(const Line &c, const Line &r, const Look &look) const {
      const float b = c.back * r.back;
      Rgb p = { 0, 0, 0 };
      if (b < 1.0f) {
        const float s = seam(c, r);
        if (s > 0.0f) {   // left or right
          const float at = clip(ey + r.d * c.inv, -hy, hy), z = c.z < deep ? c.z : deep;
          float l = lit(c.far ? hx : -hx, at, z, c.far ? -1.0f : 1.0f, 0.0f, 0.0f) * corner(at * toY) * c.dim;
          const float wide = 1.0f + fabsf(r.d) * c.steep;   // slanted joints: a pixel also covers what lies beside it, or they break up into dots
          const float j = joints(at, c.inv * wide, c.a / wide);
          l *= 1.0f - 0.55f * (j > c.joint ? j : c.joint);
          p = times(c.far ? look.right : look.left, l * s);
        }
        if (s < 1.0f) {   // floor or ceiling
          const float at = clip(ex + c.d * r.inv, -hx, hx), z = r.z < deep ? r.z : deep;
          const float dark = corner(at * toX) * r.dim;
          Rgb q;
          if (r.far) {
            const float k = 0.5f + 0.5f * checks(at, r.a) * r.check;
            // the shadow of the cube
            const float vx = at, vz = z - cz, d = 1.0f - (vx * vx + vz * vz) * toShadow;
            q = times(mix(look.floorA, look.floorB, k), 1.25f * dark * lit(at, hy, z, 0.0f, -1.0f, 0.0f) * (d > 0.0f ? 1.0f - 0.75f * d : 1.0f));
          } else {
            q = times(look.ceiling, 0.55f * dark);
            // the lamp
            const float lx = 0.30f * hx, lz = 0.16f * deep;
            const float k = unity(0.5f + (lx - fabsf(at)) * r.a) * unity(0.5f + (lz - fabsf(z - 0.5f * deep)) * r.a * r.a * r.reach * toEye);
            q = mix(q, { 255, 245, 215 }, k);
          }
          p.r += q.r * (1.0f - s); p.g += q.g * (1.0f - s); p.b += q.b * (1.0f - s);
        }
      }
      if (b > 0.0f) p = mix(p, backAt(ex + c.d * scale, ey + r.d * scale, c.hill, look), b);
      return p;
    }

    // The back wall, with a window to the night outside
    Rgb backAt(float x, float y, float hill, const Look &look) const {
      const float dark = corner(x * toX) * corner(y * toY);
      Rgb p = times(look.back, dark * lit(x, y, deep, 0.0f, 0.0f, -1.0f));
      const float wx = 0.52f * hx, wy = 0.46f * hy, mid = -0.20f * hy;   // half the size of the window, and its height
      const float ix = wx - fabsf(x), iy = wy - fabsf(y - mid);
      const float in = unity(0.5f + ix * end) * unity(0.5f + iy * end);
      if (in <= 0.0f) return p;
      // outside, much farther away: hills, a sky and the moon
      const float qx = ex + (x - ex) * beyond, qy = ey + (y - ey) * beyond;
      Rgb q = mix({ 8, 12, 60 }, { 60, 40, 130 }, unity(0.5f + 0.5f * qy * toY));
      const float mx = qx - 0.35f * hx, my = qy + 0.55f * hy, moon = 0.38f * (hx < hy ? hx : hy);
      q = mix(q, { 255, 240, 190 }, unity(0.5f + (moon - sqrtf(mx * mx + my * my)) * toFar));
      q = mix(q, { 5, 40, 30 }, unity(0.5f + (qy - hill) * toFar));
      // the bars, and the frame
      const float bar = 0.05f * (hx < hy ? hx : hy), near = fabsf(x) < fabsf(y - mid) ? fabsf(x) : fabsf(y - mid), rim = ix < iy ? ix : iy;
      const float wood = line(near, bar, scale, end) + line(rim, 2.0f * bar, scale, end);
      q = mix(q, { 250, 235, 215 }, unity(wood));
      return mix(p, q, in);
    }

    // ---- the cube ----

    void turnCube() {
      const float small = 0.5f * (hx < hy ? 2.0f * hx : 2.0f * hy);
      half = 0.27f * small; if (half > 0.27f * deep) half = 0.27f * deep;
      toShadow = 1.0f / (5.0f * half * half);
      cz = 0.5f * deep;
      cy = 0.24f * hy + 0.07f * hy * sinf(hd->turn * 1.5f);   // it floats up and down
      const float a = hd->turn, b = 0.6f + 0.35f * sinf(hd->turn * 0.5f);
      const float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
      const float axes[3][3] = { { ca, 0.0f, sa }, { sa * sb, cb, -ca * sb }, { -sa * cb, sb, ca * cb } };
      memcpy(m, axes, sizeof(m));
      // light from the lamp and a little from the eye, or its front would be dark
      const float lx = 0.25f, ly = -0.85f, lz = -0.45f;
      const float vx = ex, vy = ey - cy, vz = -eye - cz;
      ox = m[0][0] * vx + m[0][1] * vy + m[0][2] * vz;
      oy = m[1][0] * vx + m[1][1] * vy + m[1][2] * vz;
      oz = m[2][0] * vx + m[2][1] * vy + m[2][2] * vz;
      const float at[3] = { ox, oy, oz };
      for (int i = 0; i < 3; i++) {
        front[i] = fabsf(at[i]) - half;   // above 0: this side looks at the eye
        const float shade = m[i][0] * lx + m[i][1] * ly + m[i][2] * lz, s = at[i] < 0.0f ? -shade : shade;
        lamp[i] = 0.42f + 0.75f * (s > 0.0f ? s : 0.3f * s);
      }
      const float k = eye / (eye + cz), r = half * 1.74f * eye / (eye + cz - 1.74f * half) + 1.5f;
      sx = -ex * k; sy = (cy - ey) * k; sr2 = r * r;   // from the eye, like Line::d
      // seen from the side a ball is stretched
      const float off = 1.0f + (ex * ex + (cy - ey) * (cy - ey)) / ((eye + cz) * (eye + cz));
      sr2 *= off;
    }

    // Does the ray d (in the axes of the cube) hit the cube? Which side, and how bright is it there? The ray enters
    // through a side that looks at the eye. Everything is multiplied by |d|, because this chip divides slowly
    bool hitCube(const float *d, int &face, float &light) const {
      const float o[3] = { ox, oy, oz };
      for (int i = 0; i < 3; i++) {
        if (!(front[i] > 0.0f) || !(d[i] * o[i] < 0.0f)) continue;
        const int j = i == 2 ? 0 : i + 1, k = i == 0 ? 2 : i - 1;
        const float a = fabsf(d[i]), u = fabsf(o[j] * a + d[j] * front[i]), v = fabsf(o[k] * a + d[k] * front[i]);
        const float edge = u > v ? u : v, lim = half * a;
        if (edge >= lim) continue;
        face = i;
        light = edge > 0.84f * lim ? 0.6f * lamp[i] : lamp[i];   // a dark rim shows the edges
        return true;
      }
      return false;
    }

    // How many of the four parts of a pixel show the cube, and the sum of their colours
    WINDOW_HOT int cubeAt(const Line &c, const Line &r, const Look &look, Rgb &sum) const {
      const float qx = c.d - sx, qy = r.d - sy;
      if (qx * qx + qy * qy > sr2) return 0;
      float mid[3];
      for (int i = 0; i < 3; i++) mid[i] = m[i][0] * c.d + m[i][1] * r.d + m[i][2] * eye;
      int hits = 0;
      for (int i = 0; i < 4; i++) {
        const float dx = i & 1 ? 0.25f : -0.25f, dy = i & 2 ? 0.25f : -0.25f;
        const float d[3] = { mid[0] + m[0][0] * dx + m[0][1] * dy, mid[1] + m[1][0] * dx + m[1][1] * dy, mid[2] + m[2][0] * dx + m[2][1] * dy };
        int face = 0; float light = 0.0f;
        if (!hitCube(d, face, light)) continue;
        hits++;
        sum.r += look.cube[face].r * light; sum.g += look.cube[face].g * light; sum.b += look.cube[face].b * light;
      }
      return hits;
    }

    // ---- the tunnel ----

    float depthAt(float a) const { return eye * (1.0f / clip(a, 0.001f, 1.0f) - 1.0f); }

    // How much ring there is from 0 to t, counted in rings
    static float ringsTo(float t) { const float n = floorf(t), part = t - n; return n * RING + (part < RING ? part : RING); }

    // The average colour of the tunnel in one column or row: glowing rings, and darker walls between them
    void paintRing(Line &l, const uint32_t *lut, float bright) const {
      Rgb sum = { 0, 0, 0 }, all = { 0, 0, 0 };
      const float to = 1.0f / l.reach;
      // how much of the pixel is ring: exactly, or the far ones would flicker
      const float t0 = depthAt(l.a + 0.5f * to) * toTile + hd->travel, t1 = depthAt(l.a - 0.5f * to) * toTile + hd->travel;
      const float share = t1 - t0 > 1e-3f ? (ringsTo(t1) - ringsTo(t0)) / (t1 - t0) : t0 - floorf(t0) < RING ? 1.0f : 0.0f;
      const float glow = 0.2f + 0.8f * unity(share);
      for (int i = 0; i < SAMPLES; i++) {
        const float z = depthAt(l.a + (i - (SAMPLES - 1) * 0.5f) * to / SAMPLES);
        // the colour runs on from ring to ring without a step
        const uint32_t c = lut[uint8_t(int((z * toTile + hd->travel) * 24.0f))];
        const float fog = bright / (SAMPLES * (1.0f + 0.35f * z * z / (deep * deep)));
        const float k = fog * glow, j = 0.55f * fog;
        const float cr = c >> 16 & 255, cg = c >> 8 & 255, cb = c & 255;
        sum.r += cr * k; sum.g += cg * k; sum.b += cb * k;
        all.r += cr * j; all.g += cg * j; all.b += cb * j;
      }
      l.ring = sum; l.strip = all;
    }
};

}  // namespace tiltwindow
