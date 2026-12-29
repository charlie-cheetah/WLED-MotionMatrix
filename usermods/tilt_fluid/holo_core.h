#pragma once
/*
 * Holographic foil for small LED matrices, as on a sticker or a trading card: rainbow bands that slide over the panel
 * when it is tilted, a white glare that runs ahead of them, and glitter that flashes at certain angles.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * How it works: such foil is a grating of very fine lines. Which colour a place shows depends on how far the direction of
 * the light plus the direction of the eye leans along the grating there. Both change evenly across the panel, because
 * the eye is close: that gives bands. Tilting the panel changes them everywhere by the same amount: the bands slide.
 * Foil with a pattern is cut into facets whose gratings point in different directions, so each facet has bands of its own.
 *
 * How far the bands slide when the panel is moved is in glide_core.h.
 *
 * Phases are whole numbers that wrap around: a colour cycle is 1 << 22, "slide" counts 65536 per cycle, and the direction
 * of a grating has 64 steps. So it can slide on for ever without a jump and without getting less exact.
 *
 * Axes: x right, y DOWN, z into the panel. The head of the state comes from grid_core.h, shared with the games. The state
 * survives between frames and holds no pointers, because WLED copies effect data with memcpy.
 */
#include "grid_core.h"
#include "glide_core.h"

#ifndef HOLO_HOT
  #define HOLO_HOT
#endif

namespace tiltholo {

constexpr uint32_t MAGIC    = 0x484F4C31;
constexpr int      MAX_SIDE = 255;
constexpr int      FACETS   = 64;
constexpr float    EYE      = 0.94f;    // distance of the eye, in short sides of the panel, as in window_core.h
constexpr float    ROLL     = 0.6f;     // how far the light stands to the side: it matters when the panel turns like a steering wheel
constexpr float    DRIFT    = 0.12f;    // bands per second that go by at normal speed when nobody moves the panel

enum Pattern : uint8_t { BANDS, ICE, TILES, RAYS, COSMOS, PATTERNS };

// force: 1 = the bands slide as far as on real foil
struct Params : tiltglide::Motion {
  float bands   = 2.0f;    // rainbows along the short side of the panel
  float glitter = 0.4f;    // 0..1
};

struct Facet {
  int8_t  ax, ay;     // direction of the grating, 64 = 1
  uint8_t hue, light; // where in the rainbow and in the glare it starts, 256 = one cycle
};

struct HoloHeader : tiltgrid::Header, tiltglide::Glide {
  uint32_t seed;              // of the glitter
  Facet    facet[FACETS];
};

class Holo : public tiltgrid::Grid<HoloHeader> {
  public:
    typedef HoloHeader Header;

    // Bytes for a panel, 0 if it is too small or too large
    static size_t stateSize(int w, int h) {
      return w >= 4 && h >= 4 && w <= MAX_SIDE && h <= MAX_SIDE ? sizeof(Header) + size_t(w) * h : 0;
    }

    // Call on every frame, only if stateSize() is not 0. Returns true if the foil is new
    bool attach(uint8_t *state, int w, int h, int pattern, float, uint32_t seed) {
      if (pattern < 0 || pattern >= PATTERNS) pattern = BANDS;
      const bool fresh = claim(state, MAGIC, w, h, pattern, 0, seed);
      map  = state + sizeof(Header);
      unit = w < h ? w : h;
      if (fresh) { hd->turn = -0.8f; cut(); }
      return fresh;
    }

    // Another piece of the same foil
    void again(float) { cut(); }

    void autopilot(Params &p) const { p.demo = true; }

    HOLO_HOT void step(const Params &p) {
      const float dt = frame(p.dt), real = frame(p.speed > 0.01f ? dt / p.speed : dt);
      const float bands = within(p.bands, 0.1f, 20.0f), force = within(p.force, 0.0f, 10.0f);
      float byX, byY;
      hd->glide(p, dt, real, 2.0f * EYE * bands * force, DRIFT * within(p.drift, 0.0f, 10.0f), byX, byY);
      prepare(bands, force, within(p.glitter, 0.0f, 1.0f));
    }

