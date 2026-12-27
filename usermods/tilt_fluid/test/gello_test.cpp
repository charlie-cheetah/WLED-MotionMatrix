// Checks of the jelly: it wobbles after every movement and comes to rest again, leans at a small tilt and goes to the side
// that is down at a large one, keeps its size, finds back into shape after any shake, and broken input does no harm.
// Argument 0-6 runs one part, none runs all. A second argument is the seed.
#include "../gello_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltgello;

static int bad = 0;
#define CHECK(ok, ...) do { if (!(ok)) { bad++; printf("BAD "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static float rf(float a, float b) { return a + (b - a) * (rand() / float(RAND_MAX)); }
static const float FPS = 1 / 43.0f;

struct Rig {
  int w, h; std::vector<uint32_t> state, work; Gello j; Params p; float X = 0, Y = 1, Z = 0, size, noise = 0, A = 0, B = 0, C = 0, wx = 0, wy = 0, wz = 0; bool turning = false;   // exact size, so that ASan sees overruns
  Rig(int w_ = 64, int h_ = 64, float size_ = 0.5f) : w(w_), h(h_), state(Gello::stateSize() / 4, 0xA5A5A5A5), work(Gello::workSize(w_, h_) / 4), size(size_) {
    p.radius = Gello::radiusFor(w, h, size); p.force = 500.0f * (w > h ? w : h) / 64;
  }
  bool attach(uint32_t seed = 5) { return j.attach((uint8_t *)state.data(), (uint8_t *)work.data(), w, h, p.radius, seed); }
  // the readings reach the effect smoothed
  void run(float secs, float gx, float gy, float gz = 0, float real = FPS, float speed = 1) {
    if (attach()) { X = gx; Y = gy; Z = gz; }
    for (float t = 0; t < secs - 1e-4f; t += real) {
      CHECK(!attach(), "state lost");
      for (uint32_t &x : work) x = 0x7FC00000;   // NaN: nothing may be left over from the frame before
      const float k = 1 - expf(-real / 0.016f);
      const float ox = X, oy = Y;
      X += (gx - X) * k; Y += (gy - Y) * k; Z += (gz - Z) * k;
      A += (wx - A) * k; B += (wy - B) * k; C += (wz - C) * k;
      // turning: the gyroscope feels what makes gravity come from another side
      if (turning) C = hypotf(X, Y) > 0.1f && hypotf(ox, oy) > 0.1f ? fmaxf(-18, fminf(18, -remainderf(atan2f(Y, X) - atan2f(oy, ox), 6.2831853f) / real)) : 0;
      p.wx = A + 0.7f * rf(-noise, noise); p.wy = B + 0.7f * rf(-noise, noise); p.wz = C + 0.7f * rf(-noise, noise);
      p.gx = X + rf(-noise, noise); p.gy = Y + rf(-noise, noise); p.gz = Z + rf(-noise, noise); p.dt = real * speed; p.real = real;
      j.step(p);
    }
  }
  void middle(float &x, float &y) const { float u, v; j.middle(x, y, u, v); }
  std::vector<float> places() const { std::vector<float> a; for (int i = 0; i < NODES; i++) { a.push_back(j.node[i].x); a.push_back(j.node[i].y); } return a; }
  float moved(const std::vector<float> &from) const { float m = 0; const std::vector<float> now = places(); for (size_t i = 0; i < now.size(); i++) m = fmaxf(m, fabsf(now[i] - from[i])); return m; }
  bool sane() const {
    for (int i = 0; i < NODES; i++) { const Gello::Node &n = j.node[i]; if (!(n.x >= -1 && n.x <= w + 1 && n.y >= -1 && n.y <= h + 1 && fabsf(n.u) < 1e5f && fabsf(n.v) < 1e5f)) return false; }
    return j.hd->hue >= 0 && j.hd->hue < 256 && fabsf(j.hd->puff) < 0.3f && fabsf(j.hd->upX * j.hd->upX + j.hd->upY * j.hd->upY - 1) < 0.01f;
  }
  float covered() { j.render(); float a = 0; for (int i = 0; i < w * h; i++) a += j.pixel[i].cover / 255.0f; return a; }
  int pieces() {
    j.render();
    std::vector<char> seen(w * h); std::vector<int> todo; int found = 0;
    for (int s = 0; s < w * h; s++) {
      if (seen[s] || j.pixel[s].cover < 100) continue;
      found++; seen[s] = 1; todo.push_back(s);
      while (!todo.empty()) {
        const int x = todo.back() % w, y = todo.back() / w; todo.pop_back();
        for (int b = y - 1; b <= y + 1; b++) for (int a = x - 1; a <= x + 1; a++)
          if (a >= 0 && b >= 0 && a < w && b < h && !seen[b * w + a] && j.pixel[b * w + a].cover >= 100) { seen[b * w + a] = 1; todo.push_back(b * w + a); }
      }
    }
    return found;
  }
  // empty pixels with jelly on all four sides
  int holes() {
    j.render(); int n = 0;
    for (int y = 1; y < h - 1; y++) for (int x = 1; x < w - 1; x++) { const int i = y * w + x; auto c = [&](int k) { return j.pixel[k].cover; }; n += c(i) < 128 && c(i - 1) == 255 && c(i + 1) == 255 && c(i - w) == 255 && c(i + w) == 255; }
    return n;
  }
};

