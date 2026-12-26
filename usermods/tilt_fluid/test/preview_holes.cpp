// Renders a preview of the board with holes as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, corridor, open space 0..1, seconds, seed. The ball plays by itself (Demo),
// but once, from second 4 on, it is steered into the nearest hole.
#include "../holes_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltmaze;
int main(int argc, char **argv) {
  const int W = argc > 1 ? atoi(argv[1]) : 64, H = argc > 2 ? atoi(argv[2]) : 64, C = argc > 3 ? atoi(argv[3]) : 5;
  const float open = argc > 4 ? atof(argv[4]) : 18 / 31.0f;
  const int secs = argc > 5 ? atoi(argv[5]) : 24, seed = argc > 6 ? atoi(argv[6]) : 21;
  std::vector<uint32_t> a(Maze::stateSize(W, H) / 4 + 1);
  for (int i = 0; i < secs * 25; i++) {
    Board m;
    m.attach((uint8_t *)a.data(), W, H, C, open, seed);
    for (int k = 0; k < 2; k++) {
      float gx, gy;
      m.autopilot(gx, gy, 0.6f);
      if (i >= 100 && m.hd->falls == 0) {
        float near = 1e9f;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (m.holeAt(x, y) == 255) {
          const float dx = x + 0.5f - m.hd->x, dy = y + 0.5f - m.hd->y, d = sqrtf(dx * dx + dy * dy);
          if (d < near) { near = d; gx = 0.25f * dx / d; gy = 0.25f * dy / d; }
        }
      }
      m.step({ 0.02f, gx, gy, 0.6f, 0.3f, open });
    }
    const float pulse = 0.6f + 0.4f * sinf(i * 0.04f * 5.0f);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      bool there;
      const int ring = m.ringAt(x, y, there), ball = m.ballAt(x, y), shadow = m.ballAt(x, y, 1.0f);
      const float grain = m.grainAt(x, y) / 255.0f, wall[3] = { 255, 240, 200 };
      float c[3] = { 125 + 45 * grain, 62 + 33 * grain, 16 + 16 * grain };   // as woodColor()
      if (there && m.isWall(x, y)) for (int n = 0; n < 3; n++) c[n] = wall[n];
      else for (int n = 0; n < 3; n++) {
        if (there && m.goalAt(x, y))      c[n] = (n == 0 ? 0 : n == 1 ? 255 : 60) * pulse;
        else if (there && m.lineAt(x, y)) c[n] *= 0.43f;
        if (there) c[n] -= c[n] * m.holeAt(x, y) / 255;
        c[n] -= c[n] * shadow / 255;
        c[n] += (255 - c[n]) * ball / 255;
      }
      for (int n = 0; n < 3; n++) {   // a rainbow for the winner, white for the next board
        const float to = m.hd->phase == WON ? 127.5f + 127.5f * sinf((x + y) * 0.15f + i * 0.25f + n * 2.094f) : 255.0f;
        putchar(int(c[n] + (to - c[n]) * ring / 255));
      }
    }
  }
}