    // The colour of a pixel, as 0xRRGGBB. Before the first one of every frame call step().
    // lut: 256 colours of one band, its end next to its start
    HOLO_HOT uint32_t pixel(int x, int y, const uint32_t *lut) const {
      const uint8_t m = map[y * hd->w + x];
      const Now &f = now[m & (FACETS - 1)];
      uint32_t hue = f.hue + uint32_t(x) * f.hueX + uint32_t(y) * f.hueY;
      if (bend) { const int q = (x - y) * bendStep + bendAt; hue += uint32_t((q * q) >> 6) * bend; }   // seen from close by, long bands are bent
      const unsigned l = (f.light + uint32_t(x + y) * lightStep) >> 14 & 255;
      unsigned gain = shine[l], white = glare[l];
      if (m & RIM) { gain = gain * 5 >> 3; white += 26; }   // where two facets meet
      if (m & DEEP) gain = gain * 5 >> 3;

      // every few pixels a grain of glitter: it flashes only while light and eye are right for it
      uint32_t g = (uint32_t(x) * 73856093u) ^ (uint32_t(y) * 19349663u) ^ hd->seed;
      g = (g ^ g >> 15) * 2246822519u; g ^= g >> 13;
      if ((g >> 24) < grains) {
        const unsigned at = (spark[g & 15] + (g >> 4 << 14)) >> 14 & 255;
        if (at < 44) { const unsigned s = (at < 22 ? at : 44 - at) * 11; if (s > white) white = s; }
      }
      const uint32_t c = lut[hue >> 14 & 255];
      return channel(c >> 16 & 255, gain, white) << 16 | channel(c >> 8 & 255, gain, white) << 8 | channel(c & 255, gain, white);
    }

    // Turns the 256 colours of a palette into those of a band: once through the palette, and between two rainbows the bare
    // silver of the foil shows
    static void silver(uint32_t *lut) {
      uint32_t from[256];
      memcpy(from, lut, sizeof(from));
      for (int i = 0; i < 256; i++) {
        const int near = i < 128 ? i : 255 - i;   // from the end of the band
        const int at = (i - GAP / 2) * 255 / (255 - GAP);
        lut[i] = from[at < 0 ? 0 : at > 255 ? 255 : at];
        if (near >= GAP) continue;
        const float k = 0.5f + 0.5f * cosf(near * (PI2 * 0.5f / GAP));
        uint32_t c = 0;
        for (int n = 16; n >= 0; n -= 8) {
          const float a = lut[i] >> n & 255, b = SILVER >> n & 255;
          c |= uint32_t(a + (b - a) * k) << n;
        }
        lut[i] = c;
      }
    }

  private:
    static constexpr float    PI2 = tiltglide::PI2;
    static constexpr uint8_t  RIM = 0x80, DEEP = 0x40;   // in the map, next to the number of the facet
    static constexpr int      GAP = 36;   // how much of a band, at each end, blends into silver
    static constexpr uint32_t SILVER = 0x3C4454;

    struct Now { uint32_t hue, hueX, hueY, light; };   // of a facet in this frame: the phase at pixel 0, and its change per pixel

    uint8_t *map = nullptr;
    float    unit = 64.0f;
    Now      now[FACETS];
    uint32_t lightStep = 0, bend = 0, spark[16];
    int      bendAt = 0, bendStep = 0;
    unsigned grains = 0;
    uint8_t  shine[256], glare[256];

    static float within(float a, float lo, float hi) { return tiltglide::within(a, lo, hi); }
    static uint32_t channel(unsigned c, unsigned gain, unsigned white) { c = c * gain >> 8; if (white > 255) white = 255; return c + ((255 - c) * white >> 8); }

    // Everything that is the same for a whole facet or frame
    void prepare(float bands, float force, float glitter) {
      uint32_t x, y;
      hd->now(ROLL * bands * force, x, y);
      const int32_t perPixel = int32_t(bands * 65536.0f / unit);
      const float   midX = 0.5f * (hd->w - 1), midY = 0.5f * (hd->h - 1);
      // the glare is wider than the panel, so it runs across it faster than the bands
      const int32_t perLight = int32_t(0.36f * 64.0f * 65536.0f / unit);
      const uint32_t light = x * 26u + y * 26u + uint32_t(int32_t(perLight * (midX + midY)));
      lightStep = uint32_t(-perLight);
      for (int i = 0; i < FACETS; i++) {
        const Facet &f = hd->facet[i];
        const int32_t stepX = -perPixel * f.ax, stepY = -perPixel * f.ay;
        now[i].hueX  = uint32_t(stepX);
        now[i].hueY  = uint32_t(stepY);
        now[i].hue   = x * uint32_t(int32_t(f.ax)) + y * uint32_t(int32_t(f.ay)) + (uint32_t(f.hue) << 14) - uint32_t(int32_t(stepX * midX + stepY * midY));
        now[i].light = light + (uint32_t(f.light) << 14);
      }
      const bool plain = hd->nx == BANDS;
      bend     = plain ? uint32_t(bands * 4.0f) : 0;   // the middle of a side is a tenth of a panel behind
      bendStep = int(45.0f * 64.0f / (hd->w > hd->h ? hd->w : hd->h));   // by the long side, or the square gets too large
      bendAt   = int(bendStep * (midY - midX));
      grains = unsigned(glitter * 72.0f + 0.5f);
      // grains react more to a tilt than the bands do
      for (int i = 0; i < 16; i++) {
        const float a = i * (PI2 / 16.0f);
        spark[i] = x * uint32_t(int32_t(lrintf(160.0f * cosf(a)))) + y * uint32_t(int32_t(lrintf(160.0f * sinf(a))));
      }
      const float least = plain ? 0.65f : 0.45f;
      for (int i = 0; i < 128; i++) {
        const float c = 0.5f + 0.5f * cosf(i * (PI2 / 256.0f)), c2 = c * c, c8 = c2 * c2 * c2 * c2;
        shine[i] = shine[255 - i] = uint8_t(255.0f * (least + (1.0f - least) * c));
        glare[i] = glare[255 - i] = uint8_t(150.0f * c8 * c8);
      }
    }

