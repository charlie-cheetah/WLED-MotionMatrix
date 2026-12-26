#pragma once
/*
 * An hourglass for small LED matrices, filled with the sand of sand_core.h.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * The glass stands along the height of the picture. The sand moves freely in both bulbs, but
 * the neck is shut for it: this class hands the grains through one by one, so that all the
 * sand takes exactly the time that is set, whatever the frame rate. It works both ways, the
 * bulb that is higher runs into the other one. Lying on its side or flat, the glass rests.
 * Leaning far, some sand stays on the lower wall, as in a real one.
 *
 * The glass can also turn by itself. The sand is always simulated in the frame of the glass;
 * while it turns, gravity goes round it, and the picture is drawn turned.
 *
 * y grows DOWN, like the screen. The state holds no pointers, WLED copies it with memcpy.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "sand_core.h"

namespace tiltglass {

constexpr uint32_t MAGIC     = 0x474C4153;
constexpr float    MAX_FILL  = 0.3f;    // most grains, as a share of the whole picture
constexpr unsigned MAX_GRAINS = 1600;   // more would not get through a neck in the shortest time
constexpr float    TURN_TIME = 1.6f;    // seconds
constexpr float    REST_TIME = 3.0f;    // from the last grain to the turn, if it turns by itself
constexpr float    NOISE_G   = 0.1f;    // smaller changes of gravity are smoothed, in g
constexpr float    UPRIGHT   = 0.3f;    // pull along the glass that lets the sand run, in g
constexpr float    NECK_SPEED = 45.0f;  // of the grains that come out of the neck, pixels/s
constexpr int      DRIP      = 4;       // pixels between the drops of the thin stream
constexpr int      PLATE     = 2;       // thickness of the wooden ends

struct Params {
  float dt;          // seconds
  float gx, gy;      // pull along the panel, in g
  float jolt;        // strength of a shake in g
  float pull;        // pixels/s^2 for 1 g
  float seconds;     // time for all the sand
  float amount;      // 0..1, how much sand
  float grip;        // 0..1, how steep it piles up
  bool  turnItself;  // when it has run through
  bool  keepLayers;  // the colours keep settling into layers
};

enum Part : uint8_t { AIR, GLASS, WOOD, INSIDE, NECK };

class Glass {
  public:
    struct Header {
      uint32_t magic;
      uint16_t w, h;
      uint32_t lastMs;     // owned by the caller
      float    stepMs;     // owned by the caller
      uint32_t again;      // owned by the caller
      uint32_t lastTime;   // owned by the caller
      float    amount;     // of the sand that is in it
      float    owed;       // grains that should have gone through by now
      float    turning;    // 0 = stands still, up to 1 = turned over
      float    done;       // seconds since the last grain, 0 = still running
      float    flowing;    // seconds for which the last grain is still seen in the neck
      float    holdX, holdY;   // gravity on the panel, without the noise of the sensor
      float    slowX, slowY;   // gravity in the glass, following slowly
      float    drip;       // moves the thin stream that is drawn while grains are rare
      int16_t  dripFrom, dripTo;   // rows of that stream, the same = none
      float    dripSide, dripFall; // how it bends when the glass leans, pixels/s^2
      float    seconds;    // that were set in the last step
      uint16_t above;      // grains that have to go through yet
      uint8_t  over;       // 1 = drawn upside down
      uint8_t  lastColor;  // of the stream
      uint8_t  stands;     // 1 = upright enough to run
      uint8_t  ranDown;    // which way it ran, 1 = from row 0
      uint8_t  leans;      // 1 = so much that the sand has to slide more easily
      uint8_t  lies;       // 1 = nearly flat
      uint8_t  starves;    // frames for which a grain was due and none was near the neck
      uint8_t  drops[128 / DRIP];   // colours of the thin stream, from the neck on
    };

    // Bytes for the state, 0 if the picture is too small for a glass
    static size_t stateSize(unsigned w, unsigned h) {
      if (w < 7 || h < 14 || w > 255 || h > 255) return 0;
      return sizeof(Header) + ((2 * h + 3) & ~3u) + tiltsand::Sand::stateSize(w, h, MAX_FILL);
    }
    static size_t workSize(unsigned w, unsigned h) { return tiltsand::Sand::workSize(w, h, MAX_FILL); }

    Header *hd = nullptr;
    tiltsand::Sand sand;

    // Call on every frame. Returns true if the state was new; the glass is full then.
    bool attach(uint8_t *state, uint8_t *work, unsigned w, unsigned h, uint32_t seed) {
      hd    = reinterpret_cast<Header *>(state);
      spans = state + sizeof(Header);
      const bool fresh = hd->magic != MAGIC || hd->w != w || hd->h != h;
      if (fresh) {
        memset(state, 0, stateSize(w, h));
        hd->magic = MAGIC;
        hd->w = w; hd->h = h;
        hd->amount = -1.0f;
        hd->ranDown = 1;
        blow();
      }
      sand.attach(spans + ((2 * h + 3) & ~3u), work, w, h, MAX_FILL, seed, spans);
      return fresh;
    }

    // All the sand back into the bulb that is up, in the next step
    void refill() { hd->amount = -1.0f; }

    // Turn over now
    void turn() { if (hd->turning <= 0.0f) hd->turning = 0.0001f; }

    void step(const Params &p) {
      float dt = p.dt;
      if (!(dt > 0.0f)) dt = 0.0f;
      if (dt > 0.25f)   dt = 0.25f;
      const float amount = !(p.amount > 0.0f) ? 0.0f : p.amount > 1.0f ? 1.0f : p.amount;
      const float seconds = p.seconds > 1.0f ? p.seconds : 1.0f;
      // another time for a glass that has run through starts it again; a turn is finished first
      const bool  again  = hd->turning <= 0.0f && (fabsf(amount - hd->amount) > 0.002f || (hd->above == 0 && seconds != hd->seconds));
      hd->seconds = seconds;
      if (hd->turning > 0.0f) {
        hd->turning += dt / TURN_TIME;
        if (hd->turning >= 1.0f) { hd->turning = 0.0f; hd->over ^= 1; }
      }
      aim();
      float gx = p.gx, gy = p.gy;
      if (!(gx > -8.0f && gx < 8.0f) || !(gy > -8.0f && gy < 8.0f)) gx = gy = 0.0f;   // broken input
      // noise would keep waking the sand, so small changes only come through slowly
      const float hx = gx - hd->holdX, hy = gy - hd->holdY;
      const float take = hx * hx + hy * hy > NOISE_G * NOISE_G ? 1.0f : dt * 2.0f;
      hd->holdX += hx * take; hd->holdY += hy * take;
      gx = hd->holdX; gy = hd->holdY;
      tiltsand::Params s;
      s.gx = gx * co + gy * si; s.gy = gy * co - gx * si;   // seen from the glass
      s.dt = dt;
      s.pull = p.pull;
      const bool  falls = s.gy >= 0.0f;   // from row 0 to the last one
      // the limits have some play, so that the noise of the sensor does not switch back and forth
      const float g2 = s.gx * s.gx + s.gy * s.gy;
      hd->lies = g2 < (hd->lies ? 0.28f * 0.28f : 0.2f * 0.2f);
      if (hd->lies) s.gx = s.gy = 0.0f;   // the sand would tremble
      hd->leans = fabsf(hd->slowX) > (hd->leans ? 0.13f : 0.2f) * fabsf(hd->slowY);
      s.grip = hd->leans ? 0.0f : 0.42f * p.grip;    // steeper sand would stay on the slope to the neck
      // the last grains on the wall have to come down too: another grip also wakes the tired ones.
      // Not for ever: what is left on a glass that leans far would tremble
      if (hd->starves > 2 && hd->starves < 70) s.grip = hd->starves & 8 ? 0.0f : 0.01f;
      s.jolt = p.jolt;
      s.sortColors = p.keepLayers;
      // lying there is no up: then it is where it was when the glass last stood
      if (again) { fill(amount, fabsf(s.gy) > 0.1f ? falls : hd->ranDown); hd->slowX = s.gx; hd->slowY = s.gy; }
      if (p.keepLayers) sand.hd->mixed = 1.0f;
      sand.step(s);
      // sand slides one grain deep, which takes long after a turn: go faster until it lies
      const float ex = s.gx - hd->slowX, ey = s.gy - hd->slowY;
      if (ex * ex + ey * ey > 0.1f) { s.jolt = 0.0f; sand.step(s); sand.step(s); }
      hd->slowX += ex * dt * 1.2f; hd->slowY += ey * dt * 1.2f;

      const int h = hd->h;
      hd->dripFrom = hd->dripTo = 0;
      if (hd->flowing > 0.0f) hd->flowing -= dt;
      const float ease = hd->stands ? 0.75f : 1.0f;
      const bool  upright = fabsf(s.gy) > UPRIGHT * ease && fabsf(s.gy) > fabsf(s.gx) * 0.7f * ease && hd->turning <= 0.0f;
      hd->stands = upright;
      // a knock must not cost the grain that is nearly due, in a slow glass that is many seconds
      if (fabsf(hd->slowY) > 0.1f && hd->ranDown != (hd->slowY >= 0.0f)) { hd->ranDown ^= 1; hd->owed = 0.0f; }
      if (!upright) {
        if (hd->owed > 1.0f) hd->owed = 1.0f;
        hd->starves = 0;
        if (hd->done > 0.0f) hd->done += dt;
        return;
      }
      unsigned above = 0;
      for (unsigned i = 0; i < sand.hd->count; i++) if ((int(sand.rowOf(i)) * 2 < h) == falls) above++;
      hd->above = above;
      if (above == 0) {
        hd->done += dt;
        hd->owed = 0.0f;
        if (p.turnItself && hd->done > REST_TIME) { hd->done = 0.0f; turn(); }
        return;
      }
      hd->done = 0.0f;
      const float rate = sand.hd->count / seconds;
      hd->owed += rate * dt;
      const float most = 3.0f + rate;   // a second's worth, if the neck was blocked
      if (hd->owed > most) hd->owed = most;
      while (hd->owed >= 1.0f && pass(falls, hd->owed > 2.5f + 0.1f * rate)) {
        hd->owed -= 1.0f;
        hd->starves = 0;
        hd->flowing = 0.12f;
        if (--above == 0) break;
      }
      hd->above = above;
      if (above && hd->owed >= 1.0f) hd->starves += hd->starves < 250;
      else hd->starves = 0;

      // a thin stream down to the heap while single grains are too rare to look like one
      if (above && rate < 12.0f && hd->owed < 1.0f) {
        const float go = dt * NECK_SPEED * h / 64.0f;
        hd->drip += go < 1.0f ? go : 1.0f;   // the eye would take a longer step for one back up
        if (hd->drip >= DRIP) {   // a new drop, in the colour that is in the neck now
          hd->drip -= DRIP;
          memmove(hd->drops + 1, hd->drops, sizeof(hd->drops) - 1);
          hd->drops[0] = hd->lastColor;
        }
        const int way = falls ? 1 : -1;
        int y = falls ? h - gateRow() : gateRow() - 1;
        hd->dripFrom = y;
        hd->dripSide = s.gx * p.pull;
        hd->dripFall = fabsf(s.gy) * p.pull;
        for (; width(y) > 0; y += way) {
          const int x = dripColumn((y - hd->dripFrom) * way);
          if (x < spans[2 * y] || x >= spans[2 * y + 1]) break;
          const int i = sand.grainAt(x, y);
          if (i >= 0 && sand.resting(i)) break;
        }
        hd->dripTo = y;
      }
    }

    // The thin stream: a drop every few pixels, moving down
    bool dripAt(int x, int y) const {
      if (hd->dripFrom == hd->dripTo) return false;
      const int way = hd->dripTo > hd->dripFrom ? 1 : -1, at = (y - hd->dripFrom) * way;
      if (at < 0 || at >= (hd->dripTo - hd->dripFrom) * way) return false;
      return (at - int(hd->drip) + DRIP * hd->h) % DRIP == 0 && x == dripColumn(at);
    }

    // Colour of the drop in a row, only where dripAt() is true
    uint8_t dripColor(int y) const {
      const int at = y > hd->dripFrom ? y - hd->dripFrom : hd->dripFrom - y;
      return hd->drops[at / DRIP % int(sizeof(hd->drops))];
    }

    // ---- what the picture is made of ----

    // Pixel of the glass that is seen at a pixel of the picture; false = outside
    bool look(int x, int y, int &gx, int &gy) const {
      if (si == 0.0f) {   // nearly always
        gx = co > 0.0f ? x : hd->w - 1 - x;
        gy = co > 0.0f ? y : hd->h - 1 - y;
        return true;
      }
      const float fx = x + 0.5f - hd->w * 0.5f, fy = y + 0.5f - hd->h * 0.5f;
      gx = int(floorf(fx * co + fy * si + hd->w * 0.5f));
      gy = int(floorf(fy * co - fx * si + hd->h * 0.5f));
      return gx >= 0 && gy >= 0 && gx < int(hd->w) && gy < int(hd->h);
    }

    // What the glass has at one of its pixels
    Part partAt(int x, int y) const {
      const int h = hd->h, from = spans[2 * y], to = spans[2 * y + 1];
      if (y < PLATE || y >= h - PLATE) return x >= plateFrom && x < int(hd->w) - plateFrom ? WOOD : AIR;
      if (from == to) {   // the gate in the neck
        const int neck = spans[2 * (gateRow() - 1)];
        return x >= neck && x < int(hd->w) - neck ? NECK : x == neck - 1 || x == int(hd->w) - neck ? GLASS : AIR;
      }
      if (x >= from && x < to) return INSIDE;
      // one pixel of glass, thicker where the wall is flat and at the corners. Otherwise it
      // would have holes while it turns
      if (x == from - 1 || x == to) return GLASS;
      for (int k = -1; k <= 1; k += 2) {
        const int f = spans[2 * (y + k)], t = spans[2 * (y + k) + 1];
        if (f != t && x >= f - 1 && x <= t) return GLASS;
      }
      return AIR;
    }

    // Share of the sand that has to go through yet, 0..1
    float left() const { return sand.hd->count ? float(hd->above) / sand.hd->count : 0.0f; }

  private:
    uint8_t *spans = nullptr;   // free pixels of each row: the first, and the one after the last
    int   plateFrom = 0;
    float co = 1.0f, si = 0.0f; // the turn of the glass

    int width(int y) const { return spans[2 * y + 1] - spans[2 * y]; }
    int gateRow() const { return (hd->h - 1) / 2; }

    // Where a falling grain is so many rows below the neck: aside, if the glass leans
    int dripColumn(int rows) const {
      const float a = hd->dripFall;
      if (fabsf(hd->dripSide) < 0.02f * a || a < 1.0f) return hd->w / 2;
      const float t = (sqrtf(NECK_SPEED * NECK_SPEED + 2.0f * a * rows) - NECK_SPEED) / a;
      return int(floorf(hd->w / 2 + 0.5f + 0.5f * hd->dripSide * t * t));
    }

    void aim() {
      if (hd->turning <= 0.0f) { co = hd->over ? -1.0f : 1.0f; si = 0.0f; return; }
      const float t = hd->turning, soft = t * t * (3.0f - 2.0f * t);
      const float a = 3.1415927f * (soft + hd->over);
      co = cosf(a); si = sinf(a);
    }

    // The shape. Both bulbs are the same, and left and right are
    void blow() {
      const int w = hd->w, h = hd->h, gate = (h - 1) / 2;
      const float widest = halfWidth() - 1.5f, neck = (w & 1 ? 1.5f : 1.0f) + int(halfWidth() / 30.0f), len = gate - PLATE;
      for (int y = 0; y < h; y++) {
        const int far = y < h - 1 - y ? gate - y : gate - (h - 1 - y);   // rows from the gate
        float half = 0.0f;
        if (far > 0 && far <= int(len)) {
          const float t = (far - 1) / len;
          const float u = t / 0.8f;
          float s = u < 1.0f ? 0.5f * (u + sinf(u * 1.5707963f)) : 1.0f;
          if (t > 0.85f) s -= (t - 0.85f) * (t - 0.85f) * 8.0f;   // round shoulders at the plate
          half = neck + (widest - neck) * s;
        }
        int from = int(ceilf(w * 0.5f - half - 0.01f));
        if (from < 1) from = 1;
        if (half <= 0.0f) from = w / 2;
        spans[2 * y]     = from;
        spans[2 * y + 1] = half <= 0.0f ? from : w - from;
      }
    }
    float halfWidth() const {
      const float half = hd->w * 0.5f, slim = hd->h * 0.4f;
      return half < slim ? half : slim;
    }

    // All the sand into one bulb, one colour after the other from the neck on
    void fill(float amount, bool fromTop) {
      sand.clear();
      hd->amount = amount;
      hd->owed = hd->done = hd->flowing = 0.0f;
      hd->lastColor = 0;
      memset(hd->drops, 0, sizeof(hd->drops));
      const int h = hd->h, gate = (h - 1) / 2;
      unsigned room = 0;
      for (int y = 0; y < gate; y++) room += width(y);
      unsigned want = unsigned(room * (0.15f + 0.55f * amount)), n = 0;
      if (want > sand.hd->capacity) want = sand.hd->capacity;
      if (want > MAX_GRAINS) want = MAX_GRAINS;
      if (want < 1) want = 1;
      for (int y = gate - 1; y >= 0 && n < want; y--) {
        const int row = fromTop ? y : h - 1 - y;
        // the last row is filled from the middle
        const int from = spans[2 * row], len = width(row), mid = from + len / 2;
        for (int k = 0; k < len && n < want; k++) {
          const int x = k & 1 ? mid - (k + 1) / 2 : mid + k / 2;
          if (sand.add(x, row, uint8_t(n * 255 / want))) n++;
        }
      }
      hd->above = n;
    }

    // Hands one grain through the neck. hurry: the next grain may come from farther away
    bool pass(bool falls, bool hurry) {
      const int h = hd->h, way = falls ? 1 : -1, first = falls ? gateRow() - 1 : h - gateRow();
      const int last = falls ? h - gateRow() : gateRow() - 1;
      // a free pixel under the neck, a little lower when many have to go through
      const int flip = sand.hd->frame & 1;
      int tx = -1, ty = last;
      for (int r = 0; r < (h > 64 ? 5 : 3) && tx < 0; r++) {
        ty = last + way * r;
        const int mid = spans[2 * last], len = width(last);
        for (int k = 0; k < len && tx < 0; k++) {
          const int x = mid + (flip ? len - 1 - k : k);
          if (sand.isFree(x, ty)) tx = x;
        }
      }
      if (tx < 0) return false;
      // the grain closest to the neck. From farther away it would be seen to jump,
      // only the last three are fetched if they hang on the wall, or the end would never come
      const int rows = !hurry ? 3 : hd->above <= 3 && hd->starves > 20 ? h / 2 : h > 64 ? h / 8 : 8;
      for (int r = 0; r < rows; r++) {
        const int y = first - way * r;
        if (y < 0 || y >= h) break;
        const int from = spans[2 * y], n = width(y);
        for (int k = 0; k < n; k++) {
          const int half = (k + 1) / 2, x = from + n / 2 + ((k ^ flip) & 1 ? -half : half);
          if (x < from || x >= from + n) continue;
          const int i = sand.grainAt(x, y);
          if (i < 0) continue;
          hd->lastColor = sand.colorOf(i);
          sand.carry(i, tx, ty, 0.0f, way * NECK_SPEED);
          return true;
        }
      }
      return false;
    }

  public:
    // Call after attach(), before look() and partAt()
    void prepare() {
      aim();
      const int f = int(hd->w * 0.5f - halfWidth());
      plateFrom = f < 0 ? 0 : f;
    }
};

}  // namespace tiltglass
