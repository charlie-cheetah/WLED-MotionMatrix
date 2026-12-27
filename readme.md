# WLED-MotionMatrix

**Tilt it, shake it, turn it over.** [WLED](https://github.com/wled/WLED) for the [Waveshare ESP32-S3-RGB-Matrix](https://docs.waveshare.com/ESP32-S3-RGB-Matrix), with seven effects that follow the motion sensor on the board.

<table><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/fluid.gif" width="160" alt="Tilt Fluid"><br><b>Tilt Fluid</b><br>Water that pours, splashes and foams</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/sand.gif" width="160" alt="Tilt Sand"><br><b>Tilt Sand</b><br>Coloured layers that pile up and slide</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/maze.gif" width="160" alt="Tilt Maze"><br><b>Tilt Maze</b><br>Roll the ball to the goal</td>
</tr><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/lava.gif" width="160" alt="Tilt Lava"><br><b>Tilt Lava</b><br>The heater is always on the side that is down</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/hourglass.gif" width="160" alt="Tilt Hourglass"><br><b>Tilt Hourglass</b><br>A timer from 10 seconds to 1 hour</td>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/holes.gif" width="160" alt="Tilt Holes"><br><b>Tilt Holes</b><br>The wooden labyrinth game: mind the holes</td>
</tr><tr>
<td align="center" valign="top" width="33%"><img src="images/motionmatrix/mercury.gif" width="160" alt="Tilt Mercury"><br><b>Tilt Mercury</b><br>Silver drops that run together and burst when shaken</td>
</tr></table>

The pictures are rendered on a PC with the same code that runs on the panel.

**No accelerometer? The effects work without one too.** In demo mode the water, the sand and the mercury rock by themselves, and the ball finds its own way through the maze and past the holes. The lava lamp and the hourglass run upright, and the hourglass turns itself over. This happens automatically when no sensor is found. With a sensor you can switch it on in the effect settings: *Demo* in Fluid, Sand, Maze, Holes and Mercury, *Ignore tilt* in Lava.

<!-- VIDEO: when the film is ready, put it here, for example:
[![Watch the video](https://img.youtube.com/vi/VIDEO_ID/maxresdefault.jpg)](https://youtu.be/VIDEO_ID)
-->

[Project page](https://charlie-cheetah.github.io/WLED-MotionMatrix/) · [All sliders and settings](usermods/tilt_fluid/readme.md) · [Where the code comes from](usermods/tilt_fluid/THIRD_PARTY.md)

## What is different from WLED

Everything WLED 16.1.0 does still works. This fork adds:

- the usermod [`usermods/tilt_fluid`](usermods/tilt_fluid) with the seven effects and its own driver for the QMI8658 sensor,
- the build environment `waveshare_motionmatrix` in `platformio.ini`.

The WLED core is unchanged. WLED's own readme is kept in [readme_wled.md](readme_wled.md).

## What you need

- Waveshare ESP32-S3-RGB-Matrix (the QMI8658 sensor is on the board)
- One or more HUB75 panels. Tested: one 64×32 panel, and two of them chained to 64×64
- A 5 V supply that is strong enough for the panels. A weak one can show up as wrong colours

At 64×64 the water runs at about 40 frames per second and the other six at 43, measured on one board with the default sliders.

## Install

1. Put the official WLED 16.1.0 for this board (`ESP32-S3_Waveshare_HUB75`) on it and set up Wi-Fi and the panel.
2. Download the `.bin` from the [latest release](https://github.com/charlie-cheetah/WLED-MotionMatrix/releases/latest).
3. In WLED open *Config → Security & Updates → Manual OTA Update* and choose that file. Settings and presets stay. WLED accepts the file only from a device in the same subnet unless you change that option, and since 16.1.0 the settings page lets you switch it off only from that subnet.
4. Choose one of the **Tilt** effects.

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
