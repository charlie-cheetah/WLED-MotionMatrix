// See particles_test.sh
#include "wled.h"
#include "FXparticleSystem.h"
#include "FXballs.h"
#include <cstdio>
#include <string>

uint32_t rng = 12345, nowMs = 1000;
bool failed = false;
int errorFlag = 0;
Segment seg;
Strip strip;
float motion[6];
bool sensorThere = true, usermodThere = true;
bool UsermodManager::getUMData(um_data_t **data, uint8_t id) {
  static void *p[1] = { motion };
  static um_data_t d{ p };
  *data = &d;
  motion[5] = sensorThere;
  return usermodThere && id == USERMOD_ID_TILT_FLUID;
}
#include "effects.inc"

typedef void (*Effect)();
int bad = 0;
void check(bool ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; }
ParticleSystem2D &ps() { return *reinterpret_cast<ParticleSystem2D *>(seg.data); }
balls::Pit &pit() { return *reinterpret_cast<balls::Pit *>(ps().PSdataEnd); }
void tilt(float right, float down, float pushRight = 0, float pushDown = 0, float turn = 0) {
  motion[0] = right; motion[1] = down; motion[2] = pushRight; motion[3] = pushDown; motion[4] = turn;
}
void angle(float degrees) { tilt(sinf(degrees * M_PI / 180), cosf(degrees * M_PI / 180)); }   // 0 = down, 90 = right
void start(Effect fx, int w = 64, int h = 64) {
  seg.deallocateData(); seg = Segment(); seg.w = w; seg.h = h; sensorThere = true; failed = false; tilt(0, 0);
  if (fx == mode_particlebox) { seg.speed = 128; seg.intensity = 50; seg.custom1 = 128; seg.custom2 = 128; seg.custom3 = 1; seg.check1 = true; seg.check3 = false; }
}
void run(Effect fx, int frames) { for (int i = 0; i < frames; i++) { nowMs += 23; fx(); seg.call++; } }
struct Mean { float x = 0, y = 0, vx = 0, vy = 0, speed = 0, radius = 0, spin = 0, overlap = 0; int n = 0; };   // pixels from the middle, y down
Mean mean() {
  Mean m;
  const int n = std::min<int>(ps().usedParticles, pit().capacity());
  for (int i = 0; i < n; i++) {
    const balls::Ball &b = pit().ball[i];
    if (!b.alive) continue;
    const float x = b.x - seg.w * .5f, y = b.y - seg.h * .5f;
    m.x += x; m.y += y; m.vx += b.vx; m.vy += b.vy; m.speed += hypotf(b.vx, b.vy); m.radius += hypotf(x, y);
    m.spin += x * b.vy - y * b.vx;   // > 0: clockwise as seen by the viewer
    for (int j = 0; j < n; j++) if (j != i && pit().ball[j].alive) m.overlap = std::max(m.overlap, 1 - hypotf(b.x - pit().ball[j].x, b.y - pit().ball[j].y) / (b.r + pit().ball[j].r));
    m.n++;
  }
  if (m.n) for (float *f : { &m.x, &m.y, &m.vx, &m.vy, &m.speed, &m.radius, &m.spin }) *f /= m.n;
  return m;
}
void print(const char *name) { const Mean m = mean(); printf("      %-26s n %4d  x %5.1f  y %5.1f  speed %5.1f  radius %4.1f  spin %6.0f  overlap %.2f\n", name, m.n, m.x, m.y, m.speed, m.radius, m.spin, m.overlap); }

std::string dir;
void picture(const char *name) {
  if (dir.empty()) return;
  FILE *f = fopen((dir + "/" + name + ".ppm").c_str(), "wb");
  if (!f) return;
  fprintf(f, "P6 %d %d 255\n", seg.w, seg.h);
  for (uint32_t c : seg.pixels) { fputc(c >> 16 & 255, f); fputc(c >> 8 & 255, f); fputc(c & 255, f); }
  fclose(f);
}
float degreesOff(float a, float b) { float d = fabsf(fmodf(a - b + 540, 360) - 180); return d; }

