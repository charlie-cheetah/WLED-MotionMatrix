#pragma once
/*
 * Feels a tap with a finger on the case of the panel, and about where it was.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * A tap is over after a few milliseconds. The sensor smooths its readings (30 Hz), which stretches it to about 15 ms, so
 * one reading every 8 ms does see it: as a jump that does not go on from the readings before. A hand that moves the panel
 * cannot change direction that fast. While the panel is shaken the readings jump more, and then a tap has to be harder too.
 *
 * Where: a tap beside the middle also turns the panel a little, which the gyroscope feels. This is an estimate for a panel
 * that is free to move; how it is held or what it stands on changes the distance, but hardly the direction.
 */
#include <stdint.h>
#include <math.h>
#include "motion_core.h"

namespace tiltknock {

class Knock {
  public:
    uint16_t count = 0;        // goes up by one with every jump, also a very small one: compare strength with what you want
    float strength = 0.0f;     // of the last one, g
    float acc[3]  = {};        // which way the reading of the accelerometer jumped, g, chip axes
    float rate[3] = {};        // the same for the gyroscope, rad/s

    // turned: degrees per second as read, a: g, not smoothed. now: ms
    void feed(const float turned[3], const float a[3], uint32_t now) {
      const uint32_t dt = now - _last;
      if (dt == 0) return;
      if (_have < 2 || dt > 100) {   // nothing recent to compare with
        if (dt > 100) _have = 0;
        keep(turned, a, now, dt);
        _have++;
        _state = State::Idle;
        _wild = 0.0f;
        return;
      }
      // how far it is from where the last two readings were heading
      float on = float(dt) / _step; if (on > 2.5f) on = 2.5f;
      float r = 0.0f, slope = 0.0f;
      for (int i = 0; i < 3; i++) { const float e = _a[i] - _b[i], d = a[i] - _a[i] - e * on; r += d * d; slope += e * e; }
      r = sqrtf(r);
      // The sensor has a new reading only every 4.5 ms, so nobody knows when exactly it was taken. While the reading changes
      // fast that alone looks like a jump
      const float late = sqrtf(slope) / _step * LATE_MS;
      if (!(r < 100.0f)) r = 0.0f;   // broken input
      if (dt > 20) r *= 20.0f / dt;  // after a longer gap a movement of the hand looks like a jump as well

      // A shake bends the readings all the time, a tap only for a moment, so the mean tells them apart. How far a bent line
      // is off grows with the square of the time between the readings
      const float square = 0.5f * dt * (dt + _step), usual = _wild * square;
      float bend = r > NOISE ? (r - NOISE) / square : 0.0f;
      if (_wild > 0.0f && bend > 6.0f * _wild + 0.002f) bend = 6.0f * _wild + 0.002f;   // one hard tap must not hide the next one
      const float part = dt < 60 ? dt / 200.0f : 0.3f;
      const uint32_t since = now - _began;
      const bool free = _state == State::Idle || (_state == State::Hold && (since > HOLD_MS || r > 2.0f * strength));
      if (_state == State::Look) {
        if (r > _most) _most = r;
        look(turned, a);
        if (since >= LOOK_MS) {
          strength = _most;
          for (int i = 0; i < 3; i++) { acc[i] = _acc[i]; rate[i] = _rate[i] * 0.0174532925f; }
          count++;
          _state = State::Hold;
        }
      } else if (free && r > LEAST && r > 3.5f * usual + late) {
        _state = State::Look;
        _began = now;
        _most  = r;
        for (int i = 0; i < 3; i++) { _from[i] = _a[i]; _turn[i] = _w[i]; _acc[i] = _rate[i] = 0.0f; }
        look(turned, a);
      }
      _wild += (bend - _wild) * part;
      keep(turned, a, now, dt);
    }

    static constexpr float LEAST = 0.025f;   // g, below that it is noise

  private:
    static constexpr float NOISE = 0.012f, LATE_MS = 5.0f;
    enum class State : uint8_t { Idle, Look, Hold };
    static constexpr uint32_t LOOK_MS = 30, HOLD_MS = 120;   // after that the case has stopped ringing

    float    _a[3] = {}, _b[3] = {}, _w[3] = {};   // the last reading, the one before, the last rates
    float    _from[3] = {}, _turn[3] = {}, _acc[3] = {}, _rate[3] = {};
    float    _step = 8.0f, _wild = 0.0f, _most = 0.0f;
    uint32_t _last = 0, _began = 0;
    uint8_t  _have = 0;
    State    _state = State::Idle;

    void keep(const float turned[3], const float a[3], uint32_t now, uint32_t dt) {
      for (int i = 0; i < 3; i++) { _b[i] = _a[i]; _a[i] = a[i]; _w[i] = turned[i]; }
      _last = now;
      _step = dt < 100 ? float(dt) : 100.0f;
    }

    // Only the first swing tells the direction, what springs back does not count
    void look(const float turned[3], const float a[3]) { larger(_acc, a, _from); larger(_rate, turned, _turn); }

    static void larger(float *most, const float *v, const float *from) {
      float d[3], dd = 0.0f, mm = 0.0f, dm = 0.0f;
      for (int i = 0; i < 3; i++) { d[i] = v[i] - from[i]; dd += d[i] * d[i]; mm += most[i] * most[i]; dm += d[i] * most[i]; }
      if (dd > mm && dm >= 0.0f) for (int i = 0; i < 3; i++) most[i] = d[i];
    }
};

// Where the finger was, in halves of the short side from the middle of the panel; w, h: half of the panel in the same unit.
// jx, jy, jz: how the panel jumped, g: right, down, away from the viewer. t: how it was turned by that
inline void whereTapped(float jx, float jy, float jz, const tiltmotion::Turning &t, float w, float h, float &x, float &y) {
  constexpr float FREE = 0.40f;   // for a stiff panel with 32 cm sides and a sensor that smooths with 30 Hz
  const float side = sqrtf(jx * jx + jy * jy);
  x = y = 0.0f;
  if (fabsf(jz) >= 0.6f * side && fabsf(jz) > 0.005f) {   // on the front or on the back
    x = -FREE * w * w * t.y / jz;
    y =  FREE * h * h * t.x / jz;
  } else if (side > 0.005f) {   // on the edge: where it was pushed from
    const float ux = jx / side, uy = jy / side, off = FREE * (w * w + h * h) * t.z / side;
    const float a = fabsf(ux) > 1e-3f ? w / fabsf(ux) : 1e6f, b = fabsf(uy) > 1e-3f ? h / fabsf(uy) : 1e6f, out = a < b ? a : b;
    x = -ux * out + uy * off;
    y = -uy * out - ux * off;
  }
  x = x > -w ? (x < w ? x : w) : -w;
  y = y > -h ? (y < h ? y : h) : -h;
}

}  // namespace tiltknock
