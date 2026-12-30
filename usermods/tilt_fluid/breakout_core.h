#pragma once
/*
 * Breaking bricks with a ball and a paddle, in two versions: the one of 1976 with its wall of coloured rows, and one in the
 * manner of the arcades of 1986, with a new pattern on every level, silver bricks that take two hits, and capsules that fall
 * out of the wall and give something to whoever catches them.
 *
 * The tilt is the knob: every angle is a place of the paddle, so it stops when the hand stops. It works on an upright panel
 * that is turned like a steering wheel and on one that lies flat and is tipped to the side.
 *
 * What the sensor adds: the gyroscope keeps a push from looking like a tilt, makes up for the time until the picture is seen,
 * and lets a panel that lies flat be turned like the knob of the old console. If nobody moves the panel for a while the
 * game plays by itself; the next movement starts a new game.
 *
 * No Arduino or WLED dependency, so the same code runs in the desktop test. The head of the state and the random
 * numbers come from grid_core.h. y grows DOWN, like the screen. The state survives between frames and holds no
 * pointers, because WLED copies effect data with memcpy.
 */
#include "grid_core.h"

namespace tiltbreakout {

constexpr uint32_t MAGIC     = 0x42524B31;
constexpr int      MAX_COLS  = 20, MAX_ROWS = 9, MAX_BRICKS = MAX_COLS * MAX_ROWS;
constexpr int      BALLS     = 5, SHOTS = 8, DROPS = 3, SPARKS = 40;
constexpr int      MOST_LIVES = 9;
constexpr float    REACH_G   = 0.36f;   // sine of the angle that takes the paddle to the edge, 21 degrees
constexpr float    KNOB      = 1.6f;    // the same for turning a flat panel, in edges per rad: 36 degrees
constexpr float    LEAD      = 0.03f;   // seconds from the reading to the light
constexpr float    PACE      = 0.60f;   // panel heights per second at the start
constexpr float    FASTEST   = 1.9f;    // times that
constexpr float    WIDEST    = 1.05f;   // rad from straight up, at the end of the paddle
constexpr float    STEEPEST  = 0.08f;   // never quite straight up
constexpr float    SERVE_TIME = 1.4f, MISS_TIME = 0.9f, WON_TIME = 1.3f, OVER_TIME = 6.0f;   // real seconds
constexpr float    WIDE_TIME = 14.0f, LASER_TIME = 7.0f, SHOT_EVERY = 0.32f, SPARK_TIME = 0.55f, GLINT_TIME = 0.16f;
constexpr float    IDLE_TIME = 15.0f;   // real seconds without a movement, then it plays by itself
constexpr float    MOVED     = 0.05f, WOKEN = 0.10f;   // g: what counts as a movement during a game, and to start one

struct Params {
  float dt     = 0.0f;              // seconds, scaled by speed
  float speed  = 1.0f;              // what dt is scaled by: the hand moves in real time
  float gx     = 0.0f, gy = 0.0f, gz = 0.0f;   // which way is down: right, down, into the panel, in g
  bool  feels  = false;             // does the gyroscope know its zero?
  float turnX  = 0.0f, turnY = 0.0f, turnZ = 0.0f;   // rad/s in real time, as tiltmotion::Turning
  float force  = 1.0f;              // of the tilt, 1 = normal
  float width  = 0.22f;             // of the paddle, share of the panel
  int   lives  = 3;
  bool  arcade = true;              // patterns, silver bricks and capsules
  bool  demo   = false;             // play by itself
};

struct Colors { uint32_t row[MAX_ROWS], paddle, ball; };

enum Phase : uint8_t { SERVE, PLAY, MISS, WON, OVER };
enum Gift  : uint8_t { WIDE, SLOW, MORE, LASER, LIFE, GIFTS };

struct Ball  { float x, y, u, v; bool on; };          // u, v: direction, length 1
struct Shot  { float x, y; bool on; };
struct Drop  { float x, y; uint8_t gift; bool on; };
struct Spark { float x, y, u, v, left; uint32_t color; };

struct BreakoutHeader : tiltgrid::Header {   // solved = the record, falls = games over
  float    at, half;            // the paddle: its middle and half its width, pixels
  float    knob;                // how far a flat panel is turned, 1 = to the edge
  float    pace;                // of the ball, times the one at the start
  float    wide, laser, shoot;  // seconds left of what the capsules gave; until the next shot
  float    refX, refY, refZ, idle;   // the last place where the panel was moved, and seconds since then
  float    colour;              // turns, for the rainbow
  float    aim, ringX, ringY;   // demo: where on the paddle it wants the ball if there is no brick to aim at; the ring
  uint32_t score;
  uint16_t left, level, hits;   // bricks left; from 1; of the paddle since the serve
  int16_t  wish;                // demo: the brick that it aims at, or -1
  uint8_t  lives, reached;      // rows that have made the ball faster, a bit each
  bool     self, arcade, record, fresh, small, known, asked;   // small: the ball has touched the ceiling (1976). asked: for a new game
  uint8_t  brick[MAX_BRICKS];   // 0 = none, else hits left | 4 if silver | colour << 3
  uint8_t  glint[MAX_BRICKS];   // 255..0 after a hit that did not break it
  Ball     ball[BALLS];
  Shot     shot[SHOTS];
  Drop     drop[DROPS];
  Spark    spark[SPARKS];
};

class Breakout : public tiltgrid::Grid<BreakoutHeader> {
  public:
    typedef BreakoutHeader Header;

