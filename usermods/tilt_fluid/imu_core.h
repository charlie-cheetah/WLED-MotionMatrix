#pragma once
/*
 * A spirit level and a test screen for the motion sensor: all six readings as numbers and as bars, the way the panel is
 * tilted as a bubble and in degrees.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * Directions as in motion_core.h: x to the right, y down, z into the panel, away from the viewer.
 */
#include <stdint.h>
#include <math.h>

namespace tiltimu {

struct Reading {
  float v[6] = {};                        // what is shown: accelerometer x, y, z in g, gyroscope x, y, z in degrees per second
  float down[3] = { 0.0f, 1.0f, 0.0f };   // which way is down, always in the directions of the picture
  bool  there  = false;                   // the sensor answers
  bool  zeroed = false;                   // the gyroscope knows its zero; without it the rates are shown in another colour
};

struct Params {
  float    accRange = 2.0f, gyroRange = 250.0f;   // what fills a bar
  uint32_t refresh = 200;                         // ms between two numbers
};

class Imu {
  public:
    struct State {
      uint32_t magic;
      uint32_t numbersAt, lastMs, peakAt[6];
      float    live[6], sum[6], number[6], peak[6];
      float    dir[3], dirSum[3];
      float    angle[3];    // degrees: the main one, and two more (see angles())
      uint16_t count;
      bool     flat, there, zeroed;
    };

    State &s;
    explicit Imu(State &state) : s(state) {}

    // Returns true if the state was not from this effect and has been made anew
    bool attach(bool restart) {
      if (!restart && s.magic == MAGIC) return false;
      s = State();
      s.magic = MAGIC;
      s.dir[1] = 1.0f;
      return true;
    }

    void feed(const Reading &r, const Params &p, uint32_t now) {
      const bool begin = r.there && !s.there;
      s.there  = r.there;
      s.zeroed = r.zeroed;
      if (!r.there) return;
      float dt = (now - s.lastMs) * 0.001f;
      s.lastMs = now;
      if (!(dt < 0.1f)) dt = 0.1f;
      for (int i = 0; i < 6; i++) {
        const float v = usable(r.v[i]);
        s.live[i] = v;
        if (begin) s.sum[i] = 0.0f;
        s.sum[i] += v;
        if (begin || fabsf(v) >= fabsf(s.peak[i]) || now - s.peakAt[i] > PEAK_MS) { s.peak[i] = v; s.peakAt[i] = now; }
      }
      if (begin) { s.count = 0; for (float &d : s.dirSum) d = 0.0f; }
      float d[3];
      const float size = sqrtf(squared(usable(r.down[0])) + squared(usable(r.down[1])) + squared(usable(r.down[2])));
      if (size > 0.1f) {   // in free fall there is no down
        const float k = begin ? 1.0f : dt / (dt + 0.08f);
        for (int i = 0; i < 3; i++) {
          d[i] = usable(r.down[i]) / size;
          s.dir[i] += (d[i] - s.dir[i]) * k;
        }
      }
      for (int i = 0; i < 3; i++) s.dirSum[i] += s.dir[i];
      s.count++;
      // the numbers are the mean since the last ones: they stand still long enough to be read
      if (begin || now - s.numbersAt >= p.refresh || s.count >= 1000) {
        for (int i = 0; i < 6; i++) { s.number[i] = s.sum[i] / s.count; s.sum[i] = 0.0f; }
        angles();
        for (float &v : s.dirSum) v = 0.0f;
        s.count = 0;
        s.numbersAt = now;
      }
    }

    bool level() const { return s.there && fabsf(s.angle[0]) < 0.5f; }

    // put(x, y, 0xRRGGBB) sets a pixel; the picture has to be black before
    template<class Put> void draw(int w, int h, const Params &p, Put put) const {
      const int full = least(w / 64, h / 64), wide = least(w / 64, h / 32);
      if (full < 1 && wide < 1) {   // no room for numbers: only the bubble
        const int size = least(w, h), ox = (w - size) / 2, oy = (h - size) / 2;
        vial(size, [&](int x, int y, uint32_t c) { put(ox + x, oy + y, c); });
        return;
      }
      const int k = full >= 1 ? full : wide, ox = (w - 64 * k) / 2, oy = (h - (full >= 1 ? 64 : 32) * k) / 2;
      auto dot = [&](int x, int y, uint32_t c) {
        for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) put(ox + x * k + i, oy + y * k + j, c);
      };
      if (full >= 1) drawFull(p, dot);
      else           drawWide(p, dot);
    }

