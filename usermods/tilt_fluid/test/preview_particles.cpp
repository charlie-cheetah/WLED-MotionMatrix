// Renders PS Ballpit or PS Box while the panel is turned, as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, 0 = ballpit, 1 = box. Built like the test, with this file instead of particles_test.cpp:
//   SRC=preview_particles.cpp bash particles_test.sh 64 64 16 0 > raw
// The colours come from the stand-in for WLED in particles_wled.h, on the panel they are those of the palette.
#include "wled.h"
#include "FXparticleSystem.h"
#include "FXballs.h"
#include <cstdio>

uint32_t rng = 12345, nowMs = 1000;
bool failed = false;
int errorFlag = 0;
Segment seg;
Strip strip;
float motion[6] = { 0, 1, 0, 0, 0, 1 };
bool UsermodManager::getUMData(um_data_t **data, uint8_t id) {
  static void *p[1] = { motion };
  static um_data_t d{ p };
  *data = &d;
  return id == USERMOD_ID_TILT_FLUID;
}
#include "effects.inc"

int main(int argc, char **argv) {
  auto arg = [&](int i, int d) { return argc > i ? atoi(argv[i]) : d; };
  seg.w = arg(1, 64); seg.h = arg(2, 64);
  const int seconds = arg(3, 16);
  const bool box = arg(4, 0);
  // the default sliders
  if (box) { seg.speed = 128; seg.intensity = 50; seg.custom1 = 128; seg.custom2 = 128; seg.custom3 = 1; seg.check1 = true; seg.check3 = false; }
  const int lead = 150;   // the heap collects before the film starts
  for (int f = -lead; f < seconds * 25; f++) {
    // down in degrees: rests, then a quarter turn, back past the middle, upside down and round to the start
    static const float stops[][2] = { {0, 0}, {.1f, 0}, {.2f, 90}, {.32f, 90}, {.45f, -45}, {.57f, -45}, {.7f, -180}, {.82f, -180}, {.95f, -360}, {1, -360} };
    const float t = std::max(0, f) / (seconds * 25.0f);
    int k = 0;
    while (k < 8 && t >= stops[k + 1][0]) k++;
    const float u = constrain((t - stops[k][0]) / (stops[k + 1][0] - stops[k][0]), 0.0f, 1.0f);
    const float a = (stops[k][1] + (stops[k + 1][1] - stops[k][1]) * u * u * (3 - 2 * u)) * float(M_PI) / 180;
    motion[0] = sinf(a); motion[1] = cosf(a);
    nowMs += 40;
    if (box) mode_particlebox(); else mode_particlepit();
    seg.call++;
    if (f < 0) continue;
    for (uint32_t c : seg.pixels) { putchar(c >> 16 & 255); putchar(c >> 8 & 255); putchar(c & 255); }
  }
  seg.deallocateData();
}