    // Bytes for a panel, 0 if it is too small or too large
    static size_t stateSize(int w, int h) { return w >= 16 && h >= 16 && w < 256 && h < 256 ? sizeof(Header) : 0; }

    // Call on every frame, only if stateSize() is not 0. rows: of bricks. Returns true if the game is new
    bool attach(uint8_t *state, int w, int h, int rows, float, uint32_t seed) {
      // integer cells, so that every brick has the same size
      const float narrow = w < 1.5f * h ? w : 1.5f * h;
      pitchX = int(narrow / 9.0f + 0.5f);
      if (pitchX < 3) pitchX = 3;
      gapX = pitchX < 16 ? 1 : pitchX / 8;
      while ((w + gapX) / pitchX > MAX_COLS) pitchX++;
      cols = (w + gapX) / pitchX;
      left = (w - cols * pitchX + gapX) / 2;
      pitchY = (h + 8) / 16;
      if (pitchY < 2) pitchY = 2;
      gapY = pitchY < 3 ? 0 : pitchY < 12 ? 1 : pitchY / 8;
      top  = h / 9;
      unit  = h >= 128 ? h / 64 : 1;
      thick = h >= 64 ? h / 32 : h >= 40 ? 2 : 1;
      deck  = h - thick - 3 * unit;
      radius = 0.022f * (w < h ? w : h);
      if (radius < 0.9f) radius = 0.9f;
      body = 0.8f * radius;
      const int fit = int((deck - 6.0f * radius - top) / pitchY);   // the ball needs some room above the paddle
      if (rows > fit) rows = fit;
      if (rows > MAX_ROWS) rows = MAX_ROWS;
      if (rows < 1) rows = 1;

      const bool fresh = claim(state, MAGIC, w, h, cols, rows, seed);
      if (fresh) { hd->at = 0.5f * w; hd->half = 0.11f * w; hd->arcade = hd->asked = true; start(3); }
      return fresh;
    }

    // A new game; the record stays
    void again(float) { hd->known = false; hd->asked = true; }

    void autopilot(Params &p) const { p.demo = true; }

    void step(const Params &q) {
      Params p = q;
      clean(p);
      const float dt = frame(p.dt), real = frame(dt / p.speed);
      hd->clock += real;
      hd->colour += real * 0.4f;
      if (hd->colour >= 1.0f) hd->colour -= 1.0f;

      const bool self = plays(p, real);
      if (self != hd->self || p.arcade != hd->arcade || hd->asked) {
        if (self != hd->self) hd->knob = 0.0f;
        hd->self = self; hd->arcade = p.arcade; hd->asked = false;
        start(p.lives);
      }
      steer(p, dt, real);
      fade(p, dt, real);

      switch (hd->phase) {
        case SERVE:
          hd->ball[0].x = hd->at; hd->ball[0].y = deck - radius;
          if (hd->clock >= SERVE_TIME) launch();
          break;
        case PLAY: play(dt); break;
        case MISS:
          if (hd->clock < MISS_TIME) break;
          if (hd->lives > 1) { hd->lives--; serve(); } else over();
          break;
        case WON:
          if (hd->clock < WON_TIME) break;
          if (hd->level < 999) hd->level++;
          build();
          serve();
          break;
        default:
          if (hd->clock >= OVER_TIME) start(p.lives);
      }
    }

    // ---- what the picture is made of ----