static const int SIZES[][2] = { {64,64}, {64,32}, {32,64}, {16,16}, {8,8}, {4,4}, {2,2}, {1,1}, {1,64}, {64,1}, {4,64}, {128,64}, {255,255}, {33,17} };

// every size, any input
static void anything() {
  for (auto &z : SIZES) for (float size : { 0.0f, 0.5f, 1.0f }) {
    Rig r(z[0], z[1], size);
    CHECK(r.attach(), "not fresh");
    const int frames = z[0] > 200 ? 500 : 1500;
    for (int i = 0; i < frames; i++) {
      CHECK(!r.attach(), "state lost");
      const bool wild = i < frames / 2;
      auto odd = [&](float a, float b, int n) { return wild && i % n == 0 ? (i & 1 ? NAN : i & 2 ? INFINITY : -INFINITY) : rf(a, b); };
      r.p.dt = odd(-0.1f, 0.3f, 13); r.p.real = odd(-0.1f, 0.3f, 29); r.p.gx = odd(-5, 5, 7); r.p.gy = odd(-5, 5, 11); r.p.gz = odd(-5, 5, 9); r.p.force = odd(-10, 4000, 17);
      r.p.wx = odd(-18, 18, 14); r.p.wy = odd(-18, 18, 21); r.p.wz = odd(-18, 18, 15);
      r.p.soft = odd(-1, 2, 19); r.p.wobble = odd(-1, 2, 23); r.p.radius = odd(-1, 300, 31);
      if (i % 90 == 60) r.j.poke();
      r.j.step(r.p);
      if (!r.sane()) { CHECK(false, "%dx%d: insane at %d", z[0], z[1], i); break; }
      if (i % 10 == 0) r.j.render(i & 1);
    }
    CHECK(r.j.hd->mended == 0, "%dx%d size %.1f: had to be made new %u times", z[0], z[1], size, r.j.hd->mended);
    // damaged data mends itself
    r.p = Params(); r.p.dt = FPS; r.p.gy = 1; r.p.radius = Gello::radiusFor(r.w, r.h, size);
    r.j.node[17].x = NAN; r.j.step(r.p); CHECK(r.sane(), "NaN in the state stays");
    r.j.hd->puff = NAN; r.j.hd->hue = NAN; r.j.hd->slowX = NAN; r.j.hd->turned = NAN; r.j.hd->tipX = NAN; r.j.hd->radius = NAN; for (int i = 0; i < 3; i++) r.j.step(r.p);
    CHECK(r.sane(), "%dx%d: NaN in the head of the state stays", z[0], z[1]);
  }
}

