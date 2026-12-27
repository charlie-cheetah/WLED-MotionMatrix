#pragma once
/*
 * What the motion sensor feels, in the directions of the panel: which way is down, and how the panel is being turned.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * On the panel x points to the right and y down. By the axes printed on the board, with the board plugged into the
 * back of the panel, chip +X is up and chip +Y is right, so chip +Z points away from the viewer.
 */
#include <stdint.h>
#include <math.h>

namespace tiltmotion {

// Turns an accelerometer reading into gravity on the panel, in the same unit. The sensor shows the reaction to gravity,
// so its sign is flipped here. turns: extra quarter turns clockwise
inline void toPanel(float ax, float ay, uint8_t turns, bool mirror, float &gx, float &gy) {
  float x = -ay, y = ax;
  for (uint8_t i = turns & 3; i > 0; i--) { const float t = x; x = -y; y = t; }
  gx = mirror ? -x : x;
  gy = y;
}

// The part of gravity that points through the panel, away from the viewer
inline float intoPanel(float az, bool mirror) { return mirror ? az : -az; }

// How the panel itself is being turned, in rad/s, by the right-hand rule about x (right), y (down) and z (into the panel):
//   x > 0  the lower edge goes away from the viewer
//   y > 0  the left edge goes away from the viewer
//   z > 0  clockwise as the viewer sees it
struct Turning {
  float x = 0.0f, y = 0.0f, z = 0.0f;

  // for a picture that is flipped left to right, flipped upside down, or has its rows and columns swapped
  void flipX()     { y = -y; z = -z; }
  void flipY()     { x = -x; z = -z; }
  void transpose() { const float t = -x; x = -y; y = t; z = -z; }
};

// Turns the rates of the gyroscope, chip axes, into those of the panel
inline Turning turningOnPanel(float rx, float ry, float rz, uint8_t turns, bool mirror) {
  Turning t;
  toPanel(rx, ry, turns, false, t.x, t.y);
  t.x = -t.x; t.y = -t.y; t.z = rz;   // toPanel() flips the sign
  if (mirror) { t.x = -t.x; t.z = -t.z; }   // the board is turned around the vertical: its front looks at the viewer
  return t;
}

// A gyroscope never shows 0 when it is still: this kind is off by up to 10 degrees per second, and that changes with the
// temperature. Whenever nothing has moved for a moment, what it shows is taken as the new zero.
// Before the first such moment all rates are 0, so an effect behaves as if there was no gyroscope.
class Gyro {
  public:
    float x = 0.0f, y = 0.0f, z = 0.0f;   // smoothed, rad/s, chip axes

    bool ready() const { return _known; }

    // The sensor was started anew. The old zero may no longer be right
    void reset() { *this = Gyro(); }

    // rate: degrees per second as read, acc: g. now: ms. gap: the reading before this one is old
    void feed(const float rate[3], const float acc[3], uint32_t now, bool gap) {
      if (rate[0] == 0.0f && rate[1] == 0.0f && rate[2] == 0.0f) return;   // it has not started yet
      watch(rate, acc, now, _count > 0 && now - _fed > 1000);   // twice a second is enough to see that it lies still
      _fed = now;
      if (!_known) return;
      constexpr float RAD = 0.0174532925f;
      const float k = gap ? 1.0f : 0.4f;
      x += ((rate[0] - _zero[0]) * RAD - x) * k;
      y += ((rate[1] - _zero[1]) * RAD - y) * k;
      z += ((rate[2] - _zero[2]) * RAD - z) * k;
    }

    float zero(int i) const { return _zero[i]; }

  private:
    static constexpr float    STILL_RATE = 2.0f;    // degrees per second between the largest and the smallest reading
    static constexpr float    STILL_ACC  = 0.04f;   // the same in g
    static constexpr float    MOST_OFF   = 15.0f;   // a zero further away than this is a steady turn, not an error
    static constexpr uint32_t STILL_MS   = 700;
    static constexpr uint32_t SURE_MS    = 4000;    // for a zero that is far from the last one: that could be a slow, even turn

    float    _zero[3] = { 0.0f, 0.0f, 0.0f };
    float    _low[6] = {}, _high[6] = {}, _sum[3] = {};
    uint32_t _since = 0, _fed = 0;
    uint16_t _count = 0;
    bool     _known = false;

    void watch(const float rate[3], const float acc[3], uint32_t now, bool lost) {
      bool still = _count > 0 && !lost;
      for (int i = 0; i < 6 && still; i++) {
        const float v = i < 3 ? rate[i] : acc[i - 3];
        if (v < _low[i])  _low[i]  = v;
        if (v > _high[i]) _high[i] = v;
        still = _high[i] - _low[i] < (i < 3 ? STILL_RATE : STILL_ACC);
      }
      if (!still || _count >= 5000) {   // start again with this reading
        for (int i = 0; i < 6; i++) _low[i] = _high[i] = i < 3 ? rate[i] : acc[i - 3];
        for (int i = 0; i < 3; i++) _sum[i] = 0.0f;
        _since = now;
        _count = 0;
      }
      for (int i = 0; i < 3; i++) _sum[i] += rate[i];
      _count++;
      if (_count < 30 || now - _since < STILL_MS) return;
      float mean[3];
      bool near = _known;
      for (int i = 0; i < 3; i++) {
        mean[i] = _sum[i] / _count;
        if (fabsf(mean[i]) > MOST_OFF) return;
        if (fabsf(mean[i] - _zero[i]) > 3.0f) near = false;
      }
      if (_known && !near && now - _since < SURE_MS) return;
      for (int i = 0; i < 3; i++) _zero[i] = mean[i];
      _known = true;
      _count = 0;
    }
};

// Which way is down, from both parts of the sensor. The accelerometer alone cannot tell a push from a tilt. The gyroscope
// can, but its errors add up. So the gyroscope moves the direction at once and the accelerometer corrects it slowly.
// Before the gyroscope knows its zero this is just what the accelerometer shows.
class Down {
  public:
    float x = 0.0f, y = 0.0f, z = 0.0f;   // like the reading of the accelerometer at rest, g, chip axes
    float pushX = 0.0f, pushY = 0.0f, pushZ = 0.0f;   // the rest of the reading: how the panel is pushed, g, chip axes. 0 while !ready()

