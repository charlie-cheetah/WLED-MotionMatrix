#pragma once
/*
 * What the games on a grid of cells have in common: the maze (maze_core.h) and the board with holes
 * built on it (holes_core.h). The head of their state, chance, the way from cell to cell, and the ring
 * that wipes a finished board away. The drawing board (sketch_core.h) uses the head of the state and chance.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * y grows DOWN, like the screen. The state survives between frames and holds no pointers,
 * because WLED copies effect data with memcpy.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

namespace tiltgrid {

// The four ways out of a cell: right, down, left, up. Outside the class, C++11 needs no definition there
constexpr int8_t DX[4] = { 1, 0, -1, 0 }, DY[4] = { 0, 1, 0, -1 };

// Every game adds its own fields after these
struct Header {
  uint32_t magic;
  uint16_t w, h, nx, ny;
  uint32_t rng;
  uint32_t lastMs;      // owned by the caller
  float    stepMs;      // owned by the caller
  uint32_t again;       // owned by the caller
  uint32_t solved;      // boards finished since the effect started
  float    clock;       // seconds in this phase
  uint16_t falls;       // balls or boards lost
  uint8_t  phase;
};

template<class State> class Grid {
  public:
    State *hd = nullptr;

    unsigned level() const { return hd->solved + 1; }
    int next(int c, int d) const { return c + DX[d] + DY[d] * hd->nx; }

  protected:
    // Takes the state over, or sets it up if it belongs to something else or to another size.
    // Returns true if it was set up; what the same game has reached so far is kept.
    bool claim(uint8_t *state, uint32_t magic, int w, int h, int nx, int ny, uint32_t seed) {
      hd = reinterpret_cast<State *>(state);
      const bool known = hd->magic == magic;
      if (known && hd->w == w && hd->h == h && hd->nx == nx && hd->ny == ny) return false;
      const uint32_t solved = known ? hd->solved : 0;
      const uint16_t falls  = known ? hd->falls : 0;
      memset(hd, 0, sizeof(State));
      hd->magic = magic;
      hd->w = w; hd->h = h; hd->nx = nx; hd->ny = ny;
      hd->rng = seed | 1;
      hd->solved = solved;
      hd->falls = falls;
      return true;
    }

    void enter(uint8_t phase) { hd->phase = phase; hd->clock = 0.0f; }
    void restart() { hd->solved = 0; hd->falls = 0; }   // level 1
    void lose() { if (hd->falls < 65535) hd->falls++; }

    static float frame(float dt) { return dt > 0.0005f ? dt < 0.08f ? dt : 0.08f : 0.0005f; }

    uint32_t bits() {
      uint32_t r = hd->rng;
      r ^= r << 13; r ^= r >> 17; r ^= r << 5;
      return hd->rng = r;
    }
    unsigned dice(unsigned n) { return (bits() >> 8) % n; }

    // Is there a cell on that side?
    bool inside(int c, int d) const {
      const int x = c % hd->nx + DX[d], y = c / hd->nx + DY[d];
      return x >= 0 && y >= 0 && x < hd->nx && y < hd->ny;
    }

    // A ring that runs outwards from a point of the panel: how far it is, and when it is off the panel
    float ring() const { return hd->clock * (hd->w > hd->h ? hd->w : hd->h) * 1.3f; }
    float reach() const { return sqrtf(float(hd->w) * hd->w + float(hd->h) * hd->h); }

    // Its strength 0..255 at a pixel, and whether it has passed there
    uint8_t ringFrom(float mx, float my, int x, int y, bool &passed) const {
      const float dx = x + 0.5f - mx, dy = y + 0.5f - my;
      const float d = sqrtf(dx * dx + dy * dy) - ring();   // below 0 = the ring has passed
      passed = d < 0.0f;
      const float c = 1.0f - fabsf(d) / 3.0f;
      return c <= 0.0f ? 0 : uint8_t(c * 255.0f);
    }
};

}  // namespace tiltgrid