// at rest it lies at the side that is down, does not tremble although the sensor is noisy, is in one piece and has its size
static void rest() {
  for (auto &z : SIZES) for (float size : { 0.0f, 0.5f, 1.0f }) for (float soft : { 0.0f, 0.5f, 1.0f }) for (float speed : { 0.2f, 1.0f, 2.0f }) for (int side = 0; side < 5; side++) {
    if (side && (size != 0.5f || speed != 1)) continue;
    static const float dir[5][2] = { {0,1}, {1,0}, {0,-1}, {-1,0}, {0,0} };
    Rig r(z[0], z[1], size); r.p.soft = soft;
    r.run(14 / (speed < 1 ? 0.4f : 1), dir[side][0], dir[side][1], side == 4, FPS, speed);
    r.noise = 0.004f; r.run(1, dir[side][0], dir[side][1], side == 4, FPS, speed);
    const std::vector<float> was = r.places();
    float most = 0, least, large, x, y;
    for (int i = 0; i < 43; i++) { r.run(FPS, dir[side][0], dir[side][1], side == 4, FPS, speed); most = fmaxf(most, r.moved(was)); }
    // the firmest one is nearly a ball and may still roll by a hair (about 1 of 100 runs)
    CHECK(most < fmaxf(soft == 0 ? 0.3f : 0.12f, 0.009f * r.p.radius), "%dx%d size %.1f soft %.1f speed %.1f side %d: trembles by %.2f pixels", r.w, r.h, size, soft, speed, side, most);
    r.middle(x, y); r.j.areas(least, large);
    if (side < 4 && r.w >= 8 && r.h >= 8) {
      const float gap = dir[side][0] ? (dir[side][0] > 0 ? r.w - x : x) : (dir[side][1] > 0 ? r.h - y : y);
      CHECK(gap < 1.02f * r.p.radius && gap > 0.3f * r.p.radius, "%dx%d size %.1f soft %.1f side %d: its middle is %.1f from the edge, radius %.1f", r.w, r.h, size, soft, side, gap, r.p.radius);
    }
    if (r.w >= 4 && r.h >= 4) CHECK(least > 0.3f && large < 1.5f, "%dx%d soft %.1f: areas %.2f to %.2f at rest", r.w, r.h, soft, least, large);
    if (r.w >= 8 && r.h >= 8) {
      const float full = 3.1416f * r.p.radius * r.p.radius, a = r.covered();
      CHECK(a > 0.72f * full && a < 1.15f * full, "%dx%d size %.1f soft %.1f side %d: covers %.0f of %.0f pixels", r.w, r.h, size, soft, side, a, full);
      CHECK(r.pieces() == 1 && r.holes() == 0, "%dx%d size %.1f: %d pieces, %d holes", r.w, r.h, size, r.pieces(), r.holes());
    } else CHECK(r.covered() > 0.3f, "%dx%d size %.1f: nothing to be seen", r.w, r.h, size);
  }
}

