// Renders a preview of the maze effect as raw RGB frames on stdout (25 fps), see make_preview.py
// Arguments: width, height, corridor, loops 0..1, seconds. The ball plays by itself (Demo).
#include "../maze_core.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace tiltmaze;
int main(int argc, char **argv) {
  const int W = argc > 1 ? atoi(argv[1]) : 64, H = argc > 2 ? atoi(argv[2]) : 64, C = argc > 3 ? atoi(argv[3]) : 3;
  const float loops = argc > 4 ? atof(argv[4]) : 0.2f;
  const int secs = argc > 5 ? atoi(argv[5]) : 24;
  std::vector<uint32_t> a(Maze::stateSize(W, H) / 4 + 1);
  for (int i = 0; i < secs * 25; i++) {
    Maze m;
    m.attach((uint8_t *)a.data(), W, H, C, loops, 21);
    for (int k = 0; k < 2; k++) { float gx, gy; m.autopilot(gx, gy); m.step({ 0.02f, gx, gy, 1.0f, 0.3f, loops }); }
    const float pulse = 0.6f + 0.4f * sinf(i * 0.04f * 5.0f);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      bool walls;
      const int ring = m.ringAt(x, y, walls), ball = m.ballAt(x, y);
      const float ball3[3] = { 255, 160, 0 }, along = float(x + y) / (W + H - 2);
      const float wall3[3] = { 20 + 90 * along, 60 * (1 - along), 200 };   // as mazeColor()
      float c[3] = { 0, 0, 0 };
      if (m.isWall(x, y)) { if (walls) for (int n = 0; n < 3; n++) c[n] = wall3[n]; }
      else {
        if (walls && m.goalAt(x, y)) { c[0] = 0; c[1] = 255 * pulse; c[2] = 60 * pulse; }
        else if (walls && m.trailAt(x, y)) for (int n = 0; n < 3; n++) c[n] = ball3[n] * 0.25f;
        for (int n = 0; n < 3; n++) c[n] += (ball3[n] - c[n]) * ball / 255;
      }
      for (int n = 0; n < 3; n++) {   // a rainbow for the winner, white for the next maze
        const float to = m.hd->phase == WON ? 127.5f + 127.5f * sinf((x + y) * 0.15f + i * 0.25f + n * 2.094f) : 255.0f;
        putchar(int(c[n] + (to - c[n]) * ring / 255));
      }
    }
  }
}
