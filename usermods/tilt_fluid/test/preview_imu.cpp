// Renders a preview of the test screen as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, seconds, state of the sensor (0 works, 1 the gyroscope has no zero yet, 2 missing)
#include "../imu_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltimu;
int main(int argc, char **argv) {
  auto arg = [&](int i, int d) { return argc > i ? atoi(argv[i]) : d; };
  const int W = arg(1, 64), H = arg(2, 64), mode = arg(4, 0);
  Imu::State state = {};
  Imu imu(state);
  imu.attach(true);
  Params p;
  for (int i = 0; i < arg(3, 24) * 25; i++) {
    std::vector<uint32_t> out(W * H);
    Reading r = Imu::demo(i * 40);
    r.zeroed = mode != 1; r.there = mode != 2;
    imu.feed(r, p, i * 40);
    imu.draw(W, H, p, [&](int x, int y, uint32_t c) { out[y * W + x] = c; });
    for (uint32_t c : out) for (int n = 16; n >= 0; n -= 8) putchar(c >> n & 255);
  }
}