// every movement makes it wobble, a larger one more, and it calms down
static void wobbles() {
  struct { const char *what; float x, y, z, need; } moves[] = {
    {"rocked by 3 degrees", 0.05f, 0, 0, 0.5f}, {"rocked by 10 degrees", 0.17f, 0, 0, 1.5f}, {"lifted", 0, 0.3f, 0, 0.8f}, {"pushed towards the wall", 0, 0, 0.3f, 0.5f}, {"a hard knock", 0.8f, 0.5f, 0.5f, 3} };
  // gentle ones, lying flat, also in slow motion
  for (float speed : { 0.2f, 1.0f, 2.0f }) for (int kind = 0; kind < 3; kind++) {
    Rig r; r.run(3, 0, 0, 1, FPS, speed); const std::vector<float> was = r.places(); float most = 0;
    for (int i = 0; i < 80; i++) { const float t = i * FPS; r.run(FPS, kind == 0 && t < 0.5f ? 0.052f * t * 2 : kind ? 0 : 0.052f, kind == 1 && t < 0.02f ? 1 : 0, 1 + (kind == 2 && t < 0.4f ? 0.1f : 0), FPS, speed); most = fmaxf(most, r.moved(was)); }
    static const char *what[] = { "tilted by 3 degrees", "tapped", "lifted gently" };
    printf("flat, %s, speed %.1f: swings %.1f pixels\n", what[kind], speed, most);
    CHECK(most > (speed == 1 ? 0.7f : 0.35f), "too little to be seen");
  }
  // after a shake it lies still, whatever the sliders
  for (int k = 0; k < 160; k++) {
    Rig r(64, 64, k % 4 == 0 ? 0 : k % 4 == 1 ? 0.25f : 0.5f); r.p.soft = k % 4 == 3 ? 0.5f : 1; r.p.wobble = k % 4 == 2 ? 1 : 0.65f; if (k % 4 == 3) r.p.force *= 2;
    const float hz = rf(2.5f, 5), amp = rf(0.8f, 2.5f), d = rf(0, 6.2832f), a = rf(0, 6.2832f); r.noise = 0.003f;
    for (int i = 0; i < 86; i++) { const float s = amp * sinf(6.2832f * hz * i * FPS); r.run(FPS, s * cosf(d), 1 + s * sinf(d)); }
    r.run(12, sinf(a), cosf(a)); int jumps = 0;
    for (int i = 0; i < 43 * 6; i++) { const std::vector<float> was = r.places(); r.run(FPS, sinf(a), cosf(a)); jumps += r.moved(was) > 0.5f; }
    CHECK(jumps < 5, "run %d: still twitches 12 seconds after a shake, %d times", k, jumps);
  }
  for (int flat = 0; flat < 2; flat++) for (auto &m : moves) for (float wobble : { 0.1f, 0.65f, 1.0f }) {
    Rig r; r.p.wobble = wobble;
    const float gy = !flat, gz = flat;
    r.run(20, 0, gy, gz);
    const std::vector<float> was = r.places();
    r.run(0.1f, m.x, gy + m.y, gz + m.z);
    float most = 0, seen = 0; std::vector<std::vector<float>> path;
    for (int i = 0; i < 43 * 15; i++) { r.run(FPS, 0, gy, gz); path.push_back(r.places()); }
    for (size_t i = 0; i < path.size(); i++) { float d = 0; for (size_t k = 0; k < was.size(); k++) d = fmaxf(d, fabsf(path[i][k] - path.back()[k])); most = fmaxf(most, d); if (d > 0.35f) seen = (i + 1) * FPS; }
    printf("%s, %s, Wobble %.2f: swings %.1f pixels, to be seen for %.1f s\n", flat ? "flat" : "upright", m.what, wobble, most, seen);
    if (wobble > 0.5f) CHECK(most > (wobble == 1 ? 1 : 0.8f) * m.need, "too little");
    CHECK(seen < 12, "does not calm down");
    CHECK(most < r.p.radius * 1.6f, "too much");
  }
}

// leans at a small tilt and stays, goes down at a large one, and falls from every side when the panel is turned over
static void ways() {
  for (auto &z : { std::pair<int,int>{64,64}, {64,32}, {32,64}, {16,16}, {128,64}, {255,255} }) for (float size : { 0.0f, 0.5f, 1.0f }) for (float soft : { 0.0f, 0.5f, 1.0f }) {
    for (float deg : { 5.0f, 10.0f }) {
      if (deg > 5 && soft == 0) continue;   // the firmest one is nearly a ball and rolls sooner
      Rig r(z.first, z.second, size); r.p.soft = soft; float x0, y0, x1, y1;
      r.run(8, 0, 1); r.middle(x0, y0); r.run(5, sinf(deg / 57.3f), cosf(deg / 57.3f)); r.middle(x1, y1);
      CHECK(x1 - x0 > 0 && x1 - x0 < 0.55f * r.p.radius, "%dx%d size %.1f soft %.1f: at %.0f degrees it goes %.1f pixels, radius %.1f", r.w, r.h, size, soft, deg, x1 - x0, r.p.radius);
    }
    for (float force : { 0.3f, 1.0f, 2.0f }) for (float gmax : { 0.35f, 1.0f }) for (bool turning : { false, true }) {
      Rig r(z.first, z.second, size); r.p.soft = soft; r.p.force *= force; r.turning = turning;
      static const float dir[][2] = { {0,1}, {0,-1}, {1,0}, {-1,0}, {0,1}, {1,0}, {0,-1}, {-1,0}, {0.7f,0.7f}, {-0.7f,-0.7f} };
      for (auto &d : dir) {
        r.run(5 / sqrtf(force * gmax), d[0] * gmax, d[1] * gmax, sqrtf(1 - gmax * gmax));
        float x, y; r.middle(x, y);
        const float gapX = d[0] > 0 ? r.w - x : x, gapY = d[1] > 0 ? r.h - y : y;
        CHECK((d[0] == 0 || gapX < 1.3f * r.p.radius) && (d[1] == 0 || gapY < 1.3f * r.p.radius), "%dx%d size %.1f soft %.1f force %.1f gyro %d, %.2f g towards %.1f,%.1f: stays at %.1f,%.1f", r.w, r.h, size, soft, force, turning, gmax, d[0], d[1], x, y);
      }
    }
  }
}

