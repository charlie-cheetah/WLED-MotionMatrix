#pragma once
// Stand-in for WLED, only for particles_test.cpp: just enough for the 2D particle system
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <new>
#define WLED_DISABLE_PARTICLESYSTEM1D
#define WLED_O2_ATTR
#define PROGMEM
using std::min; using std::max; using std::abs; using std::swap;
inline int min(int a, unsigned b) { return a < int(b) ? a : int(b); }
typedef uint8_t byte;
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : (v) > (hi) ? (hi) : (v))
inline long map(long x, long a, long b, long c, long d) { return (x - a) * (d - c) / (b - a) + c; }

struct CRGBW {
  union { uint32_t color32; struct { uint8_t b, g, r, w; }; };
  CRGBW(uint32_t c = 0) : color32(c) {}
  operator uint32_t() const { return color32; }
};
struct CHSV32 { uint16_t h; uint8_t s, v; CHSV32() : h(0), s(0), v(0) {} CHSV32(uint16_t a, uint8_t b, uint8_t c) : h(a), s(b), v(c) {} CHSV32(CRGBW c) : CHSV32() {} operator CRGBW() const { return CRGBW(0xFFFFFF); } };
typedef CHSV32 CHSV;
inline uint32_t color_fade(uint32_t c, uint8_t f, bool = false) { uint32_t r = 0; for (int s = 0; s < 32; s += 8) r |= (((c >> s & 255) * (f + 1)) >> 8) << s; return r; }
inline uint32_t fast_color_scale(uint32_t c, uint8_t f) { return color_fade(c, f); }
enum TBlendType { NOBLEND, LINEARBLEND, LINEARBLEND_NOWRAP };
inline uint32_t ColorFromPalette(int, uint8_t h, uint8_t v, TBlendType) {
  auto part = [&](int o) { int d = abs(int(uint8_t(h + o)) - 128); return uint32_t(constrain(d * 3 - 100, 0, 255) * v / 255); };
  return part(0) << 16 | part(85) << 8 | part(170);
}
inline void hsv2rgb(const CHSV32 &, CRGBW &) {}
inline void rgb2hsv(CRGBW, CHSV32 &) {}
inline void hsv2rgb_spectrum(const CHSV32 &, CRGBW &) {}
constexpr bool gammaCorrectCol = false;
inline uint8_t gamma8(uint8_t v) { return v; }
inline uint8_t gamma8inv(uint8_t v) { return v; }

extern uint32_t rng, nowMs;
inline uint32_t hw_random() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
inline uint32_t hw_random(uint32_t n) { return uint64_t(hw_random()) * n >> 32; }
inline uint16_t hw_random16() { return hw_random() >> 16; }
inline uint16_t hw_random16(uint32_t n) { return (hw_random16() * n) >> 16; }
inline int16_t  hw_random16(int32_t a, int32_t b) { return a + hw_random16(uint32_t(b - a)); }
inline uint8_t  hw_random8() { return hw_random() >> 24; }
inline uint8_t  hw_random8(uint32_t n) { return (hw_random8() * n) >> 8; }
inline uint32_t millis() { return nowMs; }
inline uint32_t sqrt32_bw(uint32_t x) { return uint32_t(std::sqrt(double(x))); }
inline int16_t cos16_t(uint16_t a) { return int16_t(32767 * std::cos(a * 2 * M_PI / 65536)); }
inline int16_t sin16_t(uint16_t a) { return int16_t(32767 * std::sin(a * 2 * M_PI / 65536)); }
inline uint8_t perlin8(uint16_t x) { return uint8_t(127 + 90 * std::sin(x * 0.02) * std::cos(x * 0.0131)); }
inline int8_t  tristate_square8(uint8_t x, uint8_t p, uint8_t) { return x < p ? 127 : x < 128 ? 0 : x < 128 + p ? -127 : 0; }

struct Segment {
  uint8_t speed = 100, intensity = 220, custom1 = 70, custom2 = 180, custom3 = 31;
  bool check1 = false, check2 = false, check3 = true, reverse = false, reverse_y = false, transpose = false;
  uint32_t call = 0, step = 0;
  uint16_t aux0 = 0, aux1 = 0;
  int w = 64, h = 64;
  uint8_t *data = nullptr;
  std::vector<uint32_t> pixels;
  bool allocateData(size_t n) { free(data); data = (uint8_t *)calloc(1, n); return data; }
  void deallocateData() { free(data); data = nullptr; }
  uint32_t *getPixels() { pixels.resize(w * h); return pixels.data(); }
  int vWidth() const { return w; } int vHeight() const { return h; }
  int virtualWidth() const { return w; } int virtualHeight() const { return h; }
  void blur2D(uint8_t, uint8_t, bool) {}
  void fill(uint32_t) {}
};
extern Segment seg;
#define SEGMENT seg
#define SEGENV seg
#define SEGPALETTE 0
#define SEGCOLOR(x) 0u
#define FX_FALLBACK_STATIC { failed = true; return; }
extern bool failed;
struct Strip { bool isMatrix = true; uint32_t &now = nowMs; };
extern Strip strip;
extern int errorFlag;
#define ERR_NOT_IMPL 1
#define USERMOD_ID_TILT_FLUID 59
struct um_data_t { void **u_data; };
struct UsermodManager { static bool getUMData(um_data_t **, uint8_t); };
