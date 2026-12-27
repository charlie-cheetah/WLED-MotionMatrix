# Tilt effects

Seven 2D effects that follow an accelerometer: **Tilt Fluid** (water), **Tilt Sand**, **Tilt Maze**, **Tilt Lava**, **Tilt Hourglass**, **Tilt Holes** (the wooden labyrinth game) and **Tilt Mercury** (silver drops). Made for the [Waveshare ESP32-S3-RGB-Matrix](https://docs.waveshare.com/ESP32-S3-RGB-Matrix) with its built-in QMI8658 sensor and HUB75 panels.

The pictures are rendered on a PC with the same code that runs on the panel.

## Demo mode: without an accelerometer

All seven effects also run without a sensor. When none is found, this happens automatically:

| Effect | Without a sensor | Switch it on with a sensor |
|---|---|---|
| Tilt Fluid, Tilt Sand | Rocks by itself and turns over about once a minute | *Demo (no sensor)* |
| Tilt Mercury | The same, and it bursts every 8 seconds (at normal speed) | *Demo (no sensor)* |
| Tilt Maze, Tilt Holes | The ball finds the way to the goal by itself | *Demo (plays by itself)* |
| Tilt Lava | The lamp stands upright | *Ignore tilt* |
| Tilt Hourglass | The glass stands upright and, with *Turn by itself* on (the default), turns over when the sand has run through | - |

## Tilt Fluid

<img src="../../images/motionmatrix/fluid.gif" width="256" alt="Tilt Fluid, preview">

Only for a 2D matrix. It adapts to the matrix size, so 64×32 and 64×64 need no change in the code. Above 128×64 the water starts to look like separate dots.

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal) |
| Fill | Amount of water, 5–60 % of the screen; changes pour in or drain |
| Tilt force | How strongly the tilt pulls |
| Thickness | Water to honey |
| Foam | White foam where water hits something; 0 = none |
| Color by speed | On: fast water is lighter. Off: the palette runs from the bottom to the surface side |
| Demo (no sensor) | Rocks by itself. Also used automatically when no sensor is found |

Palette **Default** gives the built-in water colours; any other palette works too.

## Tilt Sand

<img src="../../images/motionmatrix/sand.gif" width="256" alt="Tilt Sand, preview">

One grain is one pixel. The sand pours in when the effect starts, one layer of colour after another. Lying flat it stays as it is, so a picture can be made by tilting and then put down.

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal) |
| Fill | Amount of sand, 5–60 % of the screen; more pours in at the top, less runs out at the bottom |
| Tilt force | How fast it falls |
| Grip | How steep it can pile up: runny to almost standing |
| Layers | Number of colours, 1–31 |
| Sort after shake | On: after a shake the colours settle into layers again within about 20 s. Off: they stay mixed |
| Demo (no sensor) | As above |
| Pour again | Works like a button: every click, on or off, clears the screen and pours the sand from the start. A preset stores its position, so loading one can also start the sand over |

Shaking the panel mixes the colours; turning it slowly does not. Palette **Default** gives the built-in sand colours. With it the colour picker does nothing.

Choosing Tilt Sand keeps the palette that is set; choosing Tilt Fluid sets it to Default.

**Sand in your own colour:** choose the palette **\* Color 1**, then pick the colour on the wheel; it changes at once. **\* Colors 1&2** and **\* Color Gradient** give layers in two or three colours of your own.

## Tilt Maze

<img src="../../images/motionmatrix/maze.gif" width="256" alt="Tilt Maze, preview">

Tilt the panel to roll the ball to the pulsing goal. A rainbow ring then clears the walls and the next maze grows around the ball; its goal is always the cell that is farthest to reach. It works with the panel in the hands, lying flat and tilted a little, or standing up and turned. On a table the ball stays where it is: tilts below about 5° (0.09 g) do nothing, because a sensor can show a small tilt even lying flat (up to 0.08 g on the test board).

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal) |
| Corridor width | About 2–8 pixels: narrow = large and hard, wide = small and easy. Corridors are stretched to fill the panel, so they can be 1–2 pixels wider; at 64×32 the top quarter of the slider gives one and the same size. Moving it makes a new maze when the number of cells changes |
| Tilt force | How fast the ball picks up speed |
| Bounce | How much it bounces off the walls |
| Loops | How many dead ends get a second way out; 0 = exactly one way to the goal. Used from the next maze on |
| Trail | Leaves the way walked faintly lit |
| Demo (plays by itself) | The ball finds the way alone. Also used automatically when no sensor is found |
| New maze | Works like a button: every click, on or off, gives another maze. A preset stores its position, so loading one can also make a new maze |