// whatever happens to it, it finds back into its shape
static void shaken() {
  float worst = 9; int folded = 0, frames = 0;
  for (auto &z : { std::pair<int,int>{64,64}, {64,32}, {16,16}, {128,64}, {4,64} }) for (float size : { 0.0f, 0.5f, 1.0f }) for (float soft : { 0.0f, 0.5f, 1.0f }) for (float force : { 1.0f, 2.0f }) for (float speed : { 0.2f, 1.0f, 2.0f }) {
    Rig r(z.first, z.second, size); r.p.soft = soft; r.p.force *= force; r.p.wobble = 1;
    r.run(2, 0, 1, 0, FPS, speed);
    float least, large, a = 0;
    for (int i = 0; i < 43 * 6; i++) {   // 6 seconds as hard as the sensor can tell, with pokes
      a += rf(-1.5f, 1.5f); const float g = rf(0, 4); if (i % 20 == 0) r.j.poke();
      if (soft != 0.5f) { r.wx = rf(-18, 18); r.wy = rf(-18, 18); r.wz = i % 86 < 43 ? rf(-18, 18) : 18; }   // and turned as fast as it can tell
      r.run(FPS, g * cosf(a), g * sinf(a), rf(-4, 4), FPS, speed);
      r.j.areas(least, large); worst = fminf(worst, least); folded += least < 0; frames++;
      if (i % 5 == 0 && r.p.radius > 3) CHECK(r.pieces() >= 1, "%dx%d size %.1f soft %.1f force %.1f speed %.1f: gone, covers %.1f", r.w, r.h, size, soft, force, speed, r.covered());
    }
    CHECK(r.sane() && !r.j.hd->mended, "%dx%d: broken", r.w, r.h);
    r.wx = r.wy = r.wz = 0;
    r.run(speed < 1 ? 25 : 5, 0, 1, 0, FPS, speed);   // 5 seconds of its own time
    r.j.areas(least, large);
    CHECK(least > 0.25f && large < 1.6f, "%dx%d size %.1f soft %.1f force %.1f speed %.1f: areas %.2f to %.2f after a shake", r.w, r.h, size, soft, force, speed, least, large);
    if (r.w >= 8 && r.h >= 8) CHECK(r.pieces() == 1 && r.holes() == 0, "%d pieces, %d holes after a shake", r.pieces(), r.holes());
  }
  printf("smallest area while shaken %.2f, something folded over in %d of %d frames\n", worst, folded, frames);
}

