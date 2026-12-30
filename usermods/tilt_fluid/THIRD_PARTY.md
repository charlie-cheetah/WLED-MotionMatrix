# Where the code of this usermod comes from

The usermod is licensed under the EUPL v1.2 or later, like WLED itself (see `LICENSE` in the root of the repository).

| Part | Origin |
|---|---|
| `fluid_core.h` (Tilt Fluid) | Written for this project. The method (particles to a staggered grid, pushing particles apart, Gauss-Seidel solver with density correction, back to the particles) follows [demo 18 "FLIP Fluid"](https://github.com/matthias-research/pages/blob/master/tenMinutePhysics/18-flip.html) of [Ten Minute Physics](https://matthias-research.github.io/pages/tenMinutePhysics/) by Matthias Müller, MIT. The idea of running it on an ESP32-S3 with an accelerometer comes from [Vateva/Esp32FluidSimulation8x8](https://github.com/Vateva/Esp32FluidSimulation8x8), MIT, which was read as a reference. |
| `sand_core.h`, `maze_core.h`, `lava_core.h`, `glass_core.h` | Written for this project, not based on another project's code. |
| `holes_core.h` (Tilt Holes) | Written for this project, on top of `maze_core.h`. The idea is the classic wooden labyrinth game. The small hash function behind the wood grain is taken from the Perlin noise in WLED's `util.cpp`, EUPL v1.2. |
| `mercury_core.h` (Tilt Mercury) | Written for this project. The method for the pushes and pulls between the beads is "double density relaxation" from the paper *Particle-based Viscoelastic Fluid Simulation* by Simon Clavet, Philippe Beaudoin and Pierre Poulin (2005); no code was taken from it. |
| `gello_core.h` (Tilt Gello) | Written for this project. The material is the one from the paper *Stable Neo-Hookean Flesh Simulation* by Breannan Smith, Fernando de Goes and Theodore Kim (2018); no code was taken from it. |
| `sketch_core.h` (Tilt Sketch), `window_core.h` (Tilt Window), `grid_core.h`, `motion_core.h` (the IMU) | Written for this project, not based on another project's code. |
| `holo_core.h` (Tilt Hologram), `glide_core.h`, `pendulum_core.h` (Tilt Pendulum) | Written for this project, not based on another project's code. The pendulum solves the well-known equations of the double pendulum with the Runge-Kutta method. |
| `tiles_core.h` (Tilt 2048) | Written for this project. The rules are those of the game [2048](https://github.com/gabrielecirulli/2048) by Gabriele Cirulli; no code was taken from it. |
| `breakout_core.h` (Tilt Breakout) | Written for this project. The rules follow the classic games *Breakout* (Atari, 1976) and *Arkanoid* (Taito, 1986), whose names belong to their owners; no code, graphics or levels were taken from them. |
| `mesh_core.h` (Tilt Mesh), `knock_core.h` (taps on the case) | Written for this project, not based on another project's code. |
| `wled00/FXballs.h` (how the balls move in PS Ballpit and PS Box) | Written for this project. The two effects and the particle system that draws them are by Damian Schneider (DedeHai), part of WLED, EUPL v1.2. |
| `tilt_fluid.cpp` (sensor driver, effects, settings) | Written for this project against the usermod and effect API of [WLED](https://github.com/wled/WLED), EUPL v1.2. No sensor library is used. |
| Small well-known building blocks | The xorshift32 random generator (George Marsaglia), the fast inverse square root known from Quake III, metaballs (Jim Blinn), and mixing constants from xxHash (Yann Collet) and hash-prospector (Chris Wellons). Used as published techniques. |

The code was written with an AI assistant (Claude Code by Anthropic) and tested on the real panel.

## MIT License of the two fluid projects

Copyright 2022 Matthias Müller - Ten Minute Physics, www.youtube.com/c/TenMinutePhysics, www.matthiasMueller.info/tenMinutePhysics

Copyright (c) 2025 Vateva

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
