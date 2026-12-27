#pragma once
/*
 * A blob of coloured jelly for small LED matrices: it sags, leans, bounces and wobbles after every movement.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test.
 *
 * The jelly is a real elastic body: a round net of 91 points and 150 triangles. Every triangle wants its own
 * shape and its own area back ("stable neo-Hookean" material, Smith, de Goes and Kim 2018), so the body can be
 * squashed flat or even folded over and still finds its way back. Bending and wobbling are not drawn, they
 * come out of that.
 *
 * What moves it: gravity along the panel, and every CHANGE of the readings. A push that is the same everywhere
 * would only carry a free body away, so a change also squeezes the body along its direction. A movement towards
 * or away from the viewer makes it swell and shrink.
 *
 * And the turning of the panel, from a gyroscope. When the panel turns under it, the jelly wants to stay as it was
 * in the room: it is left behind, twists, and is carried along bit by bit. When the panel stops, it swings on. In a
 * steady turn it is driven outwards. Tipping the panel squeezes it along the way it is tipped.
 *
 * Units: pixels and seconds, but the material is reckoned in radii of the resting blob. y grows DOWN, like the
 * screen. The state survives between frames and holds no pointers, because WLED copies effect data with memcpy.
 * The work area holds the finished picture and carries nothing over between frames.
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <initializer_list>

#ifndef GELLO_HOT
#define GELLO_HOT
#endif

namespace tiltgello {

constexpr uint32_t MAGIC   = 0x47454C31;
constexpr int      RINGS   = 5;
constexpr int      NODES   = 1 + 3 * RINGS * (RINGS + 1);   // 91: one in the middle, then 6, 12, 18 ...
constexpr int      TRIS    = 6 * RINGS * RINGS;             // 150
constexpr int      RIM     = 6 * RINGS;                     // points on the outline, the last ones
constexpr float    STILL_G = 0.09f;    // smaller tilts do not pull: the sensor shows up to 0.08 g lying flat
constexpr float    QUIET_G = 0.008f;   // smaller changes are noise
constexpr float    FIRM    = 8.0f;     // how much harder it is to change the area than the shape
constexpr float    LEAST_FIRM = 0.85f;  // softer than this, in units of its own weight, it would be a puddle
constexpr float    FOLDED  = 0.5f;     // seconds that a part may stay folded over before the whole body helps
constexpr float    SYRUP   = 0.005f;   // seconds; takes the fine trembling out, the large wobble stays
constexpr float    GRIP    = 0.9f;     // friction at the edge of the panel
constexpr float    CLING   = 75.0f;    // how hard a point clings to the edge it is pressed against, in units of its own weight. Without this
                                       // the round blob would roll away at the smallest tilt; now it leans first
constexpr float    PLOP    = 8.0f;     // the same for the other edges: little enough to let it fall when the panel is turned over
constexpr float    CALMER  = 0.3f;     // standing up, a movement needs to squeeze it this much less: gravity already makes it swing
constexpr float    SINK    = 0.6f;     // pixels that it may reach beyond the edge, or the last row would look torn; tiny blobs less
constexpr float    QUIET_W = 0.02f;    // rad/s; slower turning is noise of the gyroscope
constexpr float    TWIST   = 6.0f;     // how much more its skin is left behind than its core when the panel is turned
constexpr float    PINCH   = 0.8f;     // how much a turn also squeezes it: twisting alone cannot be seen on something round
constexpr float    FASTEST = 12.0f;    // rad/s, two turns per second; nobody turns a panel faster
constexpr float    TIP     = 2.6f;     // how much tipping squeezes it, in radii per second
constexpr unsigned MAX_STEPS = 24;

struct Params {
  float dt     = 0.0f;   // seconds, scaled by speed
  float real   = 0.0f;   // the same unscaled: movements of the hand go by real time. 0 = dt
  float gx     = 0.0f, gy = 0.0f;   // pull along the panel, in g
  float gz     = 0.0f;   // reading across the panel, in g; only its changes matter
  float wx     = 0.0f, wy = 0.0f, wz = 0.0f;   // how the panel is turned, rad/s about x, y (down) and z (into the panel): wz > 0 is clockwise. 0 = not known
  float force  = 500.0f; // pixels/s^2 for 1 g
  float radius = 17.0f;  // of the blob at rest, pixels, from radiusFor()
  float soft   = 0.5f;   // 0 = firm, 1 = very soft
  float wobble = 0.65f;   // 0 = hardly any, 1 = strong and long
};

class Gello {
  public:
    struct Node { float x, y, u, v; };
    struct Tri  { uint8_t a, b, c, spare; float area, m00, m01, m10, m11; };   // corners, and the inverse of its resting shape
    struct Header {
      uint32_t magic;
      uint16_t w, h;
      uint32_t rng;
      uint32_t lastMs;      // owned by the caller
      float    stepMs;      // owned by the caller
      float    nextShow;    // owned by the caller
      uint32_t again;       // owned by the caller
      float    radius;      // follows the wanted one
      float    slowX, slowY, slowZ;   // the readings without fast changes
      float    turned;      // how fast the panel was turning on the last frame
      float    tipX, tipY;  // the same for tipping, compressed: 0..1 long
      float    puff, puffV; // how much it is swollen, and how fast that changes
      float    upX, upY;    // where the light comes from: away from gravity, follows with a delay
      float    folded;      // seconds that some triangle has been folded over
      float    hue;         // 0..256, the colours wander slowly
      uint16_t mended;      // how often it had to be made new, for the tests
      bool     awake;       // has it seen a reading yet?
    };
    struct Pixel { uint8_t cover, hue, light, shine; };   // shine: white on top of the colour
    struct Look  { float x, y, cover, hue, bright, nx, ny; };   // of a point: as it is painted, and which way its surface faces

    static size_t stateSize() { return sizeof(Header) + NODES * sizeof(Node) + NODES * sizeof(float) + TRIS * sizeof(Tri); }
    static size_t workSize(unsigned w, unsigned h) { return size_t(w) * h * sizeof(Pixel) + (NODES + RIM) * sizeof(Look); }

    // How large a blob is, in pixels, for a size of 0..1
    static float radiusFor(unsigned w, unsigned h, float size) {
      const float shorter = w < h ? w : h, even = sqrtf(float(w) * h);
      const float base = even < 1.3f * shorter ? even : 1.3f * shorter;
      float r = base * (0.13f + 0.27f * size);
      if (r > 0.42f * shorter) r = 0.42f * shorter;
      const float tiny = between(0.5f * shorter, 0.7f, 1.8f);
      return r > tiny ? r : tiny;
    }

    Header *hd = nullptr;
    Node   *node = nullptr;
    Pixel  *pixel = nullptr;   // the picture, filled by render()

    // Call on every frame. Returns true if the state was new and has been set up.
    bool attach(uint8_t *state, uint8_t *work, unsigned w, unsigned h, float radius, uint32_t seed) {
      hd      = reinterpret_cast<Header *>(state);
      node    = reinterpret_cast<Node *>(state + sizeof(Header));
      lighter = reinterpret_cast<float *>(state + sizeof(Header) + NODES * sizeof(Node));
      tri     = reinterpret_cast<Tri *>(state + sizeof(Header) + NODES * (sizeof(Node) + sizeof(float)));
      pixel   = reinterpret_cast<Pixel *>(work);
      look    = reinterpret_cast<Look *>(work + size_t(w) * h * sizeof(Pixel));
      if (hd->magic == MAGIC && hd->w == w && hd->h == h) return false;
      memset(state, 0, stateSize());
      hd->magic = MAGIC;
      hd->w = w; hd->h = h;
      hd->rng = seed | 1;
      hd->radius = radius;
      hd->upY = -1.0f;
      hd->hue = rnd() * 256.0f;
      weave();
      form(w * 0.5f, h * 0.5f);
      return true;
    }

    // Pokes it with a finger from a random side
    void poke() {
      const float a = 6.2831853f * rnd(), c = cosf(a), s = sinf(a), hard = 11.0f * hd->radius;
      float mx, my, x0, y0;
      middle(x0, y0, mx, my);
      for (int i = 0; i < NODES; i++) {
        Node &n = node[i];
        const float rx = (n.x - x0) / hd->radius, ry = (n.y - y0) / hd->radius;
        const float near = rx * c + ry * s;                     // 1 where the finger hits
        const float in = near > 0.0f ? near * near : 0.0f;
        n.u += hard * (-c * in + hd->upX * 0.25f);
        n.v += hard * (-s * in + hd->upY * 0.25f);
      }
      hd->puffV += 1.2f;
    }

    GELLO_HOT void step(const Params &p) {
      const float dt = between(p.dt, 0.001f, 0.1f), real = p.real > 0.0f ? between(p.real, 0.001f, 0.1f) : dt;
      const float soft = between(p.soft, 0.0f, 1.0f), wobble = between(p.wobble, 0.0f, 1.0f);
      const float force = between(p.force, 0.0f, 20000.0f);
      float gx = p.gx, gy = p.gy, gz = p.gz;
      if (!(gx > -8.0f && gx < 8.0f) || !(gy > -8.0f && gy < 8.0f) || !(gz > -8.0f && gz < 8.0f)) { gx = hd->slowX; gy = hd->slowY; gz = hd->slowZ; }   // broken input

      hd->radius += (between(p.radius, 0.7f, 200.0f) - hd->radius) * (dt * 4.0f);
      const float R = hd->radius;
      // In slow motion a movement of the hand is still nearly as strong, although it lasts only a moment of the jelly's time
      const float hand = dt < real ? sqrtf(dt * real) : dt;
      hd->hue += dt * 7.0f;
      if (hd->hue >= 256.0f) hd->hue -= 256.0f;

      // what is steady in the readings is gravity, the rest is a movement
      if (!hd->awake) { hd->slowX = gx; hd->slowY = gy; hd->slowZ = gz; hd->awake = true; }
      const float follow = real * 4.5f;
      hd->slowX += (gx - hd->slowX) * follow; hd->slowY += (gy - hd->slowY) * follow; hd->slowZ += (gz - hd->slowZ) * follow;
      float fx = gx - hd->slowX, fy = gy - hd->slowY, fz = gz - hd->slowZ;
      const float fast = sqrtf(fx * fx + fy * fy);
      // the noise of the sensor must not make it tremble for ever
      const float sure = between((fast - QUIET_G) / QUIET_G, 0.0f, 1.0f);
      gx = hd->slowX + fx * sure; gy = hd->slowY + fy * sure;
      // small movements count much, hard ones not much more: the panel is often moved gently, but must survive a shake
      // Lying flat nothing else moves it, so there the smallest ones have to count more
      const float lean = between(sqrtf(hd->slowX * hd->slowX + hd->slowY * hd->slowY), 0.0f, 1.0f), ease = 0.03f + 0.12f * lean;
      const float gain = fast > QUIET_G ? (fast - QUIET_G) / (fast * (ease + fast)) * wobble : 0.0f;
      fx *= gain; fy *= gain;   // now below 1 long
      const float jump = fabsf(fz) - QUIET_G;
      const float felt = jump > 0.0f ? (fz > 0.0f ? jump : -jump) / ((lean > 0.5f ? 0.3f : 0.1f + 0.4f * lean) + jump) * wobble : 0.0f;

      const float g = sqrtf(gx * gx + gy * gy);
      const float pull = g > STILL_G ? force * ((g < 1.6f ? g : 1.6f) - STILL_G) / (1.0f - STILL_G) / g : 0.0f;
      const float ax = gx * pull, ay = gy * pull;
      // left, right, top and bottom edge
      const float cling[4] = { clings(-gx, g, pull), clings(gx, g, pull), clings(-gy, g, pull), clings(gy, g, pull) };
      if (g > STILL_G) turnLight(-gx / g, -gy / g, dt * 5.0f * between((g - STILL_G) * 4.0f, 0.0f, 1.0f));   // starts softly, as the pull does

      // the swelling is a spring of its own
      hd->puffV += (-190.0f * hd->puff - (9.0f - 6.0f * wobble) * hd->puffV) * dt + 34.0f * felt * hand;
      hd->puff  += hd->puffV * dt;
      hd->puff   = between(hd->puff, -0.22f, 0.22f);

      // Shear stiffness in radii^2/s^2. A small blob is firmer, so that every size sags alike
      const float length = hd->w > hd->h ? hd->w : hd->h;
      const float give = 1.0f - soft;
      float mu = (13.0f + 110.0f * give * give) * between(0.27f * length / R, 0.6f, 4.0f);
      const float carries = LEAST_FIRM * force / R;
      if (mu < carries) mu = carries;
      // as many small steps as the stiffness needs
      constexpr float LONGEST = 0.42f / RINGS;
      float need = dt * sqrtf(mu * (FIRM + 2.0f)) / LONGEST;
      if (need > MAX_STEPS) { mu *= (MAX_STEPS / need) * (MAX_STEPS / need); need = MAX_STEPS; }
      const int   steps = int(need) + 1;
      const float d = dt / steps;

      const float w = turn(p, dt, real, hand, wobble, g);
      settle(dt, g, wobble);
      // standing up, gravity already swings with every movement; lying flat this is all there is
      squeeze(fx, fy, force * (1.0f - CALMER * between(g, 0.0f, 1.0f)), hand);
      // friction holds it against a slow turn, a fast one drives it outwards
      float x0, y0, u0, v0;
      middle(x0, y0, u0, v0);
      const float rx = x0 - hd->w * 0.5f, ry = y0 - hd->h * 0.5f, outwards = w * w * sqrtf(rx * rx + ry * ry), hold = STILL_G * force;
      float far = outwards > hold ? w * w * (1.0f - hold / outwards) : 0.0f;
      const float most = 1.6f * force / (0.5f * length);   // not harder than gravity pulls, at the edge
      if (far > most) far = most;
      const float size = R * (1.0f + hd->puff);
      for (int s = 0; s < steps; s++) {
        strain(mu, size, d);
        advance(ax, ay, d, cling, w, far);
      }
      unfold(dt);
      if (!sound()) mend();
    }

    // Fills pixel[]
    GELLO_HOT void render(bool stretch = true) {
      memset(pixel, 0, size_t(hd->w) * hd->h * sizeof(Pixel));
      // slopes of the surface and the stretching, from the triangles around every point
      float share[NODES];
      for (int i = 0; i < NODES; i++) { look[i].nx = look[i].ny = look[i].bright = 0.0f; share[i] = 0.0f; }
      const float inv = 1.0f / hd->radius;
      for (int t = 0; t < TRIS; t++) {
        const Tri &q = tri[t];
        float f00, f01, f10, f11;
        shape(q, inv, f00, f01, f10, f11);
        const float area = f00 * f11 - f01 * f10;
        for (int k : { q.a, q.b, q.c }) {
          float mx, my;
          home(k, mx, my);
          look[k].nx += f11 * mx - f10 * my;
          look[k].ny += f00 * my - f01 * mx;
          look[k].bright += area;
          share[k] += 1.0f;
        }
      }
      for (int i = 0; i < NODES; i++) {
        const float part = 1.0f / share[i];
        Look &l = look[i];
        float mx, my;
        home(i, mx, my);
        l.x = node[i].x; l.y = node[i].y;
        l.nx *= part; l.ny *= part;
        const float wide = between(l.bright * part, 0.4f, 1.8f) - 1.0f;
        const float squeezed = sqrtf(l.nx * l.nx + l.ny * l.ny) - sqrtf(mx * mx + my * my);
        // the colours lie in the jelly in bent layers, so its bending can be seen
        l.hue = hd->hue + 78.0f * my + 26.0f * mx + 30.0f * (mx * mx - my * my);
        if (stretch) l.hue += 60.0f * between(squeezed, -0.6f, 0.6f);
        l.bright = 1.0f - 0.45f * wide;
        l.cover = 1.0f;
      }
      // the outline is one pixel soft: the last ring goes half a pixel in, and one more half a pixel out
      constexpr int FIRST = NODES - RIM;
      for (int i = 0; i < RIM; i++) {
        const Node &before = node[FIRST + (i + RIM - 1) % RIM], &after = node[FIRST + (i + 1) % RIM];
        float ox = after.y - before.y, oy = before.x - after.x;
        const float l = sqrtf(ox * ox + oy * oy);
        if (l > 1e-4f) { ox *= 0.5f / l; oy *= 0.5f / l; } else ox = oy = 0.0f;
        Look &in = look[FIRST + i], &out = look[NODES + i];
        out = in;
        out.x += ox; out.y += oy; out.cover = 0.0f;
        in.x  -= ox; in.y  -= oy;
      }
      for (int t = 0; t < TRIS; t++) paint(look[tri[t].a], look[tri[t].b], look[tri[t].c]);
      for (int i = 0; i < RIM; i++) {
        const int j = (i + 1) % RIM;
        paint(look[FIRST + i], look[NODES + i], look[NODES + j]);
        paint(look[FIRST + i], look[NODES + j], look[FIRST + j]);
      }
    }

    // Middle of the blob and its speed
    void middle(float &x, float &y, float &u, float &v) const {
      x = y = u = v = 0.0f;
      float all = 0.0f;
      for (int i = 0; i < NODES; i++) {
        const float m = 1.0f / lighter[i];
        x += m * node[i].x; y += m * node[i].y; u += m * node[i].u; v += m * node[i].v;
        all += m;
      }
      x /= all; y /= all; u /= all; v /= all;
    }

    // Smallest and largest area of a triangle, 1 = as at rest, below 0 = folded over
    void areas(float &least, float &most) const {
      least = 1e9f; most = -1e9f;
      for (int t = 0; t < TRIS; t++) {
        float a, b, c, e;
        shape(tri[t], 1.0f / hd->radius, a, b, c, e);
        const float j = a * e - b * c;
        if (j < least) least = j;
        if (j > most)  most = j;
      }
    }

  private:
    Look  *look = nullptr;
    float *lighter = nullptr;   // 1 / mass of every point
    Tri   *tri = nullptr;

    static float between(float a, float lo, float hi) { return a > lo ? a < hi ? a : hi : lo; }   // NaN becomes lo

    float rnd() {   // 0..1, xorshift32
      uint32_t r = hd->rng;
      r ^= r << 13; r ^= r >> 17; r ^= r << 5;
      hd->rng = r;
      return (r >> 8) * (1.0f / 16777216.0f);
    }

    // Number of the first point of a ring
    static int ringStart(int k) { return k ? 1 + 3 * k * (k - 1) : 0; }
    static int at(int k, int i) { return k ? ringStart(k) + i % (6 * k) : 0; }

    // Where a point lies in a round blob of radius 1. The angles come from a table, because this is asked for in every frame
    void home(int i, float &x, float &y) const {
      static float place[NODES][2];
      static bool  known = false;
      if (!known) {
        place[0][0] = place[0][1] = 0.0f;
        for (int k = 1, n = 1; k <= RINGS; k++) for (int j = 0; j < 6 * k; j++, n++) {
          const float a = 6.2831853f * j / (6 * k);
          place[n][0] = cosf(a) * k / RINGS; place[n][1] = sinf(a) * k / RINGS;
        }
        known = true;
      }
      x = place[i][0]; y = place[i][1];
    }

    // The net
    void weave() {
      int t = 0;
      for (int k = 1; k <= RINGS; k++) for (int s = 0; s < 6; s++) for (int j = 0; j < k; j++) {
        knot(t++, at(k, s * k + j), at(k, s * k + j + 1), at(k - 1, s * (k - 1) + j));
        if (j < k - 1) knot(t++, at(k - 1, s * (k - 1) + j), at(k, s * k + j + 1), at(k - 1, s * (k - 1) + j + 1));
      }
      for (int i = 0; i < NODES; i++) lighter[i] = 1.0f / lighter[i];
    }
    void knot(int t, int a, int b, int c) {
      float ax, ay, bx, by, cx, cy;
      home(a, ax, ay); home(b, bx, by); home(c, cx, cy);
      const float d00 = bx - ax, d10 = by - ay, d01 = cx - ax, d11 = cy - ay, det = d00 * d11 - d01 * d10;
      Tri &q = tri[t];
      q.a = a; q.b = b; q.c = c;
      q.area = 0.5f * fabsf(det);
      q.m00 = d11 / det; q.m01 = -d01 / det; q.m10 = -d10 / det; q.m11 = d00 / det;
      for (int k : { a, b, c }) lighter[k] += q.area / 3.0f;   // the mass for now
    }

    // A round blob at rest
    void form(float x, float y) {
      const float R = hd->radius;
      x = R < hd->w * 0.5f ? between(x, R, hd->w - R) : hd->w * 0.5f;
      y = R < hd->h * 0.5f ? between(y, R, hd->h - R) : hd->h * 0.5f;
      for (int i = 0; i < NODES; i++) {
        float mx, my;
        home(i, mx, my);
        node[i] = { x + mx * R, y + my * R, 0.0f, 0.0f };
      }
    }

    // How a triangle is bent now, compared to its resting shape
    void shape(const Tri &q, float inv, float &f00, float &f01, float &f10, float &f11) const {
      const Node &a = node[q.a], &b = node[q.b], &c = node[q.c];
      const float d00 = (b.x - a.x) * inv, d10 = (b.y - a.y) * inv, d01 = (c.x - a.x) * inv, d11 = (c.y - a.y) * inv;
      f00 = d00 * q.m00 + d01 * q.m10; f01 = d00 * q.m01 + d01 * q.m11;
      f10 = d10 * q.m00 + d11 * q.m10; f11 = d10 * q.m01 + d11 * q.m11;
    }

    // The jelly pulls itself back into shape
    GELLO_HOT void strain(float mu, float size, float d) {
      const float inv = 1.0f / size, firm = FIRM, push = mu * size * d;
      for (int t = 0; t < TRIS; t++) {
        const Tri &q = tri[t];
        Node &a = node[q.a], &b = node[q.b], &c = node[q.c];
        const float d00 = (b.x - a.x) * inv, d10 = (b.y - a.y) * inv, d01 = (c.x - a.x) * inv, d11 = (c.y - a.y) * inv;
        const float f00 = d00 * q.m00 + d01 * q.m10, f01 = d00 * q.m01 + d01 * q.m11;
        const float f10 = d10 * q.m00 + d11 * q.m10, f11 = d10 * q.m01 + d11 * q.m11;
        // how fast it is being bent, without its turning
        const float e00 = (b.u - a.u) * inv, e10 = (b.v - a.v) * inv, e01 = (c.u - a.u) * inv, e11 = (c.v - a.v) * inv;
        const float r00 = e00 * q.m00 + e01 * q.m10 + spin * f10, r01 = e00 * q.m01 + e01 * q.m11 + spin * f11;
        const float r10 = e10 * q.m00 + e11 * q.m10 - spin * f00, r11 = e10 * q.m01 + e11 * q.m11 - spin * f01;
        const float s = firm * (f00 * f11 - f01 * f10 - 1.0f) - 1.0f;
        const float p00 = f00 + s * f11 + SYRUP * r00, p01 = f01 - s * f10 + SYRUP * r01;
        const float p10 = f10 - s * f01 + SYRUP * r10, p11 = f11 + s * f00 + SYRUP * r11;
        const float k = -q.area * push;
        const float bx = k * (p00 * q.m00 + p01 * q.m01), by = k * (p10 * q.m00 + p11 * q.m01);
        const float cx = k * (p00 * q.m10 + p01 * q.m11), cy = k * (p10 * q.m10 + p11 * q.m11);
        const float la = lighter[q.a], lb = lighter[q.b], lc = lighter[q.c];
        b.u += bx * lb; b.v += by * lb;
        c.u += cx * lc; c.v += cy * lc;
        a.u -= (bx + cx) * la; a.v -= (by + cy) * la;
      }
    }

    // w: how fast the panel turns, far: how hard that drives everything away from its middle
    void advance(float ax, float ay, float d, const float cling[4], float w, float far) {
      const float midX = hd->w * 0.5f, midY = hd->h * 0.5f;
      const float most = 28.0f * hd->radius, sink = sinks(), x1 = hd->w + sink, y1 = hd->h + sink;
      for (int i = 0; i < NODES; i++) {
        Node &n = node[i];
        const float bu = ax + far * (n.x - midX) + 2.0f * w * n.v, bv = ay + far * (n.y - midY) - 2.0f * w * n.u;   // seen from a turning panel, ways are bent
        n.u = limit(n.u + bu * d, most); n.v = limit(n.v + bv * d, most);
        if (i >= NODES - RIM) {   // only the skin clings, or a squashed blob would stay flat for ever
          if (n.x <= -sink)   stick( n.u, n.u, n.v, cling[0] * d);
          else if (n.x >= x1) stick(-n.u, n.u, n.v, cling[1] * d);
          if (n.y <= -sink)   stick( n.v, n.v, n.u, cling[2] * d);
          else if (n.y >= y1) stick(-n.v, n.v, n.u, cling[3] * d);
        }
        n.x += n.u * d; n.y += n.v * d;
        edge(n.x, n.u, n.v, -sink, x1);
        edge(n.y, n.v, n.u, -sink, y1);
      }
    }
    float sinks() const { return hd->radius < 4.0f ? 0.15f * hd->radius : SINK; }
    static float limit(float a, float most) { return a > most ? most : a < -most ? -most : a; }

    // The edge of the panel stops a point and holds it against sliding
    static void edge(float &x, float &into, float &along, float lo, float hi) {
      float hit;
      if (x < lo)      { x = lo; hit = -into; }
      else if (x > hi) { x = hi; hit = into; }
      else return;
      if (hit <= 0.0f) return;
      into = 0.0f;
      brake(along, GRIP * hit);
    }
    static void brake(float &speed, float by) { speed = speed > by ? speed - by : speed < -by ? speed + by : 0.0f; }

    // A point that lies on the edge does not leave it for a weak pull
    static void stick(float away, float &out, float &along, float cling) {
      if (away < 0.0f || away > cling) return;
      out = 0.0f;
      brake(along, GRIP * (cling - away));
    }
    // to: gravity towards this edge, in g. Result in pixels/s^2
    static float clings(float to, float g, float pull) { return pull * (PLOP * g + (to > 0.0f ? CLING * to * to / (g + 0.01f) : 0.0f)); }

    // Slows down the wobbling, but not the way of the blob as a whole
    float spin = 0.0f;
    void settle(float dt, float g, float wobble) {
      float x0, y0, u0, v0, turn = 0.0f, inertia = 1e-6f;
      middle(x0, y0, u0, v0);
      for (int i = 0; i < NODES; i++) {
        const float m = 1.0f / lighter[i], rx = node[i].x - x0, ry = node[i].y - y0;
        turn += m * (rx * node[i].v - ry * node[i].u);
        inertia += m * (rx * rx + ry * ry);
      }
      spin = turn / inertia;
      const float left = 1.0f - wobble, keep = 1.0f / (1.0f + (0.8f + 10.0f * left * left * left) * dt);
      // lying flat it sticks to the panel
      const float flat = g < 0.25f ? 1.0f - g * 4.0f : 0.0f, carry = 1.0f / (1.0f + (0.5f + 5.0f * flat) * dt), turning = 1.0f / (1.0f + (1.5f + 4.0f * flat) * dt);
      for (int i = 0; i < NODES; i++) {
        Node &n = node[i];
        const float ru = -spin * (n.y - y0), rv = spin * (n.x - x0);
        n.u = u0 * carry + ru * turning + (n.u - u0 - ru) * keep;
        n.v = v0 * carry + rv * turning + (n.v - v0 - rv) * keep;
      }
      spin *= turning;
    }

    // A movement of the panel shakes the jelly: its skin lags behind its core, and it is squeezed along the movement
    void squeeze(float fx, float fy, float force, float dt) {
      const float f = sqrtf(fx * fx + fy * fy);
      if (f <= 0.0f) return;
      const float cx = fx / f, cy = fy / f, much = 2.6f * force * dt;
      for (int i = 0; i < NODES; i++) {
        float mx, my;
        home(i, mx, my);
        // by where the point is now, the blob may have rolled over
        const float r2 = mx * mx + my * my;
        const float lag = much * (2.0f * r2 - 1.0f);   // nothing on average, so that it stays where it is
        node[i].u += fx * lag; node[i].v += fy * lag;
      }
      float x0, y0, u0, v0;
      middle(x0, y0, u0, v0);
      const float inv = 1.0f / hd->radius;
      for (int i = 0; i < NODES; i++) {
        const float rx = (node[i].x - x0) * inv, ry = (node[i].y - y0) * inv, along = rx * cx + ry * cy, beside = ry * cx - rx * cy;
        const float in = much * f;
        node[i].u += in * (-along * cx - beside * cy);
        node[i].v += in * (-along * cy + beside * cx);
      }
    }

    // The panel is turned or tipped. Only the change of its speed is a push, so nothing adds up over time.
    // Returns how fast it turns, in the time of the jelly
    float turn(const Params &p, float dt, float real, float hand, float wobble, float g) {
      const float slow = hand / dt;   // in slow motion the panel turns faster than the jelly can follow
      float w = hd->turned;
      if (p.wz > -40.0f && p.wz < 40.0f) w = limit(quiet(p.wz) * slow, FASTEST);
      const float dw = w - hd->turned;
      hd->turned = w;
      if (dw != 0.0f) {
        float x0, y0, u0, v0;
        middle(x0, y0, u0, v0);
        const float midX = hd->w * 0.5f, midY = hd->h * 0.5f, inner = wobble * dw * (dt / real), twist = TWIST * inner, pinch = PINCH * inner;
        for (int i = 0; i < NODES; i++) {
          Node &n = node[i];
          float mx, my;
          home(i, mx, my);
          const float rx = n.x - x0, ry = n.y - y0, lag = twist * (1.5f * (mx * mx + my * my) - 1.0f);   // no turning on average
          const float along = pinch * (rx * hd->upX + ry * hd->upY), beside = pinch * (ry * hd->upX - rx * hd->upY);
          n.u += dw * (n.y - midY) + lag * ry - beside * hd->upX + along * hd->upY;   // squeezed along the diagonal, so that both ways round are mirror images
          n.v -= dw * (n.x - midX) + lag * rx + beside * hd->upY + along * hd->upX;
        }
      }
      // tipping: which side of the panel goes down when it lies flat. Slow movements count much, fast ones not much more
      if (p.wx > -40.0f && p.wx < 40.0f && p.wy > -40.0f && p.wy < 40.0f) {
        const float tx = -p.wy, ty = p.wx, l = sqrtf(tx * tx + ty * ty), k = l > QUIET_W ? (l - QUIET_W) / (l * (0.25f + l)) : 0.0f;
        const float sx = tx * k - hd->tipX, sy = ty * k - hd->tipY;
        hd->tipX += sx; hd->tipY += sy;
        squeeze(sx, sy, TIP * hd->radius * wobble * (1.0f - CALMER * between(g, 0.0f, 1.0f)), 1.0f / 2.6f);
      }
      return w;
    }
    static float quiet(float w) { return w > QUIET_W ? w - QUIET_W : w < -QUIET_W ? w + QUIET_W : 0.0f; }

    void turnLight(float toX, float toY, float follow) {
      if (follow > 0.5f) follow = 0.5f;
      const float turn = hd->upX * toY - hd->upY * toX < 0.0f ? -1.0f : 1.0f;
      const bool  behind = hd->upX * toX + hd->upY * toY < 0.0f;   // more than a quarter turn: first a quarter
      const float nx = hd->upX + ((behind ? -hd->upY * turn : toX) - hd->upX) * follow;
      const float ny = hd->upY + ((behind ?  hd->upX * turn : toY) - hd->upY) * follow;
      const float l = 1.0f / sqrtf(nx * nx + ny * ny);   // the two are never opposite, so this is not 0
      hd->upX = nx * l; hd->upY = ny * l;
    }

    // A triangle that lies folded over between others can get stuck. Then every point is also drawn to where it
    // would be in a round blob at this place, turned like this one
    void unfold(float dt) {
      float least, most;
      areas(least, most);
      // once begun, the help goes on for a while: stopped at the first good moment, the fold came back again and again
      if (least > 0.27f && (hd->folded < FOLDED || hd->folded > FOLDED + 0.4f)) { hd->folded = 0.0f; return; }
      hd->folded += dt;
      if (hd->folded < FOLDED) return;
      float x0, y0, u0, v0, c = 1e-6f, s = 0.0f;
      middle(x0, y0, u0, v0);
      for (int i = 0; i < NODES; i++) {
        float mx, my;
        home(i, mx, my);
        const float rx = node[i].x - x0, ry = node[i].y - y0;
        c += rx * mx + ry * my; s += ry * mx - rx * my;
      }
      const float l = hd->radius / sqrtf(c * c + s * s), pull = between(16.0f * dt, 0.0f, 0.5f), sink = sinks();
      c *= l; s *= l;
      for (int i = 0; i < NODES; i++) {
        float mx, my;
        home(i, mx, my);
        node[i].x += (x0 + c * mx - s * my - node[i].x) * pull;
        node[i].y += (y0 + s * mx + c * my - node[i].y) * pull;
        node[i].x = between(node[i].x, -sink, hd->w + sink);
        node[i].y = between(node[i].y, -sink, hd->h + sink);
      }
    }

    // Damaged data?
    bool sound() const {
      float sum = fabsf(hd->radius) + fabsf(hd->hue) + fabsf(hd->slowX) + fabsf(hd->slowY) + fabsf(hd->slowZ)
                + fabsf(hd->puff) + fabsf(hd->puffV) + fabsf(hd->upX) + fabsf(hd->upY) + fabsf(hd->folded)
                + fabsf(hd->turned) + fabsf(hd->tipX) + fabsf(hd->tipY);
      for (int i = 0; i < NODES; i++) sum += fabsf(node[i].x) + fabsf(node[i].y) + fabsf(node[i].u) + fabsf(node[i].v);
      return sum < 1e9f;   // false also for NaN
    }
    void mend() {
      hd->radius = radiusFor(hd->w, hd->h, 0.5f);
      form(hd->w * 0.5f, hd->h * 0.5f);
      hd->puff = hd->puffV = hd->folded = hd->hue = hd->upX = hd->turned = hd->tipX = hd->tipY = 0.0f;
      hd->upY = -1.0f;
      hd->awake = false;
      hd->mended++;
    }

    // One triangle of the picture
    GELLO_HOT void paint(const Look &a, const Look &b, const Look &c) {
      const float det = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
      if (fabsf(det) < 1e-5f) return;
      const float inv = 1.0f / det;
      const float left = least(a.x, b.x, c.x), right = -least(-a.x, -b.x, -c.x), top = least(a.y, b.y, c.y), bottom = -least(-a.y, -b.y, -c.y);
      int x0 = int(left - 0.5f), x1 = int(right + 0.5f), y0 = int(top - 0.5f), y1 = int(bottom + 0.5f);
      if (x0 < 0) x0 = 0;
      if (y0 < 0) y0 = 0;
      if (x1 > hd->w - 1) x1 = hd->w - 1;
      if (y1 > hd->h - 1) y1 = hd->h - 1;
      const float bx = (c.y - a.y) * inv, by = -(c.x - a.x) * inv, cx = -(b.y - a.y) * inv, cy = (b.x - a.x) * inv;
      const float lx = (hd->upX * 0.8f - hd->upY * 0.6f), ly = (hd->upY * 0.8f + hd->upX * 0.6f);   // light from above, a little from the side
      for (int y = y0; y <= y1; y++) {
        const float oy = y + 0.5f - a.y;
        Pixel *to = pixel + size_t(y) * hd->w + x0;
        for (int x = x0; x <= x1; x++, to++) {
          const float ox = x + 0.5f - a.x, q = ox * bx + oy * by, r = ox * cx + oy * cy, p = 1.0f - q - r;
          if (q < -1e-3f || r < -1e-3f || p < -1e-3f) continue;
          const float cover = p * a.cover + q * b.cover + r * c.cover;
          const uint8_t much = cover >= 0.998f ? 255 : cover <= 0.0f ? 0 : uint8_t(cover * 255.0f);
          if (much < to->cover || !much) continue;
          const float nx = p * a.nx + q * b.nx + r * c.nx, ny = p * a.ny + q * b.ny + r * c.ny;
          const float n2 = nx * nx + ny * ny, up = nx * lx + ny * ly;
          // light shines through jelly: the side away from the lamp glows, the rim is a little darker
          float light = (0.88f - 0.12f * up - 0.14f * n2) * (p * a.bright + q * b.bright + r * c.bright);
          const float sx = nx - 0.58f * lx, sy = ny - 0.58f * ly;
          const float shine = 1.0f - (sx * sx + sy * sy) * 20.0f;   // and the lamp is mirrored on the wet skin
          to->cover = much;
          to->hue   = uint8_t(int(p * a.hue + q * b.hue + r * c.hue + 1024.0f));
          to->light = uint8_t(between(light, 0.2f, 1.0f) * 255.0f);
          to->shine = shine > 0.0f ? uint8_t(between(shine * 1.2f, 0.0f, 0.8f) * 255.0f) : 0;
        }
      }
    }
    static float least(float a, float b, float c) { return a < b ? (a < c ? a : c) : (b < c ? b : c); }
};

}  // namespace tiltgello