    static uint32_t defaultColor(int row, int rows, bool arcade) {
      static const uint32_t old[4] = { 0xF01400, 0xFF6A00, 0x00B818, 0xF8D800 };
      static const uint32_t neon[MAX_ROWS] = { 0xFF0018, 0xFF6000, 0xFFD000, 0x00D818, 0x00D0FF, 0x1840FF, 0xB000FF, 0xFF2090, 0x90FF00 };
      return arcade ? neon[row % MAX_ROWS] : old[row * 4 / (rows > 0 ? rows : 1) & 3];
    }

    // One line of the picture, w pixels. The background is black
    void line(int y, uint32_t *out, const Colors &c) const {
      const int w = hd->w;
      memset(out, 0, w * sizeof(uint32_t));
      if (hd->phase == OVER) { numbers(y, out); return; }

      const int r = y < top ? -1 : (y - top) / pitchY;
      if (r >= 0 && r < hd->ny && (y - top) % pitchY < pitchY - gapY) {
        const float age = hd->fresh ? hd->clock : 9.0f;   // a new wall comes brick by brick
        const bool rim = pitchY - gapY > 2 && (y - top) % pitchY < unit;
        for (int k = 0; k < cols; k++) {
          const int i = r * cols + k, b = hd->brick[i];
          if (!b || age < 0.05f * (r + 0.6f * k)) continue;
          uint32_t o = b & 4 ? (b & 3) > 1 ? 0xC8D4E8 : 0x7888A8 : c.row[b >> 3];
          if (rim) o = mix(o, 0xFFFFFF, 70);
          if (hd->glint[i]) o = mix(o, 0xFFFFFF, hd->glint[i]);
          for (int x = left + k * pitchX, e = x + pitchX - gapX; x < e; x++) if (x >= 0 && x < w) out[x] = o;
        }
      }
      if (hd->phase == SERVE && hd->fresh) {   // the number of the level, in the free space
        Number n;
        const int from = top + hd->ny * pitchY;
        n.set(hd->level, w, deck - from, from, (deck - from) / 9);
        for (int x = 0; x < w; x++) if (n.at(x, y)) out[x] = 0xFFFFFF;
      }
      for (const Spark &s : hd->spark) if (s.left > 0.0f) {
        const float k = 0.35f + 1.3f * s.left / SPARK_TIME;   // goes out before it is faint
        box(y, out, s.x - 0.5f * unit, s.y - 0.5f * unit, s.x + 0.5f * unit, s.y + 0.5f * unit, mix(0, s.color <= MAX_ROWS ? c.row[s.color - 1] : s.color, k < 1.0f ? int(k * 255) : 255));
      }
      for (const Drop &d : hd->drop) if (d.on) {
        const float a = dropHalf(), b = 1.5f * unit;
        const bool core = int(hd->clock * 6.0f) & 1;
        box(y, out, d.x - a, d.y - b, d.x + a, d.y + b, giftColor(d.gift));
        if (core) box(y, out, d.x - a + 1.5f * unit, d.y - 0.5f * unit, d.x + a - 1.5f * unit, d.y + 0.5f * unit, 0xFFFFFF);
      }
      for (const Shot &s : hd->shot) if (s.on) box(y, out, s.x - 0.5f * unit, s.y, s.x + 0.5f * unit, s.y + 3.0f * unit, 0xFF5030);
      paddle(y, out, c);
      if (hd->phase == SERVE || hd->phase == PLAY) for (const Ball &b : hd->ball) if (b.on) disc(y, out, b.x, b.y, radius, c.ball);
      if (y >= hd->h - unit)   // the balls that are left
        for (int i = 0; i < hd->lives - 1; i++) box(y, out, (1 + 3 * i) * unit, hd->h - unit, (3 + 3 * i) * unit, hd->h, c.ball);
      if (hd->phase == WON)
        for (int x = 0; x < w; x++) {
          bool passed;
          const uint8_t k = ringFrom(hd->ringX, hd->ringY, x, y, passed);
          if (k > 25) out[x] = mix(out[x], rainbow(hd->colour + (x + y) * 0.012f), k);
        }
    }

    int   rowsOfBricks() const { return hd->ny; }
    float ballRadius() const { return radius; }
    float ballBody() const { return body; }
    int   deckLine() const { return deck; }
    // The brick at a place of the panel, or -1. The outer ones reach to the edge, or a ball could get stuck beside them
    int brickAt(float x, float y) const {
      const int r = int(floorf((y - top) / pitchY));
      if (r < 0 || r >= hd->ny) return -1;
      int k = int(floorf((x - left + 0.5f * gapX) / pitchX));
      k = k < 0 ? 0 : k >= cols ? cols - 1 : k;
      return hd->brick[r * cols + k] ? r * cols + k : -1;
    }