    // The number as it is shown: at most 5 characters
    static void format(char *to, float v, int digits) {
      if (!(v > -9999.0f)) v = -9999.0f;
      if (v > 9999.0f) v = 9999.0f;
      const int scale = digits == 2 ? 100 : digits == 1 ? 10 : 1;
      long n = lroundf(fabsf(v) * scale);
      if (digits == 1 && n >= 1000) { format(to, v, 0); return; }
      if (digits == 2 && n >= 1000) { format(to, v, 1); return; }
      if (v < 0.0f && n > 0) *to++ = '-';
      char back[6]; int len = 0;
      for (int i = 0; i < digits; i++) { back[len++] = char('0' + n % 10); n /= 10; }
      if (digits) back[len++] = '.';
      do { back[len++] = char('0' + n % 10); n /= 10; } while (n > 0 && len < 6);
      while (len > 0) *to++ = back[--len];
      *to = 0;
    }

    // Something to look at without a sensor. The two parts fit together, as those of a real one do
    static Reading demo(uint32_t now) {
      const float t = (now % 24000) * 0.001f;
      float a[3], b[3];
      demoDown(t, a);
      demoDown(t + 0.01f, b);
      Reading r;
      for (int i = 0; i < 3; i++) { r.v[i] = r.down[i] = a[i]; b[i] = (b[i] - a[i]) * 100.0f; }
      for (int i = 0; i < 3; i++) {   // a direction fixed in the room moves by -w x g
        const int m = (i + 1) % 3, n = (i + 2) % 3;
        r.v[3 + i] = (b[m] * a[n] - b[n] * a[m]) * DEG;
      }
      r.there = r.zeroed = true;
      return r;
    }

  private:
    static constexpr uint32_t MAGIC   = 0x494D5531;
    static constexpr uint32_t PEAK_MS = 1500;
    static constexpr float    DEG     = 57.29578f;
    static constexpr uint32_t C_WHITE = 0xFFFFFF, C_GREEN = 0x00FF50, C_AMBER = 0xFFA000, C_RED = 0xFF2020, C_GREY = 0x909090, C_DIM = 0x484858;

    static float squared(float v) { return v * v; }
    static float usable(float v) { return v > -1e5f && v < 1e5f ? v : 0.0f; }   // also catches NaN
    static int   least(int a, int b) { return a < b ? a : b; }
    static float unit(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
    static uint32_t axisColor(int i) { return i == 0 ? 0xFF4040 : i == 1 ? 0x40E040 : 0x4090FF; }
    static uint32_t mix(uint32_t a, uint32_t b, float f) {
      uint32_t c = 0;
      for (int n = 16; n >= 0; n -= 8) { const float u = a >> n & 255, v = b >> n & 255; c |= uint32_t(u + (v - u) * unit(f) + 0.5f) << n; }
      return c;
    }

    // The quarter turn whose side is down: 0 lower edge, 1 right, 2 upper, 3 left
    static int quarter(const float d[3]) { return fabsf(d[1]) >= fabsf(d[0]) ? (d[1] >= 0.0f ? 0 : 2) : (d[0] >= 0.0f ? 1 : 3); }

    // How far an upright panel is turned clockwise, as the viewer sees it, from its nearest side being down. Degrees
    static float roll(const float d[3]) {
      const int q = quarter(d);
      const float across = q == 0 ? d[0] : q == 1 ? -d[1] : q == 2 ? -d[0] : d[1];
      const float along  = q & 1 ? fabsf(d[0]) : fabsf(d[1]);
      return atan2f(across, along) * DEG;
    }

    void angles() {
      const float *d = s.dirSum;
      const float side = sqrtf(d[0] * d[0] + d[1] * d[1]), z = fabsf(d[2]), size = sqrtf(side * side + z * z);
      if (z > 0.75f * size) s.flat = true;         // with a gap in between, so that it does not flicker
      else if (z < 0.65f * size) s.flat = false;
      if (s.flat) {   // from horizontal, and its parts to the right and down
        s.angle[0] = atan2f(side, z) * DEG;
        s.angle[1] = atan2f(d[0], z) * DEG;
        s.angle[2] = atan2f(d[1], z) * DEG;
      } else {        // turned clockwise, and leaning back
        s.angle[0] = roll(d);
        s.angle[1] = 0.0f;
        s.angle[2] = atan2f(d[2], side) * DEG;
      }
    }

    static void demoDown(float t, float d[3]) {
      // upright for a while, laid down, picked up again; swaying all the time and coming to rest now and then
      const float calm = 0.5f - 0.5f * cosf(t * 6.2831853f / 6.0f);
      float lie = t < 10.0f ? 0.0f : t < 12.0f ? (t - 10.0f) * 0.5f : t < 22.0f ? 1.0f : (24.0f - t) * 0.5f;
      lie = lie * lie * (3.0f - 2.0f * lie);
      const float turn = 0.35f * calm * sinf(t * 2.0943951f), back = lie * 1.5707963f + 0.15f * calm * sinf(t * 1.5707963f);
      d[0] = sinf(turn) * (1.0f - 0.4f * lie);
      d[1] = cosf(turn) * cosf(back);
      d[2] = cosf(turn) * sinf(back);
      const float n = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
      for (int i = 0; i < 3; i++) d[i] /= n;
    }

    // 3 x 5 pixels, a row per octal digit
    static uint16_t glyph(char c) {
      static const uint16_t digits[10] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717 };
      if (c >= '0' && c <= '9') return digits[c - '0'];
      switch (c) {
        case '-': return 000700;
        case 'A': return 025755;
        case 'G': return 034553;
        case 'I': return 072227;
        case 'M': return 057755;
        case 'N': return 065555;
        case 'O': return 075557;
        case 'U': return 055557;
        case 'X': return 055255;
        case 'Y': return 055222;
        case 'Z': return 071247;
        default:  return 0;
      }
    }