Colours: *Ball* and *Goal* are the first two colour slots (black = white ball, green goal). The palette colours the walls; **Default** gives blue to violet. Walls that would be black or very dark are brightened.

## Tilt Lava

<img src="../../images/motionmatrix/lava.gif" width="256" alt="Tilt Lava, preview">

Wax warms up on the heater, rises as blobs, cools at the top and sinks again. Blobs that meet flow into each other. Turn the panel and the heater moves to the side that is now down; the wax finds its new way in a few seconds. A tilt under about 10° counts as upright, so that the wax covers the whole bottom of a panel that hangs a little crooked. Lying flat the lamp keeps running the way it did. Shaking throws the blobs about.

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal) |
| Blobs | 1–16 |
| Size | How large the blobs are; with many blobs they stay smaller, so that the lamp does not fill up |
| Softness | Sharp edge to a soft glow |
| Glow | How bright the liquid behind the wax is; 0 = black |
| Color by heat | On: hot wax takes the end of the palette, cold wax the start. Off: the palette runs from the bottom to the top of the lamp |
| Ignore tilt | The lamp always stands upright. Also used automatically when no sensor is found |

Colours: the palette colours the wax; **Default** gives dark red to yellow. *Liquid* is the second colour slot (black = violet). *Wax* is the first slot and only matters with palettes that use it, such as **\* Color 1**.

## Tilt Hourglass

<img src="../../images/motionmatrix/hourglass.gif" width="256" alt="Tilt Hourglass, preview">

All the sand runs through the neck in the time that is set, whatever the frame rate. Turn the panel over and it runs back; turned over half way, it only needs the time for the sand that is already through. Lying flat or on its side the glass stands still. Up to about 15° crooked it keeps its time; leaning farther, some sand stays on the lower wall until the panel is upright again, as in a real one. When the last grain is through, the glass flashes three times.

| Control | Does |
|---|---|
| Time | 10, 15, 20, 30, 45 s, 1, 1½, 2, 3, 4, 5, 6, 7, 8, 10, 12, 15, 20, 25, 30, 45, 60 min. Changing it after the sand has run through starts the glass again. The Info page shows the time set and the time left |
| Sand | How full the glass is. The time stays the same. Moving it fills the glass again |
| Tilt force | How fast the grains fall; does not change the time |
| Grip | Flat or steep heaps |
| Layers | Number of colours; 1 = sand of one colour |
| Keep layers | The colours keep sorting themselves into layers. Off: they mix more with every turn |
| Turn by itself | 3 seconds after the last grain the glass turns over and starts again. Switch it off to use it as a timer |
| Fill again | Works like a button: every click, on or off, puts all the sand back into the bulb that is up |

Colours: the palette colours the sand, as in Tilt Sand. *Glass* and *Wood* are the second and third colour slots (black = blue-grey glass, brown wood). With long times single grains fall seconds apart, so a thin stream is drawn between them.

## Tilt Holes

<img src="../../images/motionmatrix/holes.gif" width="256" alt="Tilt Holes, preview">

The wooden labyrinth game. Tilt the panel to roll the steel ball along the line to the pulsing goal, past the holes. A ball that falls in comes back at the start of the same board. The goal brings the next level: a new board with more holes, which begins where the ball is. The way that the line shows never has a hole, so every board can be solved.

Play it like the real one, **lying flat in the hands and tilted a little**. A panel that stands upright pulls the ball straight down all the time, and it falls into one hole after another.

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal) |
| Corridor width | Size of the cells, of the ball and of the holes, as in Tilt Maze. Moving it makes a new board when the number of cells changes; the level stays |
| Tilt force | How fast the ball picks up speed. Set lower than in Tilt Maze, because it has to be stopped in time |
| Bounce | How much it bounces off the walls |
| Open space | How many walls are missing: 0 = a maze with holes in its side ways (on higher levels some walls go anyway, to make room for the holes), full = no walls at all, only holes. Used from the next board on |
| Show the way | The line from the start to the goal. Off = harder |
| Demo (plays by itself) | The ball finds the way alone. Also used automatically when no sensor is found |
| New game | Works like a button: every click, on or off, starts again at level 1. A preset stores its position, so loading one can also start a new game |