  private:
    int   cols = 9, pitchX = 7, pitchY = 4, gapX = 1, gapY = 1, left = 1, top = 7;   // the wall, pixels
    int   unit = 1, thick = 2, deck = 59;     // a dot; the paddle: how thick, and its upper edge
    float radius = 1.4f, body = 1.1f;         // of the ball, as it is drawn and as it bounces

    static float clip(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
    static float sane(float v, float most, float instead = 0.0f) { return v >= -most && v <= most ? v : instead; }
    static void  run(float &t, float dt) { t = t > dt ? t - dt : 0.0f; }
    float toss() { return dice(2001) * 0.001f - 1.0f; }   // -1..1
    float dropHalf() const { return 2.5f * unit; }

    static void clean(Params &p) {
      p.dt = sane(p.dt, 1.0f);
      p.speed = sane(p.speed, 10.0f, 1.0f);
      if (p.speed < 0.05f) p.speed = 0.05f;
      p.gx = sane(p.gx, 20.0f); p.gy = sane(p.gy, 20.0f); p.gz = sane(p.gz, 20.0f);
      p.turnX = sane(p.turnX, 40.0f); p.turnY = sane(p.turnY, 40.0f); p.turnZ = sane(p.turnZ, 40.0f);
      p.force = clip(sane(p.force, 20.0f, 1.0f), 0.1f, 5.0f);
      p.width = clip(sane(p.width, 1.0f, 0.22f), 0.08f, 0.6f);
      p.lives = p.lives < 1 ? 1 : p.lives > MOST_LIVES ? MOST_LIVES : p.lives;
    }

    // ---- the course of a game ----

    void start(int lives) {
      hd->score = 0;
      hd->level = 1;
      hd->lives = lives;
      hd->record = false;
      build();
      serve();
    }

    void serve() {
      const bool fresh = hd->fresh;
      memset(hd->ball, 0, sizeof(hd->ball));
      memset(hd->shot, 0, sizeof(hd->shot));
      memset(hd->drop, 0, sizeof(hd->drop));
      hd->ball[0].on = true;
      hd->ball[0].x = hd->at; hd->ball[0].y = deck - radius;
      hd->wide = hd->laser = 0.0f;
      hd->small = false;
      hd->hits = 0; hd->reached = 0;
      hd->pace = 1.0f + 0.06f * (hd->level < 8 ? hd->level - 1 : 7);
      enter(SERVE);
      hd->fresh = fresh;
    }

    void launch() {
      Ball &b = hd->ball[0];
      const float t = 0.45f * toss();
      head(b, t < 0.0f ? t - 0.15f : t + 0.15f);
      hd->fresh = false;
      plan();
      enter(PLAY);
    }

    void over() {
      lose();
      if (!hd->self && hd->score > hd->solved) { hd->solved = hd->score; hd->record = true; }
      enter(OVER);
    }

    // A new wall
    void build() {
      memset(hd->brick, 0, sizeof(hd->brick));
      memset(hd->glint, 0, sizeof(hd->glint));
      const int rows = hd->ny, shape = hd->arcade ? (hd->level - 1) % 8 : 0;
      hd->left = 0;
      for (int r = 0; r < rows; r++)
        for (int k = 0; k < cols; k++) {
          if (!pattern(shape, k, r, rows)) continue;
          // from the second level on some are silver: a row at the bottom, later one more in the middle
          const bool silver = hd->arcade && hd->level > 1 && (r == rows - 1 ? (k + hd->level) % 2 == 0 : hd->level > 4 && r == rows / 2 && k % 3 == 1);
          hd->brick[r * cols + k] = (silver ? 2 | 4 : 1) | r << 3;
          hd->left++;
        }
      hd->fresh = true;
    }

    // The same on the left and on the right
    bool pattern(int shape, int k, int r, int rows) const {
      const int m = k < cols - 1 - k ? k : cols - 1 - k, half = (cols - 1) / 2, d = half - m;   // from the edge; from the middle
      switch (shape) {
        case 1:  return d <= r * half / (rows > 1 ? rows - 1 : 1) + 1;         // a pyramid
        case 2:  return (m + r) % 2 == 0;                                    // a chessboard
        case 3:  return m % 3 != 2;                                          // columns
        case 4:  return d * rows <= half * (rows - abs2(2 * r - rows + 1)) + rows;   // a diamond
        case 5:  return r == 0 || r == rows - 1 || m == 0 || d <= 1;         // a frame with a core
        case 6:  return (d + r) % 3 != 1;                                    // arrows
        case 7:  return r % 2 == 0 || d % 2 == 0;                            // a lattice
        default: return true;
      }
    }
    static int abs2(int v) { return v < 0 ? -v : v; }

    // ---- the hand ----

    // Does it play by itself? If the panel is not moved for a while nobody holds it
    bool plays(const Params &p, float real) {
      if (p.demo) { hd->known = false; hd->idle = 0.0f; return true; }
      if (p.gx * p.gx + p.gy * p.gy + p.gz * p.gz < 0.25f) return hd->self && hd->known;   // a few readings are missing
      const float dx = p.gx - hd->refX, dy = p.gy - hd->refY, dz = p.gz - hd->refZ, far = sqrtf(dx * dx + dy * dy + dz * dz);
      const bool turned = p.feels && fabsf(p.turnZ) > 0.5f;
      if (!hd->known || turned || far > (hd->self ? WOKEN : MOVED)) {
        hd->known = true;
        hd->refX = p.gx; hd->refY = p.gy; hd->refZ = p.gz;
        hd->idle = 0.0f;
        return false;
      }
      if (hd->idle < IDLE_TIME) hd->idle += real;
      return hd->idle >= IDLE_TIME;
    }

    void steer(const Params &p, float dt, float real) {
      const float w = hd->w;
      float half = 0.5f * p.width * w * (hd->wide > 0.0f ? 1.5f : 1.0f) * (hd->small ? 0.65f : 1.0f);
      half = clip(half, 1.5f, 0.45f * w);
      hd->half += (half - hd->half) * clip(real * 10.0f, 0.0f, 1.0f);
      const float lo = hd->half, hi = w - hd->half;
      if (hd->self) {
        const float most = 1.5f * w * dt, way = clip(wanted(), lo, hi) - hd->at;
        hd->at = clip(hd->at + clip(way * 0.35f, -most, most), lo, hi);
        return;
      }
      const float g = sqrtf(p.gx * p.gx + p.gy * p.gy + p.gz * p.gz);
      if (g < 0.5f) { hd->at = clip(hd->at, lo, hi); return; }   // no reading: it stays where it is
      const float gx = p.gx / g, gy = p.gy / g, gz = p.gz / g;
      float tilt = gx, flat = 0.0f;
      if (p.feels) {
        tilt += (gy * p.turnZ - gz * p.turnY) * LEAD;   // where it will be when the picture is seen
        // turning a panel that lies flat changes nothing for gravity, so there the angle is summed up
        flat = clip((fabsf(gz) - 0.80f) / 0.14f, 0.0f, 1.0f);
        if (fabsf(p.turnZ) > 0.06f) hd->knob += p.turnZ * real * flat * KNOB * p.force;
      }
      hd->knob *= 1.0f - real * 3.0f * (1.0f - flat);
      tilt *= p.force / REACH_G;
      // at the edge it goes no further, so that it comes back at once
      hd->knob = clip(hd->knob, -1.0f - clip(tilt, -1.0f, 1.0f), 1.0f - clip(tilt, -1.0f, 1.0f));
      const float want = 0.5f * w + clip(tilt + hd->knob, -1.0f, 1.0f) * (0.5f * w - hd->half), way = want - hd->at;
      // quick when it is far away, calm when it is near: the hand and the sensor always tremble a little
      hd->at = clip(hd->at + way * clip(real * (9.0f + 400.0f * fabsf(way) / w), 0.0f, 1.0f), lo, hi);
    }

    // ---- ball, wall, capsules ----

    // Sends a ball upwards. t: rad from straight up, to the right
    void head(Ball &b, float t) const {
      if (fabsf(t) < STEEPEST) t = b.u < 0.0f ? -STEEPEST : STEEPEST;
      t = clip(t, -WIDEST, WIDEST);
      b.u = sinf(t); b.v = -cosf(t);
    }

    void faster(float by) { hd->pace = clip(hd->pace * by, 0.5f, FASTEST); }

    void play(float dt) {
      const float way = PACE * hd->h * hd->pace * dt, least = 0.45f * (body < pitchY ? body : pitchY);
      const int n = 1 + int(way / least);
      for (Ball &b : hd->ball)
        for (int i = 0; i < n && b.on && hd->left; i++) move(b, way / n);

      if (hd->laser > 0.0f && (hd->shoot -= dt) <= 0.0f) {
        hd->shoot = SHOT_EVERY;
        shoot(hd->at - hd->half + unit);
        shoot(hd->at + hd->half - unit);
      }
      const float up = 1.5f * hd->h * dt;
      const int m = 1 + int(up / (0.5f * pitchY));
      for (Shot &s : hd->shot)
        for (int i = 0; i < m && s.on && hd->left; i++) {
          s.y -= up / m;
          const int c = brickAt(s.x, s.y);
          if (c >= 0) { s.on = false; hit(c, s.x, s.y); }
          else if (s.y < -3.0f * unit) s.on = false;
        }

      for (Drop &d : hd->drop) if (d.on) {
        d.y += 0.33f * hd->h * dt;
        if (d.y + 1.5f * unit >= deck && d.y - 1.5f * unit <= deck + thick && fabsf(d.x - hd->at) <= hd->half + dropHalf()) { d.on = false; give(d.gift); }
        else if (d.y - 2.0f * unit > hd->h) d.on = false;
      }

      if (!hd->left) { enter(WON); return; }
      for (const Ball &b : hd->ball) if (b.on) return;
      for (int i = 0; i < 14; i++) spark(hd->at + hd->half * toss(), deck, i & 1 ? 0xFF3000 : 0xFFFFFF);
      enter(MISS);
    }

    // The ball bounces like a small square: once along the panel, then up or down. Where it comes from is always free
    void move(Ball &b, float way) {
      const float x = b.x + b.u * way;
      int c = touches(x, b.y);
      if (x < body || x > hd->w - body) b.u = x < body ? fabsf(b.u) : -fabsf(b.u);
      else if (c >= 0) { b.u = -b.u; hit(c, x, b.y); }
      else b.x = x;

      const float y = b.y + b.v * way;
      c = touches(b.x, y);
      if (y < body) {
        b.v = fabsf(b.v);
        if (!hd->arcade) hd->small = true;   // as it was in 1976
      } else if (c >= 0) { b.v = -b.v; hit(c, b.x, y); }
      else b.y = y;

      if (b.v > 0.0f && b.y + body >= deck && b.y < deck + thick && fabsf(b.x - hd->at) <= hd->half + body) {
        b.y = deck - body;
        head(b, (b.x - hd->at) / (hd->half + body) * WIDEST);
        if (hd->hits < 65535) hd->hits++;
        if (hd->arcade) faster(1.012f);
        else if (hd->hits == 4 || hd->hits == 12) faster(1.18f);
        plan();
      } else if (b.y - radius > hd->h) b.on = false;
    }

    // The brick that a ball at this place overlaps, the one with the most of it if there are two
    int touches(float x, float y) const {
      const float e = body * 0.999f;
      int best = -1;
      float near = 1e9f;
      for (int i = 0; i < 4; i++) {
        const int c = brickAt(x + (i & 1 ? e : -e), y + (i & 2 ? e : -e));
        if (c < 0) continue;
        const float dx = x - midX(c), dy = (y - midY(c)) * pitchX / pitchY, d = dx * dx + dy * dy;
        if (d < near) { near = d; best = c; }
      }
      return best;
    }
    float midX(int c) const { return left + c % cols * pitchX + 0.5f * (pitchX - gapX); }
    float midY(int c) const { return top + c / cols * pitchY + 0.5f * (pitchY - gapY); }

    void hit(int c, float x, float y) {
      uint8_t &b = hd->brick[c];
      if ((b & 3) > 1) { b--; hd->glint[c] = 255; return; }
      const int row = c / cols, kind = row * 4 / hd->ny;
      const bool silver = b & 4;
      b = 0;
      hd->left--;
      if (hd->wish == c) hd->wish = -1;
      hd->score += silver ? 10 : 7 - 2 * kind;
      for (int i = 0; i < 5; i++) spark(midX(c) + 0.4f * pitchX * toss(), midY(c), silver ? 0xC8D4E8 : 1 + row);
      if (!hd->left) { hd->ringX = x; hd->ringY = y; }
      if (!hd->arcade) {
        if (kind < 2 && !(hd->reached & 1 << kind)) { hd->reached |= 1 << kind; faster(1.15f); }
        return;
      }
      if (hd->left && dice(100) < 17) for (Drop &d : hd->drop) if (!d.on) {
        static const uint8_t chance[GIFTS] = { 28, 18, 28, 20, 6 };
        int k = dice(100);
        d.gift = 0;
        while (d.gift < GIFTS - 1 && k >= chance[d.gift]) k -= chance[d.gift++];
        d.x = midX(c); d.y = midY(c); d.on = true;
        break;
      }
    }

    void give(uint8_t gift) {
      hd->score += 5;
      switch (gift) {
        case WIDE:  hd->wide = WIDE_TIME; break;
        case SLOW:  hd->pace = clip(hd->pace * 0.7f, 0.7f, FASTEST); break;
        case LASER: hd->laser = LASER_TIME; hd->shoot = 0.0f; break;
        case LIFE:  if (hd->lives < MOST_LIVES) hd->lives++; break;
        default: {   // two more balls, to both sides of the first
          const Ball *from = nullptr;
          for (const Ball &b : hd->ball) if (b.on) { from = &b; break; }
          if (!from) return;
          const Ball a = *from;
          float side = 0.45f;
          for (Ball &b : hd->ball) if (!b.on) {
            b = a;
            const float t = clip(atan2f(a.u, fabsf(a.v)) + side, -WIDEST, WIDEST);
            b.u = sinf(t); b.v = a.v < 0.0f ? -cosf(t) : cosf(t);
            if (side < 0.0f) break;
            side = -side;
          }
        }
      }
    }

    void shoot(float x) { for (Shot &s : hd->shot) if (!s.on) { s.on = true; s.x = x; s.y = deck - 2.0f * unit; return; } }

    // color: up to MAX_ROWS it is a row of the wall, counted from 1
    void spark(float x, float y, uint32_t color) {
      Spark *to = hd->spark;
      for (Spark &s : hd->spark) if (s.left < to->left) to = &s;
      *to = { x, y, 0.35f * hd->h * toss(), 0.35f * hd->h * toss(), SPARK_TIME * (0.7f + 0.3f * toss()), color };
    }

    void fade(const Params &p, float dt, float real) {
      if (hd->phase == PLAY) { run(hd->wide, dt); run(hd->laser, dt); }
      const int less = int(real * 255.0f / GLINT_TIME) + 1;
      for (uint8_t &g : hd->glint) g = g > less ? g - less : 0;
      const float ax = clip(p.demo ? 0.0f : p.gx, -1.0f, 1.0f), ay = clip(p.demo ? 1.0f : p.gy, -1.0f, 1.0f), pull = 1.6f * hd->h * dt;
      for (Spark &s : hd->spark) if (s.left > 0.0f) {   // splinters fall to the side that is down
        s.u += ax * pull; s.v += ay * pull;
        s.x += s.u * dt; s.y += s.v * dt;
        run(s.left, dt);
      }
    }

    // ---- Demo ----

    // After every bounce: which brick next? Now and then it misses the ball
    void plan() {
      hd->aim = dice(30) ? 0.8f * toss() : toss() < 0.0f ? -1.7f : 1.7f;
      hd->wish = -1;
      if (fabsf(hd->aim) > 1.0f || !hd->left) return;
      int n = dice(hd->left);
      for (int c = 0; c < cols * hd->ny; c++) if (hd->brick[c] && n-- == 0) { hd->wish = c; return; }
    }

    // Where the paddle should be
    float wanted() const {
      const Ball *next = nullptr;
      float soon = 1e9f;
      for (const Ball &b : hd->ball) if (b.on && b.v > 0.0f) {
        const float t = (deck - b.y) / b.v;
        if (t > -thick && t < soon) { soon = t; next = &b; }
      }
      if (hd->phase != PLAY) return 0.5f * hd->w;
      if (!next || soon > 0.7f * hd->h) for (const Drop &d : hd->drop) if (d.on) return d.x;
      if (!next) return hd->ball[0].on ? 0.5f * (hd->ball[0].x + 0.5f * hd->w) : hd->at;
      // the walls fold its way
      const float lo = body, span = hd->w - 2.0f * body;
      float x = fmodf(next->x + next->u * soon - lo, 2.0f * span);
      if (x < 0.0f) x += 2.0f * span;
      x = lo + (x > span ? 2.0f * span - x : x);
      float aim = hd->aim;
      if (hd->wish >= 0) {
        const float t = atan2f(midX(hd->wish) - x, deck - midY(hd->wish)) / WIDEST;
        if (fabsf(t) < 0.85f) aim = t;
      }
      return x - aim * (hd->half + body);
    }

    // ---- drawing ----

    // Up to six digits of 3 x 5 dots
    struct Number {
      uint8_t digit[6]; int n = 0, scale = 1, x0 = 0, y0 = 0;
      void set(uint32_t v, int w, int h, int up, int most) {
        if (v > 999999) v = 999999;
        n = 0;
        do { digit[n++] = v % 10; v /= 10; } while (v);
        const int sx = (w - 2) / (4 * n - 1), sy = (h - 2) / 5;
        scale = sx < sy ? sx : sy;
        if (scale > most) scale = most;
        if (scale < 1) scale = 1;
        x0 = (w - (4 * n - 1) * scale) / 2;
        y0 = up + (h - 5 * scale) / 2;
      }
      bool at(int x, int y) const {
        static const uint16_t dots[10] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717 };   // octal, a row each
        if (x < x0 || y < y0) return false;
        const int cx = (x - x0) / scale, cy = (y - y0) / scale;
        if (cy > 4 || cx / 4 >= n || cx % 4 == 3) return false;
        return dots[digit[n - 1 - cx / 4]] >> ((4 - cy) * 3 + 2 - cx % 4) & 1;
      }
    };

