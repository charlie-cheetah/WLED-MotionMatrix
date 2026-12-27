#pragma once
/*
 * FLIP/PIC particle fluid for small LED matrices.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * The method follows Matthias Mueller's "Ten Minute Physics" FLIP demo (MIT) and was
 * inspired by Vateva/Esp32FluidSimulation8x8 (MIT). This is a separate implementation:
 * it works in cell units, for any matrix size, inside one relocatable block of memory.
 *
 * Units: 1 = one grid cell. The outer ring of cells is wall, the fluid lives in
 * [1, nx-1] x [1, ny-1]. y grows DOWN, like the screen.
 *
 * Memory is split in three blocks:
 *   state - particles and what is on the screen; must survive between frames
 *   grid  - work area of step(), hot, wants the fastest memory
 *   ink   - work area of render() and pixel()
 * WLED copies effect data with memcpy when a segment is copied, so the state holds no
 * pointers. Call attach() on every frame to derive them again. The work areas carry
 * nothing over from frame to frame and may be shared by several fluids.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include "motion_core.h"

namespace tiltfluid {

constexpr float    PARTICLE_RADIUS = 0.3f;    // in cells
constexpr float    REST_DENSITY    = 3.5f;    // particles per cell of settled fluid
constexpr float    PACKING         = 3.2f;    // particles per cell used to size the fill
constexpr float    MAX_STEP        = 2.0f;    // speed limit: cells a particle may travel in one step
constexpr float    MAX_DT          = 0.03f;   // longest step, seconds
constexpr float    MAX_FALL        = 0.4f;    // most cells the force may move fluid in one step (g * dt^2);
                                              // above about 0.5 the solver loses and the fluid collapses
constexpr float    OVERRELAXATION  = 1.9f;
constexpr float    STIFFNESS       = 0.5f;    // how hard over-dense cells push back
constexpr float    WALL_BOUNCE     = 0.2f;
constexpr float    WALL_FRICTION   = 12.0f;   // 1/s, for particles that slide along a wall
constexpr float    DRAG            = 0.5f;    // 1/s, for all particles
constexpr unsigned TARGET_CELLS    = 1156;    // cells are enlarged until the grid has at most this many
constexpr uint32_t MAGIC           = 0x544C4631;

constexpr float    FASTEST         = 5.0f;    // rad/s: turning the panel faster has no more effect

#define FLUID_INLINE inline __attribute__((always_inline))

struct StepParams {
  float   dt;          // seconds
  float   gx, gy;      // body force, cells/s^2
  float   flip;        // 0 = thick (PIC), 1 = splashy (FLIP)
  float   drag;        // 1/s, extra damping on top of DRAG
  float   foamGain;    // 0 = no foam
  uint8_t iterations;  // pressure iterations
  float   turn = 0.0f; // how fast the panel is turned clockwise, rad/s
  float   tilt = 1.0f; // gravity along the panel, in g; for turn only
};

static FLUID_INLINE float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static FLUID_INLINE float invSqrt(float v) {
  uint32_t i;
  float y;
  memcpy(&i, &v, 4);
  i = 0x5f3759df - (i >> 1);
  memcpy(&y, &i, 4);
  y *= 1.5f - 0.5f * v * y * y;
  return y;
}

class Fluid {
  public:
    // persistent state at the start of the block
    struct Header {
      uint32_t magic;
      uint16_t w, h;          // pixels
      uint16_t capacity;      // particles that fit
      uint16_t count;         // particles in use
      uint32_t rng;
      uint32_t lastMs;        // owned by the caller
      float    ax, ay;        // velocity that gravity adds in one step
      float    gx, gy;        // owned by the caller (direction of the colour gradient)
      float    stepMs;        // owned by the caller (measured cost of one step)
      uint32_t steps;         // owned by the caller (steps per frame)
      uint32_t stepNo;
      float    turned;        // how fast the panel was turned in the last step
      float    out;           // velocity that turning adds in one step, per cell from the middle
    };

    struct Shape { uint16_t nx, ny, capacity; float px, py; };  // px,py = pixels per cell

    static Shape shapeFor(unsigned w, unsigned h, float maxFill) {
      Shape s;
      unsigned scale = 1;
      while (((w + scale - 1) / scale) * ((h + scale - 1) / scale) > TARGET_CELLS) scale++;
      unsigned ix = (w + scale / 2) / scale, iy = (h + scale / 2) / scale;
      if (ix < 2) ix = 2;
      if (iy < 2) iy = 2;
      s.nx = ix + 2;
      s.ny = iy + 2;
      s.px = float(w) / ix;
      s.py = float(h) / iy;
      s.capacity = uint16_t(ix * iy * PACKING * maxFill) + 1;
      return s;
    }

    struct Sizes { size_t state, grid, ink; };

    static Sizes sizesFor(unsigned w, unsigned h, float maxFill) {
      Fluid f;
      f.shape = shapeFor(w, h, maxFill);
      return { f.layoutState(nullptr, w * h), f.layoutGrid(nullptr), f.layoutInk(nullptr, w * h) };
    }

    // Points this object at the three blocks (4-byte aligned, sizes from sizesFor()).
    // Returns true when the state was blank or belonged to another size, and has been
    // set up from scratch.
    bool attach(uint8_t *state, uint8_t *grid, uint8_t *inkMem, unsigned w, unsigned h, float maxFill, uint32_t seed) {
      shape = shapeFor(w, h, maxFill);
      const size_t bytes = layoutState(state, w * h);
      layoutGrid(grid);
      layoutInk(inkMem, w * h);
      if (hd->magic == MAGIC && hd->w == w && hd->h == h && hd->capacity == shape.capacity && hd->count <= shape.capacity) return false;
      memset(state, 0, bytes);
      hd->magic    = MAGIC;
      hd->w        = w;
      hd->h        = h;
      hd->capacity = shape.capacity;
      hd->rng      = seed | 1;
      return true;
    }

    unsigned countForFill(float fill) const {
      unsigned n = unsigned((shape.nx - 2) * (shape.ny - 2) * PACKING * fill);
      return n < shape.capacity ? n : shape.capacity;
    }

    // Settled block of fluid at the bottom of the screen
    void fillBottom(unsigned n) {
      if (n > shape.capacity) n = shape.capacity;
      const float dx = 2.0f * PARTICLE_RADIUS, dy = dx * 0.866f;
      const float x0 = 1.0f + PARTICLE_RADIUS, x1 = shape.nx - 1.0f - PARTICLE_RADIUS;
      float x = x0, y = shape.ny - 1.0f - PARTICLE_RADIUS;
      bool odd = false;
      for (unsigned i = 0; i < n; i++) {
        px[i] = x; py[i] = y; vx[i] = vy[i] = 0.0f; foam[i] = 0;
        x += dx;
        if (x > x1) {
          odd = !odd;
          x = x0 + (odd ? PARTICLE_RADIUS : 0.0f);
          y -= dy;
          if (y < 1.0f + PARTICLE_RADIUS) y = shape.ny - 1.0f - PARTICLE_RADIUS - 0.1f;
        }
      }
      hd->count = n;
    }

    // Moves the amount of fluid towards n: pours in from the side opposite to gravity, or drains
    void adjustCount(unsigned n, float gx, float gy) {
      if (n > shape.capacity) n = shape.capacity;
      if (hd->count > n) {
        unsigned drop = hd->count - n;
        hd->count -= drop > 12 ? 12 : drop;
        return;
      }
      const float w = shape.nx - 2.0f, h = shape.ny - 2.0f;
      for (unsigned k = 0; k < 6 && hd->count < n; k++) {
        const unsigned i = hd->count++;
        const float along = 0.35f + 0.3f * rnd(), depth = 0.02f + 0.08f * rnd();
        const bool vertical = fabsf(gy) >= fabsf(gx);
        const float a = vertical ? (gy >= 0.0f ? depth : 1.0f - depth) : (gx >= 0.0f ? depth : 1.0f - depth);
        px[i] = 1.0f + w * (vertical ? along : a);
        py[i] = 1.0f + h * (vertical ? a : along);
        vx[i] = vy[i] = 0.0f;
        foam[i] = 0;
      }
    }

    FLUID_HOT void step(const StepParams &wanted) {
      if (hd->count == 0) return;
      StepParams p = wanted;
      if (!(p.dt > 0.0005f)) p.dt = 0.0005f;
      if (p.dt > MAX_DT)     p.dt = MAX_DT;
      const float limit = MAX_FALL / (p.dt * p.dt), force2 = p.gx * p.gx + p.gy * p.gy;
      if (!(force2 <= limit * limit)) {
        const float s = force2 > limit * limit && force2 < 1e30f ? limit * invSqrt(force2) : 0.0f;
        p.gx = s > 0.0f ? p.gx * s : 0.0f;   // broken input counts as no force
        p.gy = s > 0.0f ? p.gy * s : 0.0f;
      }
      integrate(p);
      separate();
      collide(p);
      toGrid();
      solve(p);
      fromGrid(p);
    }

    // Draws the particles into the per-pixel fields read by pixel()
    FLUID_HOT void render(float speedScale) {
      const unsigned w = hd->w, h = hd->h, n = hd->count;
      memset(ink, 0, w * h * sizeof(uint16_t));
      memset(inkSpeed, 0, w * h * sizeof(uint16_t));
      memset(inkFoam, 0, w * h * sizeof(uint16_t));
      const float midX = 0.5f * shape.nx, midY = 0.5f * shape.ny;
      for (unsigned i = 0; i < n; i++) {
        const float fx = (px[i] - 1.0f) * shape.px, fy = (py[i] - 1.0f) * shape.py;
        const int cx = int(fx), cy = int(fy);
        const float tx = fx - cx, ty = fy - cy;   // 0..1 inside the centre pixel
        // quadratic B-spline over 3x3 pixels
        const float wx[3] = { 0.5f * (1.0f - tx) * (1.0f - tx), 0.5f + tx * (1.0f - tx), 0.5f * tx * tx };
        const float wy[3] = { 0.5f * (1.0f - ty) * (1.0f - ty), 0.5f + ty * (1.0f - ty), 0.5f * ty * ty };
        // resting fluid holds v = -gravity * dt, which the next step cancels out
        const float mx = vx[i] + hd->ax + hd->out * (px[i] - midX), my = vy[i] + hd->ay + hd->out * (py[i] - midY);
        const float v2 = mx * mx + my * my;
        const float sp = v2 > 1e-6f ? v2 * invSqrt(v2) * speedScale : 0.0f;
        const unsigned s = sp > 255.0f ? 255 : unsigned(sp);
        const unsigned fo = foam[i];
        for (int j = 0; j < 3; j++) {
          int yy = cy + j - 1;
          yy = yy < 0 ? 0 : (yy >= int(h) ? int(h) - 1 : yy);   // the wall reflects light back
          const float row = wy[j] * 256.0f;
          for (int k = 0; k < 3; k++) {
            int xx = cx + k - 1;
            xx = xx < 0 ? 0 : (xx >= int(w) ? int(w) - 1 : xx);
            const unsigned q = unsigned(row * wx[k]);
            const unsigned at = yy * w + xx;
            ink[at]      += q;
            inkSpeed[at] += (q * s) >> 6;
            inkFoam[at]  += (q * fo) >> 6;
          }
        }
      }
      // thresholds follow the particle density of settled fluid at this scale
      const int full = int(256.0f * REST_DENSITY / (shape.px * shape.py));
      const int lo = full / 7, hi = (full * 9) / 20;
      const int gain = (255 << 8) / (hi - lo);
      for (unsigned i = 0; i < w * h; i++) {
        int a = ((int(ink[i]) - lo) * gain) >> 8;
        a = a < 0 ? 0 : (a > 255 ? 255 : a);
        const int was = shown[i];
        // quick to appear, slower to fade: hides single-pixel flicker
        shown[i] = a >= was ? was + (((a - was) * 200 + 255) >> 8) : was - (((was - a) * 110 + 255) >> 8);
      }
    }

    struct Pixel { uint8_t level, speed, foam; };

    FLUID_INLINE Pixel pixel(unsigned i) const {
      Pixel p = { shown[i], 0, 0 };
      const unsigned q = ink[i];
      if (p.level && q >= 16) {
        const unsigned s = (unsigned(inkSpeed[i]) << 6) / q, f = (unsigned(inkFoam[i]) << 6) / q;
        p.speed = s > 255 ? 255 : s;
        p.foam  = f > 255 ? 255 : f;
      }
      return p;
    }

    Header  *hd = nullptr;
    Shape    shape;
    float   *px, *py, *vx, *vy;      // particles
    uint8_t *foam;

  private:
    enum : uint8_t { Air = 0, Liquid = 1, Wall = 2 };

    float    *u, *v, *pu, *pv, *wu, *wv, *density;   // staggered grid
    uint16_t *liquid, *cellStart, *sorted, *hashOf;
    uint8_t  *type;
    uint16_t *ink, *inkSpeed, *inkFoam;
    uint8_t  *shown;
    unsigned  cells, liquidCount = 0;

    template <typename T> static T *take(uint8_t *mem, size_t &at, size_t n) {
      at = (at + 3) & ~size_t(3);
      T *p = mem ? reinterpret_cast<T *>(mem + at) : nullptr;
      at += n * sizeof(T);
      return p;
    }

    size_t layoutState(uint8_t *mem, size_t pixels) {
      const size_t n = shape.capacity;
      size_t at = 0;
      cells = shape.nx * shape.ny;
      hd = take<Header>(mem, at, 1);
      px = take<float>(mem, at, n);
      py = take<float>(mem, at, n);
      vx = take<float>(mem, at, n);
      vy = take<float>(mem, at, n);
      foam  = take<uint8_t>(mem, at, n);
      shown = take<uint8_t>(mem, at, pixels);
      return (at + 3) & ~size_t(3);
    }

    size_t layoutGrid(uint8_t *mem) {
      const size_t n = shape.capacity;
      size_t at = 0;
      cells = shape.nx * shape.ny;
      u  = take<float>(mem, at, cells);
      v  = take<float>(mem, at, cells);
      pu = take<float>(mem, at, cells);
      pv = take<float>(mem, at, cells);
      wu = take<float>(mem, at, cells);
      wv = take<float>(mem, at, cells);
      density   = take<float>(mem, at, cells);
      liquid    = take<uint16_t>(mem, at, cells);
      cellStart = take<uint16_t>(mem, at, cells + 1);
      sorted    = take<uint16_t>(mem, at, n);
      hashOf    = take<uint16_t>(mem, at, n);
      type      = take<uint8_t>(mem, at, cells);
      return (at + 3) & ~size_t(3);
    }

    size_t layoutInk(uint8_t *mem, size_t pixels) {
      size_t at = 0;
      ink      = take<uint16_t>(mem, at, pixels);
      inkSpeed = take<uint16_t>(mem, at, pixels);
      inkFoam  = take<uint16_t>(mem, at, pixels);
      return (at + 3) & ~size_t(3);
    }

    float rnd() {   // 0..1, xorshift32
      uint32_t x = hd->rng;
      x ^= x << 13; x ^= x >> 17; x ^= x << 5;
      hd->rng = x;
      return (x >> 8) * (1.0f / 16777216.0f);
    }

    FLUID_HOT void integrate(const StepParams &p) {
      const float ax = p.gx * p.dt, ay = p.gy * p.dt, vmax = MAX_STEP / p.dt;
      const float keep = 1.0f / (1.0f + (DRAG + p.drag) * p.dt);
      hd->ax = ax; hd->ay = ay;
      const unsigned n = hd->count;
      const tiltmotion::Swirl swirl(hd->turned, p.turn, p.tilt, p.dt, FASTEST, shape.nx, shape.ny);
      hd->out = swirl.out;
      if (swirl.any()) for (unsigned i = 0; i < n; i++) swirl.add(px[i], py[i], vx[i], vy[i]);
      for (unsigned i = 0; i < n; i++) {
        float a = (vx[i] + ax) * keep, b = (vy[i] + ay) * keep;
        // written so that NaN ends up as 0
        if (!(a < vmax))  a = a >= vmax ? vmax : 0.0f;
        if (a < -vmax)    a = -vmax;
        if (!(b < vmax))  b = b >= vmax ? vmax : 0.0f;
        if (b < -vmax)    b = -vmax;
        vx[i] = a; vy[i] = b;
        px[i] += a * p.dt;
        py[i] += b * p.dt;
      }
      clampToWalls();
    }

    // Keeps every position inside the walls, so later passes need no index checks
    FLUID_HOT void clampToWalls() {
      const float x0 = 1.0f + PARTICLE_RADIUS, x1 = shape.nx - 1.0f - PARTICLE_RADIUS;
      const float y0 = 1.0f + PARTICLE_RADIUS, y1 = shape.ny - 1.0f - PARTICLE_RADIUS;
      const unsigned n = hd->count;
      for (unsigned i = 0; i < n; i++) {
        if (!(px[i] > x0)) px[i] = x0; else if (px[i] > x1) px[i] = x1;
        if (!(py[i] > y0)) py[i] = y0; else if (py[i] > y1) py[i] = y1;
      }
    }

    // Pushes overlapping particles apart. The hash grid is the simulation grid:
    // one cell is wider than a particle diameter, so 3x3 cells hold every neighbour.
    FLUID_HOT void separate() {
      const unsigned n = hd->count, nx = shape.nx;
      memset(cellStart, 0, (cells + 1) * sizeof(uint16_t));
      for (unsigned i = 0; i < n; i++) {
        const unsigned c = unsigned(py[i]) * nx + unsigned(px[i]);
        hashOf[i] = c;
        cellStart[c]++;
      }
      unsigned sum = 0;
      for (unsigned c = 0; c < cells; c++) { sum += cellStart[c]; cellStart[c] = sum; }
      cellStart[cells] = sum;
      for (unsigned i = 0; i < n; i++) sorted[--cellStart[hashOf[i]]] = i;

      // Cells list their particles from the highest index down, so the pairs still to be
      // handled come first. Locals, because the compiler must assume that writes can hit members.
      const float minDist = 2.0f * PARTICLE_RADIUS, minDist2 = minDist * minDist;
      float *const X = px, *const Y = py;
      const uint16_t *const start = cellStart, *const list = sorted, *const hash = hashOf;
      for (unsigned i = 0; i < n; i++) {
        float x = X[i], y = Y[i];
        const unsigned c = hash[i];
        // the wall ring guarantees that the row above and below exist
        for (unsigned row = c - nx; row <= c + nx; row += nx) {
          for (unsigned cell = row - 1; cell <= row + 1; cell++) {
            const uint16_t *k = list + start[cell], *const last = list + start[cell + 1];
            for (; k < last; k++) {
              const unsigned j = *k;
              if (j <= i) break;
              float dx = X[j] - x, dy = Y[j] - y;
              const float d2 = dx * dx + dy * dy;
              if (d2 >= minDist2) continue;
              if (d2 < 1e-8f) { X[j] += 0.01f; Y[j] += 0.007f * ((j & 1) ? 1.0f : -1.0f); continue; }
              const float s = 0.5f * (minDist * invSqrt(d2) - 1.0f);
              dx *= s; dy *= s;
              x -= dx; y -= dy;
              X[j] += dx; Y[j] += dy;
            }
          }
        }
        X[i] = x; Y[i] = y;
      }
    }

    FLUID_HOT void collide(const StepParams &p) {
      const float x0 = 1.0f + PARTICLE_RADIUS, x1 = shape.nx - 1.0f - PARTICLE_RADIUS;
      const float y0 = 1.0f + PARTICLE_RADIUS, y1 = shape.ny - 1.0f - PARTICLE_RADIUS;
      const unsigned n = hd->count;
      const float slide = 1.0f / (1.0f + WALL_FRICTION * p.dt);
      for (unsigned i = 0; i < n; i++) {
        // integrate() already moved particles back to the wall, so test for touching it
        if (px[i] <= x0)      { px[i] = x0; if (vx[i] < 0.0f) vx[i] *= -WALL_BOUNCE; vy[i] *= slide; }
        else if (px[i] >= x1) { px[i] = x1; if (vx[i] > 0.0f) vx[i] *= -WALL_BOUNCE; vy[i] *= slide; }
        if (py[i] <= y0)      { py[i] = y0; if (vy[i] < 0.0f) vy[i] *= -WALL_BOUNCE; vx[i] *= slide; }
        else if (py[i] >= y1) { py[i] = y1; if (vy[i] > 0.0f) vy[i] *= -WALL_BOUNCE; vx[i] *= slide; }
      }
    }

    FLUID_HOT void toGrid() {
      const unsigned n = hd->count, nx = shape.nx, ny = shape.ny;
      const size_t sz = cells * sizeof(float);
      memset(u, 0, sz);  memset(v, 0, sz);
      memset(wu, 0, sz); memset(wv, 0, sz);
      memset(density, 0, sz);
      memset(type, Air, cells);
      for (unsigned x = 0; x < nx; x++) type[x] = type[(ny - 1) * nx + x] = Wall;
      for (unsigned y = 0; y < ny; y++) type[y * nx] = type[y * nx + nx - 1] = Wall;
      liquidCount = 0;

      for (unsigned i = 0; i < n; i++) {
        const float x = px[i], y = py[i];
        const unsigned cx = unsigned(x), cy = unsigned(y);
        const unsigned c = cy * nx + cx;
        type[c] = Liquid;

        // u sits on the vertical faces: (i, j+0.5); v on the horizontal ones: (i+0.5, j)
        const float hx = x - 0.5f, hy = y - 0.5f;
        const unsigned hxi = unsigned(hx), hyi = unsigned(hy);
        const float tx = x - cx, ty = y - cy, thx = hx - hxi, thy = hy - hyi;

        unsigned at = hyi * nx + cx;
        float w00 = (1.0f - tx) * (1.0f - thy), w10 = tx * (1.0f - thy), w01 = (1.0f - tx) * thy, w11 = tx * thy;
        float q = vx[i];
        u[at]          += w00 * q; wu[at]          += w00;
        u[at + 1]      += w10 * q; wu[at + 1]      += w10;
        u[at + nx]     += w01 * q; wu[at + nx]     += w01;
        u[at + nx + 1] += w11 * q; wu[at + nx + 1] += w11;

        at = cy * nx + hxi;
        w00 = (1.0f - thx) * (1.0f - ty); w10 = thx * (1.0f - ty); w01 = (1.0f - thx) * ty; w11 = thx * ty;
        q = vy[i];
        v[at]          += w00 * q; wv[at]          += w00;
        v[at + 1]      += w10 * q; wv[at + 1]      += w10;
        v[at + nx]     += w01 * q; wv[at + nx]     += w01;
        v[at + nx + 1] += w11 * q; wv[at + nx + 1] += w11;

        // density at cell centres; what falls into a wall counts for the cell next to it
        const unsigned dx0 = hxi < 1 ? 1 : hxi, dx1 = hxi + 1 > nx - 2 ? nx - 2 : hxi + 1;
        const unsigned dy0 = hyi < 1 ? 1 : hyi, dy1 = hyi + 1 > ny - 2 ? ny - 2 : hyi + 1;
        density[dy0 * nx + dx0] += (1.0f - thx) * (1.0f - thy);
        density[dy0 * nx + dx1] += thx * (1.0f - thy);
        density[dy1 * nx + dx0] += (1.0f - thx) * thy;
        density[dy1 * nx + dx1] += thx * thy;
      }

      // The list must follow the grid order: with cells in random order the solver converges
      // so slowly that the fluid collapses to half of its volume.
      for (unsigned c = 0; c < cells; c++) {
        if (type[c] == Liquid) liquid[liquidCount++] = c;
        if (wu[c] > 0.0f) u[c] /= wu[c];
        if (wv[c] > 0.0f) v[c] /= wv[c];
      }
      // nothing flows through the walls
      for (unsigned y = 0; y < ny; y++) u[y * nx] = u[y * nx + 1] = u[y * nx + nx - 1] = 0.0f;
      for (unsigned x = 0; x < nx; x++) v[x] = v[nx + x] = v[(ny - 1) * nx + x] = 0.0f;
      memcpy(pu, u, sz);
      memcpy(pv, v, sz);
    }

    // Gauss-Seidel: makes the flow into every liquid cell equal the flow out of it
    FLUID_HOT void solve(const StepParams &p) {
      const unsigned nx = shape.nx, ny = shape.ny;
      // with a very short step the full correction would shoot particles away
      const float rate = 1.0f / (p.dt > 0.012f ? p.dt : 0.012f);
      const float push = STIFFNESS * rate;
      const float maxPush = 0.5f * rate;
      // the density field is not needed any more after this, so it carries the correction
      float *const U = u, *const V = v, *const extra = density;
      uint16_t *const list = liquid;
      const unsigned count = liquidCount;
      constexpr unsigned NEAR_WALL = 0x8000;   // marks cells with a wall beside them; indices are far smaller
      // cellStart is free again after separate(), so it can hold where the rows start in the list
      uint16_t *const rowStart = cellStart;
      for (unsigned y = 0, k = 0; y <= ny; y++) {
        while (k < count && list[k] < y * nx) k++;
        rowStart[y] = k;
      }
      for (unsigned k = 0; k < count; k++) {
        const unsigned c = list[k];
        const float over = extra[c] - REST_DENSITY;
        extra[c] = over > 0.0f ? (over * push > maxPush ? maxPush : over * push) : 0.0f;
        if (type[c - 1] == Wall || type[c + 1] == Wall || type[c - nx] == Wall || type[c + nx] == Wall) list[k] = c | NEAR_WALL;
      }
      // The order of the sweep matters. Always the same way piles the water up at one wall, and
      // turning around completely loses volume. So: along gravity always downwards, across it
      // the other way on every pass, and every step starts opposite to the one before.
      const bool vertical = fabsf(p.gy) >= fabsf(p.gx);
      hd->stepNo++;
      for (unsigned it = 0; it < p.iterations; it++) {
        const bool turn = (it + hd->stepNo) & 1;
        const bool backY = vertical ? p.gy < 0.0f : turn, backX = vertical ? turn : p.gx < 0.0f;
        for (unsigned line = 0; line < ny; line++) {
          const unsigned y = backY ? ny - 1 - line : line, from = rowStart[y], to = rowStart[y + 1];
          for (unsigned k = from; k < to; k++) {
            const unsigned e = list[backX ? from + to - 1 - k : k], c = e & (NEAR_WALL - 1);
            float *const uc = U + c, *const vc = V + c, *const vb = vc + nx;
            const float u0 = uc[0], u1 = uc[1], v0 = vc[0], v1 = vb[0];
            const float d = u1 - u0 + v1 - v0 - extra[c];
            if (!(e & NEAR_WALL)) {
              const float s = d * (OVERRELAXATION * 0.25f);
              uc[0] = u0 + s; uc[1] = u1 - s; vc[0] = v0 + s; vb[0] = v1 - s;
            } else {
              const bool l = type[c - 1] != Wall, r = type[c + 1] != Wall, t = type[c - nx] != Wall, b = type[c + nx] != Wall;
              const int open = int(l) + int(r) + int(t) + int(b);
              if (open == 0) continue;
              const float s = d * OVERRELAXATION / open;
              if (l) uc[0] = u0 + s;
              if (r) uc[1] = u1 - s;
              if (t) vc[0] = v0 + s;
              if (b) vb[0] = v1 - s;
            }
          }
        }
      }
    }

    FLUID_HOT void fromGrid(const StepParams &p) {
      const unsigned n = hd->count, nx = shape.nx;
      const float flip = p.flip;
      // A face counts only if it touches liquid. new = flip*old + sum(w*(u - flip*pu)) / sum(w)
      for (unsigned c = nx; c < cells; c++) {
        const bool here = type[c] == Liquid;
        const bool okU = here || type[c - 1] == Liquid, okV = here || type[c - nx] == Liquid;
        wu[c] = okU ? 1.0f : 0.0f;
        wv[c] = okV ? 1.0f : 0.0f;
        pu[c] = okU ? u[c] - flip * pu[c] : 0.0f;
        pv[c] = okV ? v[c] - flip * pv[c] : 0.0f;
      }
      for (unsigned c = 0; c < nx; c++) wu[c] = wv[c] = pu[c] = pv[c] = 0.0f;

      // A hit shows up as a jump in velocity well above what holding the fluid up takes
      const float g = fabsf(p.gx) + fabsf(p.gy);
      const float calm = 2.0f * g * p.dt + hd->out * (shape.nx + shape.ny) + 4.0f;
      int fade = 256 - int(clampf(p.dt * 3.2f, 0.0f, 1.0f) * 256.0f);
      if (fade > 255) fade = 255;   // very short steps have to fade as well

      for (unsigned i = 0; i < n; i++) {
        const float x = px[i], y = py[i], hx = x - 0.5f, hy = y - 0.5f;
        const unsigned cx = unsigned(x), cy = unsigned(y), hxi = unsigned(hx), hyi = unsigned(hy);
        const float tx = x - cx, ty = y - cy, thx = hx - hxi, thy = hy - hyi;
        const float ox = vx[i], oy = vy[i];
        float jump = 0.0f;

        unsigned at = hyi * nx + cx;
        float w00 = (1.0f - tx) * (1.0f - thy), w10 = tx * (1.0f - thy), w01 = (1.0f - tx) * thy, w11 = tx * thy;
        float sum = w00 * wu[at] + w10 * wu[at + 1] + w01 * wu[at + nx] + w11 * wu[at + nx + 1];
        if (sum > 1e-4f) {
          float d = w00 * pu[at] + w10 * pu[at + 1] + w01 * pu[at + nx] + w11 * pu[at + nx + 1];
          if (sum < 0.9999f) d /= sum;
          vx[i] = flip * ox + d;
          jump += fabsf(vx[i] - ox);
        }
        at = cy * nx + hxi;
        w00 = (1.0f - thx) * (1.0f - ty); w10 = thx * (1.0f - ty); w01 = (1.0f - thx) * ty; w11 = thx * ty;
        sum = w00 * wv[at] + w10 * wv[at + 1] + w01 * wv[at + nx] + w11 * wv[at + nx + 1];
        if (sum > 1e-4f) {
          float d = w00 * pv[at] + w10 * pv[at + 1] + w01 * pv[at + nx] + w11 * pv[at + nx + 1];
          if (sum < 0.9999f) d /= sum;
          vy[i] = flip * oy + d;
          jump += fabsf(vy[i] - oy);
        }

        int f = (int(foam[i]) * fade) >> 8;
        if (jump > calm) f += int(clampf((jump - calm) * p.foamGain, 0.0f, 255.0f));
        foam[i] = f > 255 ? 255 : f;
      }
    }
};

}  // namespace tiltfluid