// the same at every frame rate and speed; Size, Softness and Wobble may move at any time; two blobs do not disturb each other
static void steady() {
  float y43 = 0;
  for (float real : { 1 / 43.0f, 0.008f, 0.015f, 0.033f, 0.04f }) {
    Rig r; r.run(10, 0, 1, 0, real); float x, y; r.middle(x, y);
    if (!y43) y43 = y;
    CHECK(fabsf(y - y43) < 0.4f, "at %.0f fps it lies at %.1f instead of %.1f", 1 / real, y, y43);
  }
  Rig r; r.run(3, 0, 1);
  for (int i = 0; i < 4000; i++) {
    if (i % 15 == 0) { r.p.radius = Gello::radiusFor(64, 64, rf(0, 1)); r.p.soft = rf(0, 1); r.p.wobble = rf(0, 1); r.p.force = rf(0, 1000); }
    r.run(FPS, sinf(i * 0.02f), cosf(i * 0.02f));
    if (i % 10 == 0) CHECK(r.sane() && r.covered() > 60 && r.pieces() == 1, "sliders: broken at %d", i);
  }
  // copied, as WLED does with effect data
  Rig a; a.run(1, 0, 1); Rig b = a; b.attach(); a.run(2, 0.5f, 0.8f); b.run(2, 0.5f, 0.8f);
  CHECK(a.moved(b.places()) == 0, "a copy goes another way");
  // no jumps in the picture while it only wanders in colour
  Rig q; q.run(12, 0, 1); q.j.render(); std::vector<Gello::Pixel> old(q.j.pixel, q.j.pixel + 4096); q.run(FPS, 0, 1); q.j.render(); int jumps = 0;
  for (int i = 0; i < 4096; i++) jumps += abs(q.j.pixel[i].cover - old[i].cover) > 12 || (old[i].cover == 255 && abs(int8_t(q.j.pixel[i].hue - old[i].hue)) > 3);
  CHECK(jumps == 0, "%d pixels jump at rest", jumps);
}

// How far it is turned, compared to its resting shape, in degrees, clockwise
static float heading(const Rig &r, bool core = false) {
  float x, y, c = 0, s = 0; r.middle(x, y);
  for (int i = core ? 1 : NODES - RIM, n = core ? 6 : RIM, j = 0; j < n; j++) { const float a = 6.2831853f * j / n, mx = cosf(a), my = sinf(a), rx = r.j.node[i + j].x - x, ry = r.j.node[i + j].y - y; c += rx * mx + ry * my; s += ry * mx - rx * my; }
  return atan2f(s, c) * 57.29578f;
}