    // The points, and the record below them where there is room
    void numbers(int y, uint32_t *out) const {
      const bool two = !hd->self && hd->h >= 32;
      const int room = two ? hd->h / 2 : hd->h;
      Number a, b;
      a.set(hd->score, hd->w, room, 0, hd->h / 16);
      if (two) b.set(hd->solved, hd->w, room, room, a.scale > 1 ? a.scale - 1 : 1);
      for (int x = 0; x < hd->w; x++) {
        if (a.at(x, y)) out[x] = hd->record ? rainbow(hd->colour + (x + y) * 0.012f) : 0xFFFFFF;
        else if (two && b.at(x, y)) out[x] = 0xC08000;
      }
    }

    void paddle(int y, uint32_t *out, const Colors &c) const {
      if (hd->phase == MISS && (hd->clock > 0.5f * MISS_TIME || (int(hd->clock * 16.0f) & 1))) return;   // it breaks
      const float a = hd->at - hd->half, b = hd->at + hd->half, tip = clip(0.18f * hd->half * 2.0f, 1.0f, 3.0f * unit);
      const bool lit = hd->laser > 0.0f && (hd->laser > 1.5f || (int(hd->laser * 8.0f) & 1));   // blinks before it ends
      const uint32_t end = lit ? 0xFFFFFF : 0xFF2800;
      box(y, out, a, deck, b, deck + thick, end);
      box(y, out, a + tip, deck, b - tip, deck + thick, hd->phase == MISS ? 0xFF2800 : lit ? 0xFF2800 : c.paddle);
    }

