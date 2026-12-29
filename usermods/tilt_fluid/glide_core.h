#pragma once
/*
 * How far light seems to glide over the panel when it is moved, for things whose colours depend on the angle to the light
 * and to the eye, such as the holographic foil (holo_core.h).
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * Only movements count, not positions. So it works in the hands, lying flat and standing up alike. The accelerometer gives
 * every tilt. A turn about the vertical, the way one mostly turns a card that is held upright, takes the gyroscope.
 *
 * The slide is a whole number that wraps around, 65536 per cycle. So it can go on for ever without a jump and without
 * getting less exact.
 *
 * Axes: x right, y DOWN, z into the panel. The state holds no pointers, because WLED copies effect data with memcpy.
 */
#include <stdint.h>
#include <math.h>

namespace tiltglide {

constexpr float PI2   = 6.2831853f;
constexpr float QUIET = 0.015f;   // rad/s: less than this is an error of the gyroscope's zero

// What an effect has to know about the movement of the panel
struct Motion {
  float dt    = 0.0f;    // seconds, scaled by speed: for the demo
  float speed = 1.0f;    // what dt is scaled by: everything else goes by real time
  float gx    = 0.0f, gy = 1.0f, gz = 0.0f;   // gravity along x, y and z, in g. All 0 = no news
  float wx    = 0.0f, wy = 0.0f, wz = 0.0f;   // how the panel is being turned, rad/s, right-hand rule. All 0 = no gyroscope
  float force = 1.0f;    // how far a tilt goes
  float drift = 1.0f;    // how fast it glides by itself
  bool  demo  = false;   // tilts by itself
};

inline float within(float a, float lo, float hi) { return a > lo ? a < hi ? a : hi : lo; }   // NAN gives lo
inline float wrap(float a, float n) { a -= n * floorf(a / n); return a >= 0.0f && a < n ? a : 0.0f; }

// Part of the state of an effect, which starts with all of it 0
struct Glide {
  float    sx, sy, sz;        // gravity, smoothed
  float    turn;              // from which side the light comes, radians; turns with the panel
  float    restX, restY;      // of the slide: less than one unit
  uint32_t slideX, slideY;    // how far it has slid
  float    wave, show;        // clocks: direction of the drift, demo
  bool     awake;

  // dt, real: seconds since the last frame, scaled and not, neither 0 nor large. far: cycles per radian of tilt.
  // drift: cycles per second by itself. Gives how far the light has moved in this frame because of a tilt, radians
  void glide(const Motion &p, float dt, float real, float far, float drift, float &byX, float &byY) {
    float tx = 0.0f, ty = 0.0f, tz = 0.0f;   // how far the panel was turned since the last frame, radians
    if (p.demo) {
      show = wrap(show + dt, 10.0f * PI2);
      tx = 0.30f * cosf(show * 0.7f + 1.0f) * dt;
      ty = 0.42f * cosf(show * 1.1f) * dt;
      awake = false;
    } else feel(p, real, tx, ty, tz);

    // the light and the eye stay in the room, so seen from the panel they turn the other way
    turn = wrap(turn - tz, PI2);
    byX = ty; byY = -tx;
    // by itself, along a direction that swings to and fro
    wave = wrap(wave + 0.15f * real, PI2);
    const float along = 0.65f + 0.6f * sinf(wave), by = drift * real;
    push(slideX, restX, far * byX + by * cosf(along));
    push(slideY, restY, far * byY + by * sinf(along));
  }

  // The slide in this frame. aside: how far the light stands to the side, in cycles: it matters when the panel turns like a
  // steering wheel
  void now(float aside, uint32_t &x, uint32_t &y) const {
    aside *= 65536.0f;
    x = slideX + uint32_t(int32_t(aside * cosf(turn)));
    y = slideY + uint32_t(int32_t(aside * sinf(turn)));
  }

  private:
    // Slides by a part of a cycle. What is too small for a whole unit waits for the next frame
    static void push(uint32_t &slide, float &rest, float by) {
      rest += by * 65536.0f;
      if (!(rest > -1e7f && rest < 1e7f)) rest = 0.0f;
      const int32_t n = int32_t(rest);
      slide += uint32_t(n);
      rest -= n;
    }

    // How far the panel was turned. Tilts come from the change of gravity, so they do not add up errors;
    // only the part about gravity itself has to come from the gyroscope
    void feel(const Motion &p, float real, float &tx, float &ty, float &tz) {
      const float g2 = p.gx * p.gx + p.gy * p.gy + p.gz * p.gz;
      if (g2 > 0.25f && g2 < 4.0f) {   // neither broken nor in the middle of a jolt (NAN is not)
        const float n = 1.0f / sqrtf(g2), gx = p.gx * n, gy = p.gy * n, gz = p.gz * n;
        if (!awake) { awake = true; sx = gx; sy = gy; sz = gz; }
        const float dx = gx - sx, dy = gy - sy, dz = gz - sz;
        // slowly for small changes, so that noise is not seen, quickly for large ones
        float k = real * (1.5f + 400.0f * sqrtf(dx * dx + dy * dy + dz * dz));
        const float most = real * 25.0f < 1.0f ? real * 25.0f : 1.0f;
        if (k > most) k = most;
        float x = sx + dx * k, y = sy + dy * k, z = sz + dz * k;
        const float size = x * x + y * y + z * z;
        if (size > 0.01f) {
          const float s = 1.0f / sqrtf(size); x *= s; y *= s; z *= s;
          tx = y * sz - z * sy; ty = z * sx - x * sz; tz = x * sy - y * sx;
        } else { x = gx; y = gy; z = gz; }   // turned right over between two frames
        sx = x; sy = y; sz = z;
      }
      if (!awake || !(p.wx * p.wx + p.wy * p.wy + p.wz * p.wz < 1600.0f)) return;
      float about = p.wx * sx + p.wy * sy + p.wz * sz;
      about = about > QUIET ? about - QUIET : about < -QUIET ? about + QUIET : 0.0f;
      about *= real;
      tx += about * sx; ty += about * sy; tz += about * sz;
    }
};

}  // namespace tiltglide