// the panel is turned like a plate on a table, which only the gyroscope can feel: the jelly is left behind and then carried along
static void turned() {
  for (float speed : { 0.2f, 1.0f, 2.0f }) for (float wobble : { 0.1f, 0.65f, 1.0f }) for (int side : { 1, -1 }) {
    Rig r; r.p.wobble = wobble; r.run(3, 0.5f, 0, 0.85f, FPS, speed); r.run(10, 0, 0, 1, FPS, speed);
    const float was = heading(r); float x0, y0, x, y, back = 0, twist = 0, off = 0; r.middle(x0, y0);
   
    for (int i = 0; i < 43 * 4; i++) {   // 90 degrees in half a second
      const float t = i * FPS; r.wz = t < 0.5f ? side * 3.1416f * (1 - cosf(12.566f * t)) : 0; r.run(FPS, 0, 0, 1, FPS, speed);
      const float h = remainderf(heading(r) - was, 360) * side; back = fminf(back, h); twist = fmaxf(twist, fabsf(remainderf(heading(r) - heading(r, true), 360)));
      r.middle(x, y); off = fmaxf(off, hypotf(x - x0, y - y0));
    }
    printf("flat, 90 degrees %s, speed %.1f, Wobble %.2f: left behind by %.0f degrees and %.1f pixels, twisted by %.0f\n", side > 0 ? "clockwise" : "back", speed, wobble, -back, off, twist);
    CHECK(back < (speed < 1 ? -8 : -15), "is not left behind"); CHECK(back > -120, "turns too far"); CHECK(off > 1.5f, "stays where it is"); if (wobble > 0.5f) CHECK(twist > 5, "does not twist");
    r.run(speed < 1 ? 25 : 8, 0, 0, 1, FPS, speed); const std::vector<float> now = r.places(); r.run(1, 0, 0, 1, FPS, speed); CHECK(r.moved(now) < 0.1f, "does not come to rest, %.2f", r.moved(now));
    CHECK(r.sane() && r.pieces() == 1 && r.holes() == 0, "broken");
  }
  // clockwise and back are mirror images: started in the middle, with the light from above
  { Rig a, b; a.run(1, 0, 0, 1); b.run(1, 0, 0, 1); a.wz = 4; b.wz = -4; a.run(0.3f, 0, 0, 1); b.run(0.3f, 0, 0, 1); CHECK(fabsf(heading(a) + heading(b)) < 0.5f && heading(a) < -5, "%.1f and %.1f degrees", heading(a), heading(b));
    a.wz = b.wz = 0; for (int i = 0; i < 40; i++) { a.run(FPS, 0, 0, 1); b.run(FPS, 0, 0, 1); a.j.render(); b.j.render(); int other = 0; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) other += abs(a.j.pixel[y * 64 + x].cover - b.j.pixel[y * 64 + 63 - x].cover) > 40; CHECK(other < 6, "%d pixels are no mirror image", other); } }
  // a slow turn does not carry it away, a fast one drives it to the edge
  for (float wz : { 0.5f, 1.0f, 9.0f }) {
    Rig r(64, 64, 0.2f); r.run(2, 0.4f, 0, 0.9f); r.run(3, 0, 0, 1); float x, y, x1, y1; r.middle(x, y); r.wz = wz; r.run(8, 0, 0, 1); r.middle(x1, y1);
    printf("turned steadily at %.1f rad/s: from %.0f to %.0f pixels off the middle\n", wz, hypotf(x - 32, y - 32), hypotf(x1 - 32, y1 - 32));
    CHECK(r.sane() && r.pieces() == 1, "broken by a steady turn");
  }
  { Rig r(64, 64, 0.2f); r.run(0.2f, 0.4f, 0, 0.9f); r.run(1, 0, 0, 1); float x, y; r.wz = 9; r.run(8, 0, 0, 1); r.middle(x, y); CHECK(hypotf(x - 32, y - 32) > 18, "a fast turn leaves it %.0f pixels off the middle", hypotf(x - 32, y - 32)); }
  // tipped very gently: the accelerometer alone hardly tells
  for (float deg : { 1.0f, 2.0f, 3.0f }) for (int gyro = 0; gyro < 2; gyro++) {
    Rig r; r.run(3, 0, 0, 1); const std::vector<float> was = r.places(); float most = 0;
    for (int i = 0; i < 86; i++) { const float t = i * FPS, in = t < 0.4f ? t / 0.4f : 1; r.wy = gyro && t < 0.4f ? -deg / 57.3f / 0.4f : 0; r.run(FPS, deg / 57.3f * in, 0, 1); most = fmaxf(most, r.moved(was)); }
    printf("flat, tipped by %.0f degrees %s the gyroscope: %.2f pixels\n", deg, gyro ? "with" : "without", most);
    if (gyro && deg > 1) CHECK(most > 0.8f, "too little to be seen");
  }
  // standing, turned by a quarter with and without the gyroscope: it ends at the same place
  for (float soft : { 0.0f, 0.5f, 1.0f }) for (float secs : { 0.2f, 0.6f, 2.0f }) {
    float x[2], y[2];
    for (int gyro = 0; gyro < 2; gyro++) {
      Rig r; r.p.soft = soft; r.turning = gyro; r.run(4, 0, 1);
      for (float t = 0; t < secs; t += FPS) r.run(FPS, sinf(1.5708f * t / secs), cosf(1.5708f * t / secs));
      r.run(8, 1, 0); r.middle(x[gyro], y[gyro]); CHECK(r.sane() && r.pieces() == 1, "broken by a quarter turn");
    }
    printf("standing, quarter turn in %.1f s, soft %.1f: ends at %.0f,%.0f, with the gyroscope %.0f,%.0f\n", secs, soft, x[0], y[0], x[1], y[1]);
    CHECK(fabsf(x[1] - x[0]) < 3, "lies on another side");
  }
}

int main(int c, char **a) {
  if (c > 2) srand(atoi(a[2]));
  void (*parts[])() = { anything, rest, wobbles, ways, shaken, steady, turned };
  for (int i = 0; i < 7; i++) if (c < 2 || atoi(a[1]) == i) parts[i]();
  printf(bad ? "%d BAD\n" : "ALL OK\n", bad);
  return bad != 0;
}
