// Renders a preview of the mercury as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, fill 0..0.3, drops per second, seconds, seconds between shakes (0 = none), tilt (0 = rocks and turns, 1 = upright)
#include "../mercury_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltmercury;
void silver(int s, int c) {   // as silverColor()
  static const float stops[5][3] = { {28, 34, 50}, {82, 94, 120}, {142, 154, 176}, {208, 216, 230}, {255, 255, 255} };
  const float at = s / 255.0f * 3.999f;
  const int k = int(at);
  for (int n = 0; n < 3; n++) putchar(int((stops[k][n] + (stops[k + 1][n] - stops[k][n]) * (at - k)) * c / 255.0f));
}
int main(int argc, char **argv) {
  auto arg = [&](int i, float d) { return argc > i ? float(atof(argv[i])) : d; };
  const int W = arg(1, 64), H = arg(2, 64), secs = arg(5, 20);
  const float every = arg(6, 6);
  std::vector<uint32_t> a(Mercury::stateSize(W, H) / 4), b(Mercury::workSize(W, H) / 4);
  for (int i = 0; i < secs * 25; i++) {
    const float t = i * 0.04f;
    Mercury m;
    m.attach((uint8_t *)a.data(), (uint8_t *)b.data(), W, H, Mercury::countFor(W, H, arg(3, 0.127f)), 7);
    if (every > 0 && i > 0 && fmodf(t, every) < 0.039f) m.splash();
    const float ang = arg(7, 0) > 0 ? 0.0f : 0.9f * sinf(t * 0.8378f) + (t > secs * 0.6f ? (t - secs * 0.6f) * 0.8f : 0.0f);
    for (int k = 0; k < 2; k++) m.step({ 0.02f, Mercury::countFor(W, H, arg(3, 0.127f)), sinf(ang), cosf(ang), 100.0f * (W > H ? W : H) / 64.0f, 0.0f, 1.0f, arg(4, 0.8f) });
    m.render();
    for (int k = 0; k < W * H; k++) {
      silver(m.shade[k], m.cover[k]);
    }
  }
}