    bool ready() const { return _running; }   // the gyroscope knows its zero and is used here

    // rate: degrees per second as read, acc: g, already smoothed. dt: seconds since the reading before. gap: that one is old
    void feed(const float rate[3], const float acc[3], const Gyro &gyro, float dt, bool gap) {
      constexpr float RAD = 0.0174532925f;
      float w[3];
      for (int i = 0; i < 3; i++) w[i] = (rate[i] - gyro.zero(i)) * RAD;
      const float size = length(acc[0], acc[1], acc[2]);
      if (!gyro.ready() || gap || !_running || !(dt > 0.0f && dt < 0.2f)) {
        x = acc[0]; y = acc[1]; z = acc[2];
        _running = gyro.ready() && !gap;
      } else {
        // the mean of this rate and the one before; a direction that is fixed in the room turns the other way round
        const float a = 0.5f * (w[0] + _was[0]) * dt, b = 0.5f * (w[1] + _was[1]) * dt, c = 0.5f * (w[2] + _was[2]) * dt;
        const float nx = x - (b * z - c * y), ny = y - (c * x - a * z), nz = z - (a * y - b * x);
        const float n = length(nx, ny, nz), keep = n > 0.01f ? length(x, y, z) / n : 0.0f;
        // a reading that is not 1 g contains a push, so it counts less
        float trust = 1.0f - 4.0f * fabsf(size - 1.0f);
        if (!(trust > 0.05f)) trust = 0.05f;
        const float k = CORRECT * trust * dt;
        x = nx * keep; y = ny * keep; z = nz * keep;
        x += (acc[0] - x) * k; y += (acc[1] - y) * k; z += (acc[2] - z) * k;
      }
      for (int i = 0; i < 3; i++) _was[i] = w[i];
      // while it turns, the smoothed accelerometer is a little late, which looks like a push
      pushX = _running ? acc[0] - x : 0.0f; pushY = _running ? acc[1] - y : 0.0f; pushZ = _running ? acc[2] - z : 0.0f;
      const float push = _running ? length(pushX, pushY, pushZ) - LATE * length(w[0], w[1], w[2]) : 0.0f;
      _push = push > 0.0f ? push : 0.0f;
    }

    // How hard the panel is being pushed in any direction, in g. 0 as long as there is only the accelerometer
    float push() const { return _push; }

    void reset() { *this = Down(); }

  private:
    static constexpr float CORRECT = 1.5f;    // 1/s
    static constexpr float LATE    = 0.03f;   // seconds
    float _was[3] = { 0.0f, 0.0f, 0.0f };
    float _push = 0.0f;
    bool  _running = false;

    static float length(float a, float b, float c) { return sqrtf(a * a + b * b + c * c); }
};

// What loose things on the panel feel while it is turned like a steering wheel or like a plate on a table: they are left
// behind, fly outwards and run in curves. Lying flat nothing else moves them, so there they feel all of it. On an upright
// panel gravity is far stronger in reality, so there it is a smaller part.
struct Swirl {
  float midX = 0.0f, midY = 0.0f, left = 0.0f, out = 0.0f, curve = 0.0f, keep = 1.0f;

  // was: the turning in the step before, kept by the caller. turn: rad/s, clockwise. g: gravity along the panel, in g.
  // fastest: rad/s, above that it gets no stronger
  Swirl(float &was, float turn, float g, float dt, float fastest, float width, float height) {
    if (!(turn > -40.0f && turn < 40.0f)) turn = 0.0f;   // broken input
    if (!(was > -40.0f && was < 40.0f))   was  = 0.0f;
    float w = turn > QUIET ? turn - QUIET : turn < -QUIET ? turn + QUIET : 0.0f;
    w *= 1.0f - 0.7f * (g < 1.0f ? g : 1.0f);
    w = w > fastest ? fastest : w < -fastest ? -fastest : w;
    midX = 0.5f * width; midY = 0.5f * height;
    left = w - was; was = w;
    out = w * w * dt; curve = 2.0f * w * dt; keep = 1.0f / sqrtf(1.0f + curve * curve);
  }
  bool any() const { return left != 0.0f || out != 0.0f; }

  void add(float x, float y, float &u, float &v) const {
    const float rx = x - midX, ry = y - midY, a = (u + curve * v) * keep, b = (v - curve * u) * keep;
    u = a + left * ry + out * rx;
    v = b - left * rx + out * ry;
  }

  private:
    static constexpr float QUIET = 0.06f;   // rad/s: noise, and a zero that is a little off
};

}  // namespace tiltmotion
