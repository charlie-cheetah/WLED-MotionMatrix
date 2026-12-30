#pragma once
/*
 * An elastic mesh for small LED matrices: shining knots, joined by lines, in front of black. Its four corners are fixed to
 * the corners of the panel. It bends when the panel is moved, swings and comes to rest, and a tap on the case sends a bright shock wave through it.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * How it works: every knot has a weight and hangs on springs, on its neighbours and on its place in the mesh. The corners
 * never move, and near the rim the knots are held a little tighter, so the mesh bulges like a net that is tied up at its
 * corners. What would leave the panel lies against its edge. The knots move in three directions; what comes nearer is larger and brighter. The mesh feels what a real one on
 * the panel would: gravity, pushes, and being left behind when the panel is turned about any of its axes.
 *
 * A shock wave is a ring that runs outwards over the mesh. It lights up what it passes and throws it towards the viewer.
 *
 * Axes: x right, y DOWN, z AWAY from the viewer. Lengths are halves of the short side of the panel, so that all panels move
 * alike. The state survives between frames and holds no pointers, because WLED copies effect data with memcpy.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

#ifndef MESH_HOT
#define MESH_HOT
#endif

namespace tiltmesh {

constexpr uint32_t MAGIC    = 0x4D455331;
constexpr int      MAX_SIDE = 255;
constexpr int      FEWEST = 3, MOST = 12, LONGEST = 32;   // knots along the short and the long side
constexpr int      WAVES    = 4;        // at the same time
constexpr float    STEP     = 0.004f;   // seconds, the longest step of the solver
constexpr float    RUN      = 2.3f;     // how fast a wave runs
constexpr float    WIDE     = 0.17f;    // the front of a wave

struct Params {
  float dt     = 0.023f;   // seconds, scaled by the speed
  float speed  = 1.0f;     // what it was scaled by
  float gx = 0.0f, gy = 1.0f, gz = 0.0f;            // gravity in g, only which way is down
  float pushX = 0.0f, pushY = 0.0f, pushZ = 0.0f;   // what is felt on top of that because the panel is pushed, in g, same sign
  float turnX = 0.0f, turnY = 0.0f, turnZ = 0.0f;   // how the panel is being turned, rad/s, right-hand rule
  float soft   = 0.5f;     // 0..1 taut to loose
  float swing  = 0.5f;     // 0..1 how long it goes on swinging
  float line   = 0.08f;    // 0..1 how thick the lines are, 0 = only the knots
  bool  demo   = false;    // nobody holds the panel
  bool  taps   = true;     // off: no waves, not in the demo either. Those that are on their way go on
  float tap    = 0.0f;     // > 0: somebody tapped the case, 1 = normal
  float tapX = 0.0f, tapY = 0.0f;       // where, from the middle
  const uint32_t *colors = nullptr;     // 256 colours, 0xRRGGBB, from the top to the bottom
};

class Mesh {
  public:
    struct Knot { float x, y, z, u, v, w; };   // how far it is from its place, and its speed
    struct Wave { float x, y, r, power; };     // power 0 = none
    struct Header {
      uint32_t magic;
      uint16_t w, h;
      uint8_t  nx, ny;
      uint8_t  again;       // owned by the caller
      uint8_t  begun;
      uint16_t knocks;      // owned by the caller
      uint16_t tapped;      // number of waves so far
      uint32_t rng;
      uint32_t lastMs;      // owned by the caller
      float    stepMs;      // owned by the caller
      float    swell1, swell2;        // phases of the slow swell, radians
      float    wasX, wasY, wasZ;      // how it was being turned in the step before
      float    clock, wait, shove, side;   // of the demo
      Wave     wave[WAVES];
    };

    static bool   fits(int w, int h) { return w >= 8 && h >= 8 && w <= MAX_SIDE && h <= MAX_SIDE; }
    static size_t stateSize(int w, int h) {   // for the most knots, so that the slider needs no new memory
      if (!fits(w, h)) return 0;
      int nx, ny;
      knotsFor(w, h, MOST, nx, ny);
      return sizeof(Header) + size_t(nx) * ny * sizeof(Knot);
    }
    static size_t pictureSize(int w, int h) { return size_t(w) * h * 3; }

    // How many knots there are. Never so many that the lines run together
    static void knotsFor(int w, int h, int n, int &nx, int &ny) {
      const int s = w < h ? w : h, l = w < h ? h : w;
      if (n > s / 3 + 1) n = s / 3 + 1;
      n = n < FEWEST ? FEWEST : n > MOST ? MOST : n;
      int m = int(float(n - 1) * l / s + 0.5f) + 1;
      if (m > LONGEST) m = LONGEST;
      nx = w < h ? n : m; ny = w < h ? m : n;
    }

    Header *hd = nullptr;

    // Call on every frame, only if fits(). Returns true if the state is new. knots: along the short side
    bool attach(uint8_t *state, int w, int h, int knots, float, uint32_t seed) {
      hd    = reinterpret_cast<Header *>(state);
      _knot = reinterpret_cast<Knot *>(state + sizeof(Header));
      _w = w; _h = h;
      _half = 0.5f * (w < h ? w : h);
      _ex = 0.5f * (w - 1) / _half; _ey = 0.5f * (h - 1) / _half;   // from the middle of one LED in the corner to the other
      int nx, ny;
      knotsFor(w, h, knots, nx, ny);
      const bool fresh = hd->magic != MAGIC || hd->w != w || hd->h != h;
      if (fresh) {
        memset(hd, 0, sizeof(Header));
        hd->magic = MAGIC;
        hd->w = w; hd->h = h;
        hd->rng = seed | 1;
        hd->wait = 1.5f;
      }
      if (hd->nx != nx || hd->ny != ny) {   // another number of knots: it starts flat, waves go on
        hd->nx = nx; hd->ny = ny;
        memset(_knot, 0, size_t(nx) * ny * sizeof(Knot));
      }
      return fresh;
    }

    // Half of the panel, in the unit of all lengths here
    float halfWidth() const { return 0.5f * _w / _half; }
    float halfHeight() const { return 0.5f * _h / _half; }

    // Sends a wave from a place. The oldest one ends if there are too many
    void launch(float x, float y, float power) {
      int k = 0;
      for (int i = 0; i < WAVES; i++) {
        if (hd->wave[i].power <= 0.0f) { k = i; break; }
        if (hd->wave[i].r > hd->wave[k].r) k = i;
      }
      Wave &q = hd->wave[k];
      q.x = limit(x, -_ex, _ex); q.y = limit(y, -_ey, _ey); q.r = 0.0f;
      q.power = limit(power, 0.3f, 1.6f);
      hd->tapped++;
    }

    // playGame() of the usermod calls this when the third checkbox changes. Here that switches the taps, so nothing happens
    void again(float) {}

    // Sends a wave from any place
    void anywhere() { launch((rnd() * 2.0f - 1.0f) * _ex, (rnd() * 2.0f - 1.0f) * _ey, 1.0f); }

    // playGame() of the usermod calls this when there is no sensor
    void autopilot(Params &p) { p.demo = true; }

    MESH_HOT void step(const Params &p) {
      const float dt = limit(p.dt, 0.0005f, 0.08f), real = dt / limit(p.speed, 0.1f, 4.0f);
      float gx = number(p.gx, 2.0f), gy = number(p.gy, 2.0f), gz = number(p.gz, 2.0f);
      float px = number(p.pushX, 4.0f), py = number(p.pushY, 4.0f), pz = number(p.pushZ, 4.0f);
      float tx = number(p.turnX, 20.0f), ty = number(p.turnY, 20.0f), tz = number(p.turnZ, 20.0f);
      if (p.demo) act(p.taps, real, gx, gy, gz, px, py, pz, tx, ty, tz);
      if (p.taps && p.tap > 0.0f) launch(number(p.tapX, 100.0f), number(p.tapY, 100.0f), p.tap);

      const float soft = limit(p.soft, 0.0f, 1.0f);
      const float turns = 6.2832f * 3.2f * exp2f(-1.6f * soft), tight = turns * turns;   // how fast a knot swings on its own spring
      const float weight = 0.085f * exp2f(2.6f * soft) * tight;                          // 1 g
      const float slow = 0.7f * exp2f(3.5f * (1.0f - limit(p.swing, 0.0f, 1.0f)));       // friction, 1/s
      const int   nx = hd->nx, ny = hd->ny, few = nx < ny ? nx : ny;
      const float join = 2.6f * (few - 1) * (few - 1) / 49.0f;   // a mesh with more knots is as elastic as one with few

      // The hand works in real time, so in slow motion a push is as strong as ever
      const float hand = 1.6f * weight * real / dt;
      const float ax = gx * weight + px * hand, ay = gy * weight + py * hand, az = (gz * weight + pz * hand) * DEEP;

      // The panel is turned and the knots are left behind
      if (!hd->begun) { hd->wasX = tx; hd->wasY = ty; hd->wasZ = tz; hd->begun = 1; }
      const float dx = tx - hd->wasX, dy = ty - hd->wasY, dz = tz - hd->wasZ;
      hd->wasX = tx; hd->wasY = ty; hd->wasZ = tz;
      for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        Knot &k = _knot[j * nx + i];
        const float x = placeX(i), y = placeY(j);
        k.u += dz * y * LAG;
        k.v -= dz * x * LAG;
        k.w += (dy * x - dx * y) * LAG * 1.4f;
      }

      hd->swell1 += dt * 1.7f; if (hd->swell1 > 6.2831853f) hd->swell1 -= 6.2831853f;
      hd->swell2 += dt * 1.1f; if (hd->swell2 > 6.2831853f) hd->swell2 -= 6.2831853f;

      const int   n = int(dt / STEP) + 1;
      const float h = dt / n, lose = expf(-slow * h);
      for (int s = 0; s < n; s++) {
        for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
          Knot &k = _knot[j * nx + i];
          float a = 0.0f, b = 0.0f, c = 0.0f;
          auto pull = [&](const Knot &q) { a += q.x - k.x; b += q.y - k.y; c += q.z - k.z; };
          if (i > 0)      pull((&k)[-1]);
          if (i < nx - 1) pull((&k)[1]);
          if (j > 0)      pull((&k)[-nx]);
          if (j < ny - 1) pull((&k)[nx]);
          const float x = placeX(i), y = placeY(j);
          // the further it is pulled, the harder it pulls back
          const float home = hold(i, j) * (1.0f + 3.5f * (k.x * k.x + k.y * k.y + k.z * k.z));
          const float rest = SWELL * (sinf(2.2f * x + 1.3f * y - hd->swell1) + 0.7f * sinf(1.7f * y - 1.5f * x + hd->swell2));
          k.u += h * (ax + tight * (join * a - home * k.x));
          k.v += h * (ay + tight * (join * b - home * k.y));
          k.w += h * (az + tight * (join * c - home * (k.z - rest)));
        }
        for (int m = 0; m < WAVES; m++) if (hd->wave[m].power > 0.0f) ride(hd->wave[m], h);
        _knot[0] = _knot[nx - 1] = _knot[nx * (ny - 1)] = _knot[nx * ny - 1] = Knot();   // tied to the corners of the panel
        for (int i = 0; i < nx * ny; i++) {
          Knot &k = _knot[i];
          k.u = limit(k.u * lose, -30.0f, 30.0f); k.v = limit(k.v * lose, -30.0f, 30.0f); k.w = limit(k.w * lose, -30.0f, 30.0f);
          k.x = limit(k.x + h * k.u, -0.9f, 0.9f); k.y = limit(k.y + h * k.v, -0.9f, 0.9f); k.z = limit(k.z + h * k.w, -0.8f, 0.9f);
        }
      }
    }

    // The place of a knot on the panel, in pixels, and how large things are there. Never outside: the mesh lies against the edge
    float project(int i, int j, float &x, float &y) const {
      const Knot &k = _knot[j * hd->nx + i];
      const float s = 1.0f / (1.0f + VIEW * k.z);
      x = limit(0.5f * _w + (placeX(i) + k.x) * s * _half, 0.5f, _w - 0.5f);
      y = limit(0.5f * _h + (placeY(j) + k.y) * s * _half, 0.5f, _h - 0.5f);
      return s;
    }

    const Knot &knot(int i, int j) const { return _knot[j * hd->nx + i]; }
    float placeX(int i) const { return _ex * (2.0f * i / (hd->nx - 1) - 1.0f); }
    float placeY(int j) const { return _ey * (2.0f * j / (hd->ny - 1) - 1.0f); }

    // How brightly the waves light up a place of the mesh, 0..1
    float lit(float x, float y) const {
      float most = 0.0f;
      for (const Wave &q : hd->wave) {
        if (q.power <= 0.0f) continue;
        const float dx = x - q.x, dy = y - q.y, d = sqrtf(dx * dx + dy * dy) - q.r;
        if (d > WIDE * 2.0f || d < -1.1f) continue;
        const float e = d > 0.0f ? d / (WIDE * 0.6f) : d / (WIDE * 1.7f);   // steep in front, a tail behind
        const float v = expf(-e * e) * fading(q) * (q.power < 1.0f ? 0.6f + 0.4f * q.power : q.power);
        if (v > most) most = v;
      }
      return most < 1.0f ? most : 1.0f;
    }

    // picture: pictureSize() bytes, may hold anything
    MESH_HOT void render(const Params &p, uint8_t *picture) {
      _pic = picture;
      memset(_pic, 0, pictureSize(_w, _h));
      if (!p.colors) return;
      _waves = false;
      for (const Wave &q : hd->wave) if (q.power > 0.0f) _waves = true;
      const int   nx = hd->nx, ny = hd->ny;
      const float thick = _half > 20.0f ? _half / 32.0f : 0.625f;
      // From a hair to almost 5 pixels on 64 x 64, but there is always black left between two lines
      const float cell = 2.0f * _ex * _half / (nx - 1), bold = limit(p.line, 0.0f, 1.0f);
      const float half = bold > 0.0f ? limit(thick * (0.25f + 2.1f * bold), 0.2f, 0.3f * cell) : 0.0f;
      if (half > 0.0f) for (int j = 0; j < ny; j++) {
        for (int i = 0; i < nx; i++) {
          const End a = end(p, i, j);
          if (i < nx - 1) { const End b = end(p, i + 1, j); line(a, b, half * 0.5f * (a.scale + b.scale), 0.0f); }
          if (j < ny - 1) { const End b = end(p, i, j + 1); line(a, b, half * 0.5f * (a.scale + b.scale), 0.0f); }
        }
      }
      // Where there are many knots they are smaller, or they would touch
      float fat = limit(cell / (7.0f * thick), 0.5f, 1.0f) * thick * (half > 0.0f ? 1.15f : 1.6f);
      if (fat < 1.35f * half) fat = 1.35f * half;   // always thicker than the lines
      for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) {
        End a = end(p, i, j);
        a.light = a.light * 1.25f + 0.1f;
        line(a, a, fat * a.scale, half > 0.0f ? 0.75f : 0.6f);
      }
      const size_t all = pictureSize(_w, _h);
      for (size_t i = 0; i < all; i += 3) {   // what could hardly be seen is really off
        uint8_t *q = _pic + i;
        if (q[0] < FAINT && q[1] < FAINT && q[2] < FAINT) q[0] = q[1] = q[2] = 0;
      }
    }

    const uint8_t *pixel(int x, int y) const { return _pic + (y * _w + x) * 3; }

    // How far the mesh is bent on average, 0 = flat
    float bent() const {
      float s = 0.0f;
      const int n = hd->nx * hd->ny;
      for (int i = 0; i < n; i++) s += _knot[i].x * _knot[i].x + _knot[i].y * _knot[i].y + _knot[i].z * _knot[i].z;
      return sqrtf(s / n);
    }

  private:
    static constexpr float VIEW  = 0.75f;   // how much larger near things are
    static constexpr float DEEP  = 2.2f;    // away from the viewer less is seen of a movement, so it is larger
    static constexpr float LAG   = 1.6f;    // how much a turn counts, 1 = as in reality
    static constexpr float SWELL = 0.08f;   // even at rest it is not quite flat, so it is seen to have depth
    static constexpr float KICK  = 10.0f;   // how fast a wave throws the mesh towards the viewer
    static constexpr int   FAINT = 24;      // with the usual gamma of 2.2 an LED hardly glows below that

    struct End { float x, y, scale, light, r, g, b, px, py; };   // of a line: on the panel, colour, place in the mesh

    uint8_t *_pic = nullptr;
    Knot    *_knot = nullptr;
    int      _w = 0, _h = 0;
    float    _half = 1.0f, _ex = 1.0f, _ey = 1.0f;
    bool     _waves = false;

    static float limit(float v, float a, float b) { return v > a ? (v < b ? v : b) : a; }   // NAN becomes a
    static float number(float v, float most) { return v > -most ? (v < most ? v : v <= most * 1e6f ? most : 0.0f) : v >= -most * 1e6f ? -most : 0.0f; }

    float rnd() {   // 0..1
      hd->rng ^= hd->rng << 13; hd->rng ^= hd->rng >> 17; hd->rng ^= hd->rng << 5;
      return (hd->rng >> 8) * (1.0f / 16777216.0f);
    }

    // How tightly a knot is held in its place: at the rim three times as tightly as in the middle
    float hold(int i, int j) const {
      const int a = i < hd->nx - 1 - i ? i : hd->nx - 1 - i, b = j < hd->ny - 1 - j ? j : hd->ny - 1 - j;
      const int few = hd->nx < hd->ny ? hd->nx : hd->ny;
      const float e = 1.0f - 2.0f * (a < b ? a : b) / (few - 1);
      return 0.45f + 0.9f * e * e;
    }

    float fading(const Wave &q) const { return 1.0f / (1.0f + 0.25f * q.r); }

    // One step of a wave: it throws the knots that it passes towards the viewer and a little outwards
    void ride(Wave &q, float h) {
      const float push = KICK * q.power * fading(q) * RUN * h / (WIDE * 1.7725f);
      float far = 0.0f;
      for (int j = 0; j < hd->ny; j++) for (int i = 0; i < hd->nx; i++) {
        const float dx = placeX(i) - q.x, dy = placeY(j) - q.y, d = sqrtf(dx * dx + dy * dy), e = (d - q.r) / WIDE;
        if (d > far) far = d;
        if (e > 2.5f || e < -2.5f) continue;
        Knot &k = _knot[j * hd->nx + i];
        const float f = push * expf(-e * e), out = d > 0.05f ? 0.35f * f / d : 0.0f;
        k.w -= f;
        k.u += out * dx;
        k.v += out * dy;
      }
      q.r += RUN * h;
      if (q.r > far + 0.6f) q.power = 0.0f;   // it has left the mesh
    }

    // The demo: the panel is tilted slowly, shoved or twisted every few seconds, and tapped
    void act(bool taps, float real, float &gx, float &gy, float &gz, float &px, float &py, float &pz, float &tx, float &ty, float &tz) {
      hd->clock += real;
      if (hd->clock > 62.831853f) hd->clock -= 62.831853f;
      const float lean = 0.7f * sinf(hd->clock * 0.7f), back = 0.45f + 0.35f * sinf(hd->clock * 0.5f);
      gx = sinf(lean) * cosf(back); gy = cosf(lean) * cosf(back); gz = sinf(back);
      px = py = pz = tx = ty = tz = 0.0f;
      hd->wait -= real;
      if (hd->wait <= 0.0f) {
        hd->wait = 2.2f + 1.8f * rnd();
        if (taps && rnd() < 0.6f) anywhere();
        else { hd->shove = 0.25f; hd->side = 6.2832f * rnd(); }
      }
      if (hd->shove > 0.0f) {   // there and back
        const float s = sinf(hd->shove * 25.133f) * -1.4f;
        px = s * cosf(hd->side); py = s * sinf(hd->side); tz = 2.0f * s * sinf(hd->side * 3.0f);
        hd->shove -= real;
      }
    }

    End end(const Params &p, int i, int j) const {
      End e;
      const Knot &k = knot(i, j);
      e.scale = project(i, j, e.x, e.y);
      e.px = placeX(i); e.py = placeY(j);
      e.light = limit(0.74f - 0.9f * k.z, 0.45f, 1.0f);
      const uint32_t c = p.colors[int(limit(255.0f * j / (hd->ny - 1) - 130.0f * k.z, 0.0f, 255.0f))];
      e.r = float(c >> 16 & 255); e.g = float(c >> 8 & 255); e.b = float(c & 255);
      return e;
    }

    // A line with round ends, or a knot if both ends are the same. half: half its width. hot: how white its middle is
    MESH_HOT void line(const End &a, const End &b, float half, float hot) {
      const float dx = b.x - a.x, dy = b.y - a.y, l = dx * dx + dy * dy, inv = l > 1e-6f ? 1.0f / l : 0.0f;
      const float pad = half + 0.5f, pad2 = pad * pad, deep = 1.0f / half;
      const bool steep = fabsf(dy) > fabsf(dx);
      const float slope = steep ? dx / dy : dx != 0.0f ? dy / dx : 0.0f, wide = pad * sqrtf(1.0f + slope * slope);
      const float from = steep ? (a.y < b.y ? a.y : b.y) : (a.x < b.x ? a.x : b.x), to = steep ? (a.y < b.y ? b.y : a.y) : (a.x < b.x ? b.x : a.x);
      const int size = steep ? _h : _w, across = steep ? _w : _h;
      const int i0 = first(from - pad), i1 = last(to + pad, size);
      for (int i = i0; i <= i1; i++) {
        const float at = i + 0.5f, on = at < from ? from : at > to ? to : at;
        const float mid = steep ? a.x + (on - a.y) * slope : a.y + (on - a.x) * slope;
        const int j0 = first(mid - wide - 0.5f), j1 = last(mid + wide, across);
        if (j0 > j1) continue;
        // colour and wave change along the line, hardly across it
        const float s = steep ? limit((at - a.y) * dy * (1.0f + slope * slope) * inv, 0.0f, 1.0f) : limit((at - a.x) * dx * (1.0f + slope * slope) * inv, 0.0f, 1.0f);
        const float wave = _waves ? lit(a.px + (b.px - a.px) * s, a.py + (b.py - a.py) * s) : 0.0f;
        float light = a.light + (b.light - a.light) * s;
        light = limit(light + (1.0f - light) * wave * 1.5f, 0.0f, 1.0f);
        const float r = (a.r + (b.r - a.r) * s) * light, g = (a.g + (b.g - a.g) * s) * light, bl = (a.b + (b.b - a.b) * s) * light, white = 255.0f * light;
        for (int j = j0; j <= j1; j++) {
          const int x = steep ? j : i, y = steep ? i : j;
          const float ex = x + 0.5f - a.x, ey = y + 0.5f - a.y, t = limit((ex * dx + ey * dy) * inv, 0.0f, 1.0f);
          const float fx = ex - t * dx, fy = ey - t * dy, d2 = fx * fx + fy * fy;
          if (d2 >= pad2) continue;
          const float d = sqrtf(d2);
          const float cover = sqrtf(pad - d < 1.0f ? pad - d : 1.0f);   // allows for the gamma, or slanting lines would look like dots
          float w = hot > 0.0f ? hot * limit(1.2f - d * deep, 0.0f, 1.0f) : 0.0f;
          w = limit(w + wave * (0.3f + 0.65f * wave), 0.0f, 1.0f);   // a white front, a coloured tail
          uint8_t *q = _pic + (y * _w + x) * 3;
          brighter(q[0], (r + (white - r) * w) * cover);
          brighter(q[1], (g + (white - g) * w) * cover);
          brighter(q[2], (bl + (white - bl) * w) * cover);
        }
      }
    }

    static void brighter(uint8_t &q, float v) { const int i = int(v); if (i > q) q = uint8_t(i); }
    static int first(float v) { return v > 0.0f ? int(v) : 0; }
    static int last(float v, int n) { return v < 0.0f ? -1 : v < n - 1 ? int(v) : n - 1; }
};

}  // namespace tiltmesh