    float chance() { return (bits() >> 8 & 0xFFFF) * (1.0f / 65536.0f); }

    void aim(Facet &f, float angle, float hue, float light) {
      f.ax = int8_t(lrintf(64.0f * cosf(angle))); f.ay = int8_t(lrintf(64.0f * sinf(angle)));
      f.hue = uint8_t(int(hue * 256.0f)); f.light = uint8_t(int(light * 256.0f));
    }

    // Cuts a new piece of foil: which facet every pixel belongs to, and where the facets point
    void cut() {
      const int w = hd->w, h = hd->h;
      hd->seed = bits();
      for (Facet &f : hd->facet) { const float a = chance() * PI2, b = chance(); aim(f, a, b, chance()); }
      switch (hd->nx) {
        case ICE:    cutIce(w, h); break;
        case TILES: {
          const int size = unit >= 16.0f ? int(unit / 8.0f) : 2;
          const uint32_t salt = bits();
          for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            uint32_t n = (uint32_t(x / size) * 73856093u) ^ (uint32_t(y / size) * 19349663u) ^ salt;
            n = (n ^ n >> 15) * 2246822519u;
            map[y * w + x] = n >> 20 & (FACETS - 1);
          }
          break;
        }
        case RAYS: {
          constexpr int COUNT = 32;
          for (int i = 0; i < COUNT; i++) aim(hd->facet[i], (i + 0.5f) * (PI2 / COUNT), (i & 1) * 0.16f, (i & 1) * 0.45f + 0.2f * chance());
          for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const float a = atan2f(y - 0.5f * (h - 1), x - 0.5f * (w - 1)) * (COUNT / PI2);
            map[y * w + x] = (int(floorf(a)) + COUNT) % COUNT;
          }
          break;
        }
        case COSMOS: cutCosmos(w, h); break;
        default:
          aim(hd->facet[0], 0.62f, 0.0f, 0.0f);
          memset(map, 0, size_t(w) * h);
      }
    }

    // Splinters: every pixel belongs to the nearest of some points
    void cutIce(int w, int h) {
      int nx = 1, ny = 1;
      for (float cell = unit / 5.5f; ; cell *= 1.06f) {
        nx = int(ceilf(w / cell)); ny = int(ceilf(h / cell));
        if (nx * ny <= FACETS) break;
      }
      float px[FACETS], py[FACETS];
      for (int i = 0; i < nx * ny; i++) {
        px[i] = (i % nx + chance()) * w / nx;
        py[i] = (i / nx + chance()) * h / ny;
      }
      for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int best = 0; float least = 1e9f;
        for (int i = 0; i < nx * ny; i++) {
          const float dx = x + 0.5f - px[i], dy = y + 0.5f - py[i], d = dx * dx + dy * dy;
          if (d < least) { least = d; best = i; }
        }
        map[y * w + x] = best;
      }
      if (unit < 24.0f) return;   // no room for edges
      for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint8_t &m = map[y * w + x];
        const uint8_t me = m & (FACETS - 1);
        if ((x + 1 < w && (map[y * w + x + 1] & (FACETS - 1)) != me) || (y + 1 < h && (map[(y + 1) * w + x] & (FACETS - 1)) != me)) m |= RIM;
      }
    }

    // Bubbles of all sizes on a darker ground
    void cutCosmos(int w, int h) {
      aim(hd->facet[0], 0.62f, 0.0f, 0.0f);
      memset(map, DEEP, size_t(w) * h);
      float bx[FACETS], by[FACETS], br[FACETS];
      int n = 1;
      for (int tries = 0; tries < 400 && n < FACETS; tries++) {
        const float s = chance(), r = unit * (0.022f + 0.10f * s * s) * (1.0f - 0.5f * tries / 400.0f) + 0.3f, x = chance() * w, y = chance() * h;
        bool room = true;
        for (int i = 1; i < n && room; i++) { const float dx = x - bx[i], dy = y - by[i], d = r + br[i] + 1.0f; room = dx * dx + dy * dy > d * d; }
        if (!room) continue;
        bx[n] = x; by[n] = y; br[n] = r;
        for (int v = int(y - r) - 1; v <= int(y + r) + 1; v++) for (int u = int(x - r) - 1; u <= int(x + r) + 1; u++) {
          if (u < 0 || v < 0 || u >= w || v >= h) continue;
          const float dx = u + 0.5f - x, dy = v + 0.5f - y;
          if (dx * dx + dy * dy <= r * r) map[v * w + u] = n;
        }
        n++;
      }
    }
};

}  // namespace tiltholo