    static int width(const char *text, int k) {
      int n = 0;
      for (; *text; text++) n += (*text == '.' || *text == ' ' ? 2 : 4) * k;
      return n ? n - k : 0;
    }

    // Returns the x behind the text
    template<class Dot> static int write(const char *text, int x, int y, int k, uint32_t color, Dot &dot) {
      auto block = [&](int bx, int by) { for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) dot(bx + i, by + j, color); };
      for (; *text; text++) {
        if (*text == '.') block(x, y + 4 * k);
        else {
          const uint16_t g = glyph(*text);
          for (int j = 0; j < 5; j++) for (int i = 0; i < 3; i++) if (g >> (14 - 3 * j - i) & 1) block(x + i * k, y + j * k);
        }
        x += (*text == '.' || *text == ' ' ? 2 : 4) * k;
      }
      return x;
    }
    template<class Dot> static void writeRight(const char *text, int right, int y, uint32_t color, Dot &dot) { write(text, right - width(text, 1) + 1, y, 1, color, dot); }

    // From the middle, with a mark at the furthest point of the last 1.5 seconds. rows: 2 or 3, the marks stick out of it by one if tall
    template<class Dot> void bar(int i, int x, int y, int half, int rows, bool tall, float range, Dot &dot) const {
      const int mid = x + half, top = tall ? y - 1 : y, end = tall ? y + rows : y + rows - 1;
      for (int n = -half; n <= half; n++) if (n % (half / 2) == 0) dot(mid + n, y + rows / 2, C_DIM);   // a quarter of the range each
      if (!s.there) return;
      const float at = s.live[i] / range * half, len = fabsf(at) > half ? half : fabsf(at);
      for (int n = 1; n <= half; n++) {
        const float cover = unit(len - n + 1);
        if (cover <= 0.0f) break;
        const uint32_t c = mix(n % (half / 2) == 0 ? C_DIM : 0, fabsf(at) > half && n == half ? C_WHITE : axisColor(i % 3), cover);
        for (int j = 0; j < rows; j++) dot(at < 0.0f ? mid - n : mid + n, y + j, j == rows / 2 ? c : mix(0, c, cover));
      }
      for (int j = top; j <= end; j++) dot(mid, j, C_GREY);
      const float far = s.peak[i] / range * half;
      const int mark = far > half ? half : far < -half ? -half : int(lroundf(far));
      if (mark != 0) for (int j = top; j <= end; j++) dot(mid + mark, j, C_WHITE);
    }

    void value(char *to, int i) const {
      if (s.there) format(to, s.number[i], i < 3 ? 2 : 1);
      else { to[0] = to[1] = to[2] = '-'; to[3] = 0; }
    }
    uint32_t valueColor(int i) const { return !s.there ? C_GREY : i >= 3 && !s.zeroed ? C_AMBER : C_WHITE; }

    template<class Dot> void drawFull(const Params &p, Dot &dot) const {
      vial(19, dot);
      char text[12];
      if (!s.there) write("NO IMU", 22, 4, 2, C_RED, dot);
      else {
        format(text, s.angle[0], 1);
        const uint32_t c = level() ? C_GREEN : C_WHITE;
        const int x = 60 - width(text, 2);
        write(text, x, 0, 2, c, dot);
        for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) if (i != 1 || j != 1) dot(61 + i, j, c);   // degrees
        if (s.flat) { format(text, s.angle[1], 1); writeRight(text, 40, 13, axisColor(0), dot); }
        format(text, s.angle[2], 1);
        writeRight(text, 59, 13, axisColor(s.flat ? 1 : 2), dot);
      }
      for (int i = 0; i < 6; i++) {
        const int y = i < 3 ? 22 + 7 * i : 45 + 7 * (i - 3);
        const char name[2] = { i < 3 ? 'A' : 'G', 0 }, axis[2] = { char('X' + i % 3), 0 };
        write(name, 0, y, 1, C_GREY, dot);
        write(axis, 4, y, 1, axisColor(i % 3), dot);
        value(text, i);
        writeRight(text, 27, y, valueColor(i), dot);
        bar(i, 31, y + 1, 16, 3, true, i < 3 ? p.accRange : p.gyroRange, dot);
      }
    }

    // 64 x 32: accelerometer on the left, gyroscope next to it, the bubble on the right
    template<class Dot> void drawWide(const Params &p, Dot &dot) const {
      vialAt(49, 0, 15, dot);
      char text[12];
      if (s.there) {
        format(text, s.flat ? s.angle[1] : s.angle[0], 1);
        writeRight(text, 63, 18, level() ? C_GREEN : s.flat ? axisColor(0) : C_WHITE, dot);
        format(text, s.angle[2], 1);
        writeRight(text, 63, 26, axisColor(s.flat ? 1 : 2), dot);
      } else {
        write("NO", 53, 18, 1, C_RED, dot);
        write("IMU", 51, 26, 1, C_RED, dot);
      }
      for (int i = 0; i < 6; i++) {
        const int x = i < 3 ? 0 : 24, y = 1 + 11 * (i % 3);
        const char axis[2] = { char('X' + i % 3), 0 };
        write(axis, x, y, 1, axisColor(i % 3), dot);
        value(text, i);
        writeRight(text, x + 21, y, valueColor(i), dot);
        bar(i, x + 1, y + 6, 10, 2, false, i < 3 ? p.accRange : p.gyroRange, dot);
      }
    }

    template<class Dot> void vialAt(int x0, int y0, int size, Dot &dot) const {
      vial(size, [&](int x, int y, uint32_t c) { dot(x0 + x, y0 + y, c); });
    }

    // Lying flat: a round one. Upright: a tube along the side that is down. The bubble goes to the side that is up, for small
    // angles far more than for large ones, so that half a degree can be seen
    template<class Dot> void vial(int size, Dot dot) const {
      const float mid = (size - 1) * 0.5f, ball = mid * 0.28f > 0.8f ? mid * 0.28f : 0.8f;
      const float ring = mid * 0.4f + 0.3f, reach = mid - ball - 0.8f > 0.0f ? mid - ball - 0.8f : 0.0f;
      const float half = ball + 1.6f;                       // of the tube
      const int   q = quarter(s.dir);
      const bool  upright = !s.flat, across = upright && !(q & 1);   // the tube lies along x
      float bx, by;
      if (upright) {
        const float a = roll(s.dir), off = far(a) * reach * (a > 0.0f ? -1.0f : 1.0f);
        // turned clockwise, the side to the left (seen with the lower side down) goes up
        bx = q == 0 ? off : q == 2 ? -off : 0.0f;
        by = q == 1 ? -off : q == 3 ? off : 0.0f;
      } else {
        const float side = sqrtf(squared(s.dir[0]) + squared(s.dir[1]));
        const float off = side > 1e-4f ? far(atan2f(side, fabsf(s.dir[2])) * DEG) * reach / side : 0.0f;
        bx = -s.dir[0] * off; by = -s.dir[1] * off;
      }
      const uint32_t bubble = level() ? C_GREEN : 0xE8FF30;
      for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
          const float dx = x - mid, dy = y - mid;
          float line;   // how much of the glass and of the marks is in this pixel
          if (upright) {
            const float u = fabsf(across ? dx : dy), v = fabsf(across ? dy : dx);
            line = v > half + 0.5f ? 0.0f : fmaxf(unit(1.0f - fabsf(v - half)), fmaxf(unit(1.0f - fabsf(u - mid)), 0.8f * unit(1.0f - fabsf(u - ring))));
          } else {
            const float r = sqrtf(dx * dx + dy * dy);
            line = fmaxf(unit(1.0f - fabsf(r - mid)), 0.8f * unit(1.0f - fabsf(r - ring)));
          }
          uint32_t c = mix(0, C_GREY, line);
          if (s.there) c = mix(c, bubble, unit(ball + 0.5f - sqrtf(squared(dx - bx) + squared(dy - by))));
          if (c) dot(x, y, c);
        }
    }
    static float far(float degrees) { return 1.0f - expf(-fabsf(degrees) / 10.0f); }
};

}  // namespace tiltimu