    static uint32_t giftColor(uint8_t gift) {
      static const uint32_t c[GIFTS] = { 0x2050FF, 0xFF8000, 0x00E0C0, 0xFF0020, 0xFF40FF };
      return c[gift < GIFTS ? gift : 0];
    }

    // How much of a pixel lies between two edges
    static float cover(int at, float lo, float hi) {
      const float a = lo > at ? lo : at, b = hi < at + 1 ? hi : at + 1;
      return b > a ? b - a : 0.0f;
    }

    void box(int y, uint32_t *out, float x0, float y0, float x1, float y1, uint32_t color) const {
      const float k = cover(y, y0, y1);
      if (k <= 0.0f || x1 <= 0.0f || x0 >= hd->w) return;
      for (int x = x0 > 0.0f ? int(x0) : 0; x < hd->w && x < x1; x++) lay(out[x], color, k * cover(x, x0, x1));
    }

    void disc(int y, uint32_t *out, float mx, float my, float r, uint32_t color) const {
      const float dy = y + 0.5f - my, far = r + 0.5f;
      if (fabsf(dy) >= far) return;
      for (int x = mx - far > 0.0f ? int(mx - far) : 0; x < hd->w && x < mx + far; x++) {
        const float dx = x + 0.5f - mx, k = far - sqrtf(dx * dx + dy * dy);
        lay(out[x], color, k < 1.0f ? k : 1.0f);
      }
    }

    // Very faint pixels look dirty on a black panel, so they stay off
    static void lay(uint32_t &o, uint32_t color, float k) { if (k > 0.12f) o = mix(o, color, int(k * 255.0f)); }

    static uint32_t mix(uint32_t p, uint32_t q, int k) {   // k: 0..255 = p..q
      if (k <= 0) return p;
      if (k >= 255) return q;
      uint32_t o = 0;
      for (int s = 0; s < 24; s += 8) o |= uint32_t((int(p >> s & 255) * (255 - k) + int(q >> s & 255) * k) / 255) << s;
      return o;
    }
    static uint32_t rainbow(float t) {
      const float h = (t - floorf(t)) * 6.0f;
      uint32_t o = 0;
      for (int i = 0; i < 3; i++) {
        const float v = fabsf(fmodf(h + 6.0f - 2.0f * i, 6.0f) - 3.0f) - 1.0f;
        o = o << 8 | uint32_t((v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v) * 255.0f);
      }
      return o;
    }
};

}  // namespace tiltbreakout
