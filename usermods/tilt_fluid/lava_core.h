#pragma once
/*
 * A lava lamp for small LED matrices.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * Every blob of wax has a temperature. It is heated while it lies at the bottom and cooled
 * while it is at the top, and hot wax rises, cold wax sinks. One that is stuck on its way, for
 * example under others, takes up or gives off heat there, so nothing ever stands still. The picture is a sum of soft
 * round fields (metaballs): where the sum is above EDGE there is wax, so blobs that come close
 * flow into each other. A pool of wax always stays on the heater.
 *
 * "Down" follows gravity. y grows DOWN, like the screen. The state survives between frames and
 * holds no pointers, because WLED copies effect data with memcpy.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

#ifndef LAVA_HOT
#define LAVA_HOT
#endif

namespace tiltlava {

constexpr uint32_t MAGIC   = 0x4C415641;
constexpr unsigned MAX_BLOBS = 16;
constexpr float    STILL_G = 0.15f;    // with less pull along the panel (lying flat) the lamp keeps its last direction
constexpr float    EDGE    = 0.35f;    // field strength at the surface of the wax
constexpr float    REACH   = 1.565f;   // where the field of a blob ends, in radii of the visible blob: 1 / sqrt(1 - sqrt(EDGE))
constexpr float    HEAT_ZONE = 0.22f;  // share of the height that heats, and the same at the top that cools
constexpr float    MOST_WAX  = 0.45f;  // share of the panel that the blobs may take

struct Params {
  float    dt;       // seconds
  float    gx, gy;   // pull along the panel, in g
  float    jolt;     // strength of a shake in g, 0 = none
  unsigned blobs;    // 1..MAX_BLOBS
  float    size;     // radius of a middle-sized blob, as a share of the shorter side
};

class Lava {
  public:
    struct Blob {
      float x, y, u, v;   // pixels, pixels per second
      float heat;         // 0 = cold, 1 = hot
      float rate;         // how fast it takes heat up and gives it off, new on every visit
      float scale;        // its own size, around 1
      float grown;        // 0..1, blobs appear and vanish slowly
      float phase;        // of its wandering
      float warming;      // 1 = on its way to hot, 0 = to cold
      float su, sv;       // speed as drawn: follows with a delay, or its shape would snap when it touches the glass
    };
    struct Header {
      uint32_t magic;
      uint16_t w, h;
      uint32_t rng;
      uint32_t lastMs;    // owned by the caller
      float    stepMs;    // owned by the caller
      float    down;      // angle of gravity, 0 = right, pi/2 = down
      float    clock;
      float    radius;    // of a middle-sized blob, pixels
    };

    static size_t stateSize(unsigned w) { return sizeof(Header) + MAX_BLOBS * sizeof(Blob) + 2 * w * sizeof(float); }

    Header *hd = nullptr;
    Blob   *blob = nullptr;
    // one line of the picture, filled by row()
    float  *field = nullptr, *heat = nullptr;

    // Call on every frame. Returns true if the state was new and has been set up.
    bool attach(uint8_t *state, unsigned w, unsigned h, uint32_t seed) {
      hd    = reinterpret_cast<Header *>(state);
      blob  = reinterpret_cast<Blob *>(state + sizeof(Header));
      field = reinterpret_cast<float *>(state + sizeof(Header) + MAX_BLOBS * sizeof(Blob));
      heat  = field + w;
      const bool fresh = hd->magic != MAGIC || hd->w != w || hd->h != h;
      if (fresh) {
        memset(state, 0, stateSize(w));
        hd->magic = MAGIC;
        hd->w = w; hd->h = h;
        hd->rng  = seed | 1;
        hd->down = 1.5707963f;
        hd->radius = 1.0f;
        // the lamp starts warm: wax at every height, on its way up or down
        for (unsigned i = 0; i < MAX_BLOBS; i++) {
          Blob &b = blob[i];
          renew(b);
          b.x = rnd() * w;
          b.y = rnd() * h;
          b.warming = rnd() < 0.5f ? 0.0f : 1.0f;
          b.heat = 0.15f + 0.7f * b.warming;
        }
      }
      aim();
      return fresh;
    }

    LAVA_HOT void step(const Params &p) {
      float dt = p.dt;
      if (!(dt > 0.0005f)) dt = 0.0005f;
      if (dt > 0.08f)      dt = 0.08f;
      hd->clock += dt;
      // 20 pi = whole periods of all the waves below (their factors are multiples of 0.1). Kept short,
      // because sinf is over 10 times slower on the ESP32 above 201. Never back below 1, see the new blobs
      if (hd->clock > 64.831853f) hd->clock -= 62.831853f;

      float gx = p.gx, gy = p.gy;
      if (!(gx > -8.0f && gx < 8.0f) || !(gy > -8.0f && gy < 8.0f)) gx = gy = 0.0f;   // broken input
      if (gx * gx + gy * gy > STILL_G * STILL_G) {
        // the thick liquid follows a turn of the panel with a delay
        float turn = straight(atan2f(gy, gx)) - hd->down;
        if (turn > 3.1415927f) turn -= 6.2831853f; else if (turn < -3.1415927f) turn += 6.2831853f;
        turn *= 3.0f;
        hd->down += (turn > 4.0f ? 4.0f : turn < -4.0f ? -4.0f : turn) * dt;
        if (hd->down > 3.1415927f) hd->down -= 6.2831853f; else if (hd->down < -3.1415927f) hd->down += 6.2831853f;
        aim();
      }

      const float w = hd->w, h = hd->h, shorter = w < h ? w : h;
      float want = p.size * shorter;
      if (!(want > 0.6f)) want = 0.6f;
      const unsigned count = p.blobs < 1 ? 1 : p.blobs > MAX_BLOBS ? MAX_BLOBS : p.blobs;
      const float fits = sqrtf(MOST_WAX * w * h / (3.1415927f * count));   // the lamp must not fill up
      if (want > fits)            want = fits;
      if (want > shorter * 0.3f)  want = shorter * 0.3f;
      hd->radius += (want - hd->radius) * (dt * 3.0f);

      for (unsigned i = 0; i < MAX_BLOBS; i++) {
        Blob &b = blob[i];
        if (i >= count && b.grown <= 0.0f) continue;
        if (i < count && b.grown <= 0.0f && hd->clock > 1.0f) {   // a new one comes out of the pool
          renew(b);
          const float side = (rnd() - 0.5f) * across;
          b.x = w * 0.5f + dx * tall * 0.5f - dy * side;
          b.y = h * 0.5f + dy * tall * 0.5f + dx * side;
          b.u = b.v = b.su = b.sv = 0.0f;
          b.heat = 0.3f;
          b.warming = 1.0f;
        }
        b.grown += i < count ? dt * 0.7f : -dt * 0.7f;
        if (b.grown > 1.0f) b.grown = 1.0f;
        if (b.grown < 0.0f) b.grown = 0.0f;

        // heater and cooler; a blob that turns around gets a new pace, so they never march in step
        const float up = heightAt(b.x, b.y), rise = -(b.u * dx + b.v * dy);
        const bool low = up < HEAT_ZONE, high = up > 1.0f - HEAT_ZONE;
        if (low || high || fabsf(rise) < 0.03f * tall) {
          const bool warm = low || (!high && (b.warming > 0.5f ? b.heat < 0.9f : b.heat < 0.1f));   // stuck: first to the end, then back
          if (warm != (b.warming > 0.5f)) { b.warming = warm; b.rate = pace(); }
          b.heat += (b.warming - b.heat) * b.rate * dt;
        }

        float lift = (b.heat - 0.5f) * 3.0f;
        lift = lift > 1.0f ? 1.0f : lift < -1.0f ? -1.0f : lift;
        const float force = 0.22f * tall * lift;
        float sway = 0.05f * across * sinf(hd->clock * 0.4f + b.phase) + 0.03f * across * sinf(hd->clock * 0.9f + 2.0f * b.phase);
        // a few blobs have no neighbours to push them about: each new pace also stands for a place across the lamp
        if (count < 4) sway += 0.12f * ((b.rate - 0.31f) * 3.3f * across - (dx * (b.y - h * 0.5f) - dy * (b.x - w * 0.5f)));
        float ax = -dx * force - dy * sway, ay = -dy * force + dx * sway;

        // neighbours make room, mostly sideways, so that they slide past each other
        const float r = radiusOf(b);
        for (unsigned j = 0; j < MAX_BLOBS; j++) {
          if (j == i || blob[j].grown <= 0.0f) continue;
          const float ox = b.x - blob[j].x, oy = b.y - blob[j].y, near = 1.3f * (r + radiusOf(blob[j]));
          const float d = ox * ox + oy * oy;
          if (d >= near * near) continue;
          const float side = -dy * ox + dx * oy;   // across gravity
          const float push = 0.16f * tall * (1.0f - d / (near * near)) * (side > 0.0f || (side == 0.0f && i > j) ? 1.0f : -1.0f);
          ax -= dy * push; ay += dx * push;
        }
        if (p.jolt > 0.0f) {
          const float kick = 1.2f * tall * (p.jolt < 2.0f ? p.jolt : 2.0f);
          b.u += (rnd() - 0.5f) * kick; b.v += (rnd() - 0.5f) * kick;
        }
        const float keep = 1.0f - 1.4f * dt;
        b.u = (b.u + ax * dt) * keep; b.v = (b.v + ay * dt) * keep;
        const float s = sqrtf(b.u * b.u + b.v * b.v), most = 0.8f * tall;
        if (s > most) { b.u *= most / s; b.v *= most / s; }
        b.x += b.u * dt; b.y += b.v * dt;

        // a blob can press itself halfway into the glass
        const float in = 0.5f * r;
        wall(b.x, b.u, in, w);
        wall(b.y, b.v, in, h);
        b.su += (b.u - b.su) * (dt * 5.0f); b.sv += (b.v - b.sv) * (dt * 5.0f);
      }
    }

    // Sums the fields along one line of pixels into field[], and field times heat into heat[]
    LAVA_HOT void row(unsigned y) {
      const int w = hd->w;
      // the pool on the heater, with slow waves
      const float py = y + 0.5f - hd->h * 0.5f, deep = 1.0f / (1.25f * hd->radius);
      for (int x = 0; x < w; x++) {
        const float px = x + 0.5f - w * 0.5f;
        const float above = tall * 0.5f - (px * dx + py * dy);
        float f = 0.0f;
        if (above * deep < 1.25f) {
          const float side = (-px * dy + py * dx) / hd->radius;
          const float q = 1.0f - above * deep / (1.0f + 0.12f * sinf(side * 0.5f + hd->clock * 0.7f) + 0.12f * sinf(side * 0.23f - hd->clock * 0.4f));
          if (q > 0.0f) f = q * q;
        }
        field[x] = f;
        heat[x]  = f * 0.8f;
      }
      for (const Blob *b = blob; b < blob + MAX_BLOBS; b++) {
        const float r = radiusOf(*b) * REACH;
        if (b->grown <= 0.0f || r < 0.1f) continue;
        // a moving blob is drawn out along its way, its area stays the same
        const float s = sqrtf(b->su * b->su + b->sv * b->sv);
        float longer = 1.0f + 1.6f * s / tall;
        if (longer > 1.35f) longer = 1.35f;
        const float reach = r * longer, oy = y + 0.5f - b->y;
        if (oy > reach || oy < -reach) continue;
        const float cx = s > 0.01f ? b->su / s : 1.0f, cy = s > 0.01f ? b->sv / s : 0.0f;
        const float along = 1.0f / (reach * reach), beside = longer * longer / (r * r);
        const float A = cx * cx * along + cy * cy * beside, B = 2.0f * cx * cy * (along - beside) * oy, C = (cy * cy * along + cx * cx * beside) * oy * oy;
        int from = int(b->x - reach), to = int(b->x + reach) + 1;
        if (from < 0) from = 0;
        if (to > w)   to = w;
        const float hot = b->heat, much = b->grown;   // fades in, the middle of a tiny blob would pop up at full strength
        for (int x = from; x < to; x++) {
          const float ox = x + 0.5f - b->x, q = 1.0f - ((A * ox + B) * ox + C);
          if (q <= 0.0f) continue;
          const float f = q * q * much;
          field[x] += f;
          heat[x]  += f * hot;
        }
      }
    }

    // 0 at the bottom of the lamp, 1 at the top
    float heightAt(float x, float y) const { return 0.5f - ((x - hd->w * 0.5f) * dx + (y - hd->h * 0.5f) * dy) / tall; }
    float radiusOf(const Blob &b) const { return hd->radius * b.scale * b.grown * (2.0f - b.grown) * (1.0f + 0.06f * sinf(hd->clock * 1.1f + b.phase)); }

  private:
    float dx = 0.0f, dy = 1.0f;         // down
    float tall = 1.0f, across = 1.0f;   // size of the panel along gravity and across it

    float rnd() {
      uint32_t r = hd->rng;
      r ^= r << 13; r ^= r >> 17; r ^= r << 5;
      hd->rng = r;
      return (r >> 8) * (1.0f / 16777216.0f);
    }
    float pace() { return 0.16f + 0.3f * rnd(); }

    void renew(Blob &b) {
      b.rate  = pace();
      b.scale = 0.7f + 0.6f * rnd();
      b.phase = 6.2831853f * rnd();
    }

    void aim() {
      dx = cosf(hd->down); dy = sinf(hd->down);
      tall   = fabsf(dx) * hd->w + fabsf(dy) * hd->h;
      across = fabsf(dy) * hd->w + fabsf(dx) * hd->h;
    }

    // A panel that stands a few degrees crooked counts as straight, or the pool would lie in one corner:
    // off by up to 10 degrees = 0, from 20 degrees on the real angle, a ramp in between
    static float straight(float a) {
      const float side = 1.5707963f * roundf(a / 1.5707963f), off = a - side, o = fabsf(off);
      if (o >= 0.35f) return a;
      return o <= 0.175f ? side : side + (off > 0.0f ? 2.0f : -2.0f) * (o - 0.175f);
    }

    static void wall(float &at, float &speed, float in, float size) {
      if (in > size * 0.5f) in = size * 0.5f;
      if (at < in)             { at = in;        if (speed < 0.0f) speed *= -0.2f; }
      else if (at > size - in) { at = size - in; if (speed > 0.0f) speed *= -0.2f; }
      else if (!(at >= in))    { at = size * 0.5f; speed = 0.0f; }   // damaged data
    }
};

}  // namespace tiltlava
