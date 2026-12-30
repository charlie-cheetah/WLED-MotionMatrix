# WLED-MotionMatrix

**Tilt it, shake it, turn it over.** [WLED](https://github.com/wled/WLED) for the [Waveshare ESP32-S3-RGB-Matrix](https://docs.waveshare.com/ESP32-S3-RGB-Matrix), with sixteen effects driven by the IMU on the board: **accelerometer + gyroscope**.

<table><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/fluid.gif" width="160" alt="Tilt Fluid"><br><b>Tilt Fluid</b><br>Water that pours, splashes and foams</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/sand.gif" width="160" alt="Tilt Sand"><br><b>Tilt Sand</b><br>Coloured layers that pile up and slide</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/maze.gif" width="160" alt="Tilt Maze"><br><b>Tilt Maze</b><br>Roll the ball to the goal</td>
</tr><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/lava.gif" width="160" alt="Tilt Lava"><br><b>Tilt Lava</b><br>The heater is always on the side that is down</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/hourglass.gif" width="160" alt="Tilt Hourglass"><br><b>Tilt Hourglass</b><br>A timer from 10 seconds to 1 hour; turn it upside down to reset</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/holes.gif" width="160" alt="Tilt Holes"><br><b>Tilt Holes</b><br>The wooden labyrinth game: mind the holes</td>
</tr><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/mercury.gif" width="160" alt="Tilt Mercury"><br><b>Tilt Mercury</b><br>Silver drops that run together and burst when shaken</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/sketch.gif" width="160" alt="Tilt Sketch"><br><b>Tilt Sketch</b><br>A ball draws a coloured line; shake to wipe it</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/gello.gif" width="160" alt="Tilt Gello"><br><b>Tilt Gello</b><br>A blob of jelly that wobbles after every movement</td>
</tr><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/window.gif" width="160" alt="Tilt Window"><br><b>Tilt Window</b><br>A 3D room or tunnel behind the panel</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/ink.gif" width="160" alt="Tilt Ink"><br><b>Tilt Ink</b><br>Coloured streaks sink in water and curl into whirls</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/hologram.gif" width="160" alt="Tilt Hologram"><br><b>Tilt Hologram</b><br>Holographic foil: rainbow bands slide when you tilt it</td>
</tr><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/2048.gif" width="160" alt="Tilt 2048"><br><b>Tilt 2048</b><br>The game with sliding tiles; flick the panel to move them</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/pendulum.gif" width="160" alt="Tilt Pendulum"><br><b>Tilt Pendulum</b><br>A real double pendulum that draws a neon line</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/breakout.gif" width="160" alt="Tilt Breakout"><br><b>Tilt Breakout</b><br>A ball, a paddle and a wall of bricks; tilt to steer</td>
</tr><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/mesh.gif" width="160" alt="Tilt Mesh"><br><b>Tilt Mesh</b><br>An elastic mesh that swings; a tap on the case sends a shock wave</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/level.gif" width="160" alt="Tilt Level"><br><b>Tilt Level</b><br>A spirit level with all readings of the IMU</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/ps-ballpit.gif" width="160" alt="PS Ballpit"><br><b>PS Ballpit</b><br>An effect of WLED: the balls now fall to where down is</td>
</tr><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/ps-box.gif" width="160" alt="PS Box"><br><b>PS Box</b><br>An effect of WLED: the panel is now the box</td>
</tr></table>

The pictures are rendered on a PC with the same code that runs on the panel. In those of PS Ballpit and PS Box the colours are simplified.

**Accelerometer and gyroscope together.** The accelerometer knows which way is down, the gyroscope feels how the panel is turned. So water is left behind when you turn a flat panel like a plate, a push is not mistaken for a tilt, and the view into the 3D room follows your hand. Put the panel down for a moment after switching it on, so that the gyroscope finds its zero. [More about the IMU](usermods/tilt_fluid/readme.md#imu-accelerometer-and-gyroscope)

**No IMU? The effects work without one too.** In demo mode the water, the sand, the mercury, the jelly and the ink rock by themselves, the ball finds its own way through the maze and past the holes, the drawing board draws, 2048 and Breakout play, the pendulum and the mesh get a push now and then, and the foil and the view into the room move. The lava lamp and the hourglass run upright, and the hourglass turns itself over. This happens automatically when no sensor is found. With a sensor you can switch it on in the effect settings: *Ignore tilt* in Lava, *Demo* in all others except the hourglass. Tilt Level without a sensor says so instead. PS Ballpit and PS Box then run as in WLED.

<!-- VIDEO: when the film is ready, put it here, for example:
[![Watch the video](https://img.youtube.com/vi/VIDEO_ID/maxresdefault.jpg)](https://youtu.be/VIDEO_ID)
-->

[Project page](https://charlie-cheetah.github.io/WLED-MotionMatrix/) · [All sliders and settings](usermods/tilt_fluid/readme.md) · [Where the code comes from](usermods/tilt_fluid/THIRD_PARTY.md)

## What is different from WLED

Everything WLED 16.1.0 does still works. This fork adds:

- the usermod [`usermods/tilt_fluid`](usermods/tilt_fluid) with the sixteen effects, the test screen Tilt Level and its own driver for the QMI8658 IMU (accelerometer and gyroscope),
- the motion sensor in two effects of WLED itself, [PS Ballpit and PS Box](usermods/tilt_fluid/readme.md#ps-ballpit-and-ps-box). They can be set back to the way they are in WLED,
- the build environment `waveshare_motionmatrix` in `platformio.ini`.

In the WLED core only these two effects are changed (`wled00/FX.cpp`, the new `wled00/FXballs.h` and an id in `wled00/const.h`). WLED's own readme is kept in [readme_wled.md](readme_wled.md).

## What you need

- Waveshare ESP32-S3-RGB-Matrix (the QMI8658 IMU is on the board)
- One or more HUB75 panels. Tested: one 64×32 panel, and two of them chained to 64×64
- A 5 V supply that is strong enough for the panels. A weak one can show up as wrong colours

At 64×64 the water runs at 34 to 42 frames per second, the ink at 37 to 42 (in its first seconds) and the others at 41 to 43, measured on one board with the default sliders.

## Install

1. Put the official WLED 16.1.0 for this board (`ESP32-S3_Waveshare_HUB75`) on it and set up Wi-Fi and the panel.
2. Download the `.bin` from the [latest release](https://github.com/charlie-cheetah/WLED-MotionMatrix/releases/latest).
3. In WLED open *Config → Security & Updates → Manual OTA Update* and choose that file. Settings and presets stay. WLED accepts the file only from a device in the same subnet unless you change that option, and since 16.1.0 the settings page lets you switch it off only from that subnet.
4. Choose one of the **Tilt** effects, or **PS Ballpit** or **PS Box**.

If "down" is on the wrong side, hold the panel upright, open **Info** and press **Panel is upright now**.

Updating from the official WLED installer or release page replaces this firmware and removes the effects.

### Build it yourself

Use Linux or WSL (tested in WSL with Debian; building directly on Windows failed on the one PC where it was tried). You need git, Node.js and Python 3:

```bash
git clone https://github.com/charlie-cheetah/WLED-MotionMatrix.git
cd WLED-MotionMatrix
npm ci
python3 -m venv venv && . venv/bin/activate
pip install -r requirements.txt
pio run -e waveshare_motionmatrix
```

The result is `.pio/build/waveshare_motionmatrix/firmware.bin`.

## Credits

- **[WLED](https://github.com/wled/WLED)** by Christian Schwinne (Aircoookie) and the WLED contributors. This is a fork, and nearly all of the firmware is their work. To support them, see the links in [their readme](readme_wled.md).
- **[Ten Minute Physics](https://matthias-research.github.io/pages/tenMinutePhysics/)** by Matthias Müller (MIT): the FLIP method behind Tilt Fluid.
- **[Vateva/Esp32FluidSimulation8x8](https://github.com/Vateva/Esp32FluidSimulation8x8)** (MIT): the idea of a tilting fluid on an ESP32-S3.
- The effects were written with an AI assistant, Claude Code by Anthropic, and tried out on the real panel.

Details are in [THIRD_PARTY.md](usermods/tilt_fluid/THIRD_PARTY.md). Libraries that WLED downloads during the build keep their own licences.

## License

[EUPL v1.2 or later](LICENSE), the same as WLED. If you pass on the firmware or a changed version, you have to make the source available under the same terms.

This is a hobby project. It is not made or endorsed by the WLED project or by Waveshare.