At 64×64 with the default sliders level 1 has 4 holes and every level adds 4, up to 50 on level 13; at 64×32 it is 2 more each time, up to 25. After that the boards keep changing, with the same number of holes. Level, holes and balls lost are on the Info page. The level is not saved: after a restart, or after another effect, the game begins at level 1.

Colours: a wooden floor with grain, nearly white walls and black holes, so that all three stand apart also at a low brightness. The way is a dark line on the wood. *Goal* and *Hole* are the second and third colour slots (black = green goal, black hole). Walls and ball are always white. Choosing Tilt Holes sets the palette to **Default**, the wood; another palette colours the floor from corner to corner.

## Tilt Mercury

<img src="../../images/motionmatrix/mercury.gif" width="256" alt="Tilt Mercury, preview">

Silver drops roll to the side that is down and run together; drops that touch become one, until a single flat dome is left. A shake tears it into many drops, which find each other again in about two seconds. So that a panel that hangs still stays alive, a few beads of the pool now and then come back as a new drop at the top. Lying flat the drops stay where they are.

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal). A shake is as strong at every speed |
| Amount | How much metal: 3-30 % of the screen. More appears as drops at the top, less vanishes bead by bead. Large amounts run at fewer frames per second |
| Tilt force | How strongly the tilt pulls. A deep pool is pulled less than the slider says, or it would boil |
| Splash | How far a shake throws the metal; 0 = shaking does nothing |
| Drops | How many drops come from the top: 0-3 per second, 0 = none |
| Demo (no sensor) | Rocks by itself and bursts every 8 seconds at normal speed. Also used automatically when no sensor is found |
| Splash now | Works like a button: every click, on or off, bursts the metal. A preset stores its position, so loading one can also do it |

Colours: palette **Default** is silver. Any other palette gives coloured metal, from its start in the shade to its end in the light, with white highlights. The light always comes from the side that is up.

## Orientation

**If the water falls in the wrong direction:** hold the panel upright, open **Info** in the WLED app and press *Panel is upright now* (it takes the segment's Reverse and Transpose settings into account). If it then runs uphill to the left and right, tick `mirror` in Config → Usermods → TiltFluid. The starting orientation follows the axes printed on the board, for a board plugged straight into the back of the panel.

The Info page also shows the sensor reading and the time one step of the simulation takes.

## Good to know

- **Presets store the effect by number.** In WLED 16.1.0 the numbers are 142 (Fluid), 169 (Sand), 170 (Maze), 171 (Lava), 223 (Hourglass; it was 220 in 16.0.1, which is now Analog Clock, so save hourglass presets again after the update), 224 (Holes) and 225 (Mercury). They can change with another WLED version, and other firmware plays another effect for them.
- **I2C.** If the saved config has I2C pins -1/-1, the usermod starts the bus itself on the pins of the board (SDA 47, SCL 48 on the Waveshare), so -1/-1 does not switch I2C off in this build. The bus runs at 400 kHz. For other wiring set the I2C pins in WLED, or build with `-D TILT_FLUID_SDA=... -D TILT_FLUID_SCL=...`.
- **When no Tilt effect runs,** the sensor is still read twice a second for the Info page, which always shows its reading and the calibration button.
- **Hourglass size.** It needs a segment from 7x14 to 255x255 pixels; outside that range only a plain colour is shown.
- Changing the palette from Default to another one with a transition time above 0 shows WLED's party colours for a moment.

## Files

| File | What it is |
|---|---|
| `tilt_fluid.cpp` | Sensor, effects, settings, Info page |
| `fluid_core.h`, `sand_core.h`, `maze_core.h`, `holes_core.h`, `lava_core.h`, `glass_core.h`, `mercury_core.h` | The simulations, without any WLED or Arduino code, so they also run on a PC. `holes_core.h` is built on `maze_core.h` |
| `test/` | PC tests and the preview generators. Example: `cd test && g++ -O2 -std=c++17 -pthread level.cpp -o /tmp/level && /tmp/level` |
| `THIRD_PARTY.md` | Origin of the code and licences |

## Tested

At 64x64 (two chained 64x32 panels) with the default sliders on the Waveshare board: Fluid 38-42 fps, the other six 43 fps. Mercury needs more time with more metal: 34 fps at the largest Amount, 24 fps with the highest Speed as well. The PC tests cover panel sizes from 2x2 to 255x255, extreme slider values, broken sensor input and memory errors (ASan, UBSan). Other boards and sensors have not been tried.