int main(int argc, char **argv) {
  dir = argc > 1 ? argv[1] : "";
  // a single ball flies exactly to where down is, at every angle
  float worst = 0;
  int free = 0, touched = 0;
  for (int a = 0; a < 360; a += 15) for (int k = 0; k < 8; k++) {
    start(mode_particlepit); seg.intensity = 1; angle(a);
    run(mode_particlepit, 1);
    const balls::Ball from = pit().ball[0];
    bool wall = false;
    for (int f = 0; f < 7; f++) {
      run(mode_particlepit, 1);
      const balls::Ball &b = pit().ball[0];
      if (!b.alive) { worst = 999; break; }
      // at an edge that is not the one it came in over
      wall |= (b.vx == 0 && fabsf(sinf(a * M_PI / 180)) > 0.1f) || (b.vy == 0 && fabsf(cosf(a * M_PI / 180)) > 0.1f) || b.vx * motion[0] < -0.01f || b.vy * motion[1] < -0.01f;
    }
    const balls::Ball to = pit().ball[0];
    if (wall) { touched++; continue; }   // slides or bounces along it, as it should
    free++;
    worst = std::max(worst, degreesOff(atan2f(to.x - from.x, to.y - from.y) * 180 / M_PI, a));
  }
  printf("      %d balls fell freely, %d met an edge\n", free, touched);
  check(free > 120, "most balls fall freely");
  printf("      largest error of the direction: %.1f degrees\n", worst);
  check(worst < 3, "ballpit: balls fall straight to where down is, at 24 angles");

  // how long a ball takes from top to bottom
  start(mode_particlepit); seg.intensity = 1; angle(0);
  int frames = 0;
  while (frames < 300) { run(mode_particlepit, 1); frames++; if (pit().ball[0].y > 55) break; }
  printf("      from the top to the bottom in %.2f s\n", frames * 0.023f);
  check(frames * 0.023f > 0.3f && frames * 0.023f < 0.9f, "it falls briskly");

  for (Effect fx : { mode_particlebox, mode_particlepit }) for (int a : { 0, 45, 90, 180, 225, 330 }) {
    start(fx); if (fx == mode_particlepit) seg.intensity = 240;
    angle(a); run(fx, fx == mode_particlebox ? 500 : 900);
    char name[40]; snprintf(name, sizeof(name), "%s-%d", fx == mode_particlebox ? "box" : "ballpit", a);
    print(name); picture(name);
    const Mean m = mean();
    // in a square the middle of a heap lies in the direction of down only at multiples of 45 degrees, so there is some room
    check(m.n > 60 && degreesOff(atan2f(m.x, m.y) * 180 / M_PI, a) < 16 && hypotf(m.x, m.y) > 12, "the heap lies where down is");
    check(m.overlap < 0.45f, "and the balls are not squashed");
  }
  start(mode_particlebox); angle(0); run(mode_particlebox, 600); print("box at rest"); check(mean().speed < 4, "a heap comes to rest");
  angle(90); frames = 0;
  printf("      turned by 90 degrees, x every 0.115 s:");
  for (int k = 1; k <= 80; k++) {
    run(mode_particlebox, 1);
    if (!frames && mean().x > 22) frames = k;   // of about 25 in the end
    if (k % 5 == 0) printf(" %.1f", mean().x);
  }
  printf("\n      nine tenths of the way after %.2f s\n", frames * 0.023f);
  check(frames > 0 && mean().x > 23.5f, "and stays there");
  check(frames * 0.023f < 1.5f, "it follows the hand");

  start(mode_particlebox); run(mode_particlebox, 700); const Mean flat = mean(); print("flat");
  tilt(0.02f, -0.06f); run(mode_particlebox, 500); print("flat, sensor a little askew");
  check(fabsf(mean().y - flat.y) < 1 && mean().speed < 1, "level: they stay where they are");
  tilt(0.17f, 0); run(mode_particlebox, 100); print("10 degrees"); check(mean().x > flat.x + 12, "10 degrees are enough to make them roll");
  start(mode_particlebox); run(mode_particlebox, 700);
  tilt(0, 0, 1, 0); run(mode_particlebox, 5); print("pushed by 1 g"); const float v = mean().vx; check(v > 30 && v < 120, "a push moves them, but not like an explosion");
  tilt(0, 0); run(mode_particlebox, 90); print("2 s later"); check(mean().speed < 5, "and they come to rest again");
  start(mode_particlebox); run(mode_particlebox, 700); const float before = mean().radius;
  tilt(0, 0, 0, 0, 4); run(mode_particlebox, 3); print("turned clockwise"); check(mean().spin < -500, "turning the level panel leaves them behind");
  run(mode_particlebox, 60); print("still turning"); check(mean().radius > before + 3, "and throws them outwards");

  start(mode_particlepit); seg.check3 = false; seg.intensity = 240; angle(45); run(mode_particlepit, 400);
  float rain = 0; for (int k = 0; k < 100; k++) { run(mode_particlepit, 5); rain += mean().n * 0.01f; }
  printf("      no ground, 45: %.1f balls at a time\n", rain); check(rain > 1.5f && rain < 40, "ballpit without ground: rain");
  start(mode_particlebox); seg.reverse = seg.reverse_y = true; angle(45); run(mode_particlebox, 500); check(mean().x < -10 && mean().y < -10, "reverse and reverse_y");
  start(mode_particlebox); seg.transpose = true; angle(90); run(mode_particlebox, 500); check(mean().y > 15, "transpose");

  // without the sensor: as WLED does it, with and without the usermod
  for (Effect fx : { mode_particlebox, mode_particlepit }) {
    double sum[2] = {};
    for (int k : { 0, 1 }) {
      start(fx); sensorThere = false; usermodThere = k; rng = 777; nowMs = 5000; run(fx, 700);
      for (uint32_t i = 0; i < ps().usedParticles; i++) sum[k] += ps().particles[i].x * 3.0 + ps().particles[i].y + ps().particles[i].vx;
    }
    usermodThere = true;
    check(sum[0] == sum[1] && sum[0] != 0, "no sensor: the same as without the usermod");
  }
  start(mode_particlepit); sensorThere = false; run(mode_particlepit, 300); sensorThere = true; angle(0); run(mode_particlepit, 300); check(mean().n > 5 && mean().y > 15, "the sensor may come later");
  start(mode_particlebox); angle(0); run(mode_particlebox, 200); seg.check2 = true; run(mode_particlebox, 300);
  float fastest = 0; for (uint32_t i = 0; i < ps().usedParticles; i++) fastest = std::max(fastest, fabsf(float(ps().particles[i].vx)));
  check(fastest > 0, "the washing machine turns by itself");

  // all sliders, sizes and wild input: the sanitizers find memory errors
  for (int k = 0; k < 160; k++) {
    Effect fx = k & 1 ? mode_particlepit : mode_particlebox;
    static const int sizes[] = { 8, 16, 32, 64, 100, 128 };
    start(fx, sizes[hw_random(6)], sizes[hw_random(6)]);
    for (uint8_t *q : { &seg.speed, &seg.intensity, &seg.custom1, &seg.custom2 }) *q = hw_random(4) ? hw_random8() : (hw_random(2) ? 255 : 0);
    seg.custom3 = hw_random(32);
    for (int j = 0; j < 10; j++) {
      auto r = [](float m) { return hw_random(40) ? (hw_random16() / 32768.0f - 1.0f) * m : NAN; };
      seg.check1 = hw_random(2); seg.check2 = hw_random(2); seg.check3 = hw_random(2);
      tilt(r(2), r(2), r(4), r(4), r(20)); sensorThere = hw_random(5) > 0;
      run(fx, 12);
    }
    if (failed) { check(false, "memory"); break; }
  }
  check(true, "160 random settings");
  seg.deallocateData();
  printf(bad ? "%d FAILED\n" : "all passed\n", bad);
  return bad != 0;
}
