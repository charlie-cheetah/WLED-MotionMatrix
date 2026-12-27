# Tilt effects

Eleven 2D effects that follow an IMU, that is an accelerometer and a gyroscope: **Tilt Fluid** (water), **Tilt Sand**, **Tilt Maze**, **Tilt Lava**, **Tilt Hourglass**, **Tilt Holes** (the wooden labyrinth game), **Tilt Mercury** (silver drops), **Tilt Sketch** (a magic drawing board), **Tilt Gello** (a blob of jelly), **Tilt Window** (a 3D room behind the panel) and **Tilt Ink** (coloured ink in water). With them comes **Tilt Level**, a spirit level that shows all readings of the IMU. Made for the [Waveshare ESP32-S3-RGB-Matrix](https://docs.waveshare.com/ESP32-S3-RGB-Matrix) with its built-in QMI8658 IMU and HUB75 panels.

The pictures are rendered on a PC with the same code that runs on the panel. Tilt Ink and Tilt Level are new: they are in the source, not yet in the release 16.1.0-mm4.

## Demo mode: without an IMU

All eleven effects also run without a sensor (Tilt Level then says *NO IMU*, or shows made-up movements with *Demo*). When none is found, this happens automatically:

| Effect | Without a sensor | Switch it on with a sensor |
|---|---|---|
| Tilt Fluid, Tilt Sand, Tilt Ink | Rocks by itself and turns over about once a minute | *Demo (no sensor)* |
| Tilt Mercury | The same, and it bursts every 8 seconds (at normal speed) | *Demo (no sensor)* |
| Tilt Gello | The same, and it gets a poke every 5 seconds (at normal speed) | *Demo (no sensor)* |
| Tilt Window | The view moves by itself | *Demo (no sensor)* |
| Tilt Maze, Tilt Holes | The ball finds the way to the goal by itself | *Demo (plays by itself)* |
| Tilt Sketch | Draws flowers and stars and wipes them | *Demo (draws by itself)* |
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

All the sand runs through the neck in the time that is set, whatever the frame rate. Lying flat or on its side the glass stands still. Up to about 15° crooked it keeps its time; leaning farther, some sand stays on the lower wall until the panel is upright again, as in a real one. When the last grain is through, the glass flashes three times.

**Reset: turn the panel upside down**, like a real hourglass. When all the sand has run through, the timer starts again with the full time. Turned over earlier, the sand runs back and needs only the time for what is already through. *Fill again* starts from a full glass at any moment.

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

## Tilt Sketch

<img src="../../images/motionmatrix/sketch.gif" width="256" alt="Tilt Sketch, preview">

Tilt the panel and the ball rolls, leaving a line that runs through the colours of the palette. Shake the panel back and forth and the picture crumbles away; the ball stays where it is and the next drawing starts in another colour. It works best **lying flat in the hands and tilted a little**: on a panel that stands upright the ball rolls straight to the bottom. Tilts below about 5° do nothing, as in Tilt Maze, so on a table the picture stays.

It also uses the **gyroscope** (see [IMU](#imu-accelerometer-and-gyroscope)):

- **Turn a panel that lies flat**, like a plate on a table, and the ball stays behind, as a real one would: a quarter turn draws an arc of about 60 degrees around the middle, the other way round. With the ball in the middle nothing happens.
- **A shake** is four pushes to and fro, each against the one before; it wipes after half a second to a second. A gentle one is enough (1 g, about 3 cm to and fro at 3 Hz), in any direction or from the wrists. Lifting or lowering the panel briskly, turning it over, steering fast, walking with it, a knock or putting it down wipes nothing (PC simulation with the real sensor code).
- The tilt does not jump when the panel is pushed.

Until the gyroscope knows its zero, a shake is three jolts in any direction. Then a very fast lift can wipe the drawing too, and a gentle shake does not.

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal). Does not change what counts as a shake |
| Line width | 1.5–8.5 pixels, default 3. Used from now on; what is drawn stays |
| Tilt force | How fast the ball picks up speed |
| Color change | How soon the line runs through the whole palette; 0 = one colour per drawing. By the way the ball rolls, not by time |
| Demo (draws by itself) | Draws flowers and stars, shows each for 3 seconds and wipes it. Switching it on wipes the drawing. Also used automatically when no sensor is found |
| Wipe now | Works like a button: every click, on or off, wipes the picture. A preset stores its position, so loading one can also do it |

Colours: palette **Default** is a rainbow; another palette recolours at once also what is already drawn. *Ball* is the third colour slot (black = white). *Line* is the first slot and only matters with palettes that use it, such as **\* Color 1**. Colours that would be black or very dark are brightened. The drawing is not saved: it is gone after a restart or another effect. The number of drawings wiped is on the Info page.

## Tilt Gello

<img src="../../images/motionmatrix/gello.gif" width="256" alt="Tilt Gello, preview">

A blob of coloured jelly. Every movement of the panel squeezes or stretches it, and then it trembles until it is still again. Tilt the panel a little and the blob leans over but keeps sticking to its place; from about 20–25° it starts to roll and slide. Turn the panel upside down and it stretches, comes off and falls to the other side. Lying flat it stays where it is and only wobbles. (Angles from the PC simulation.)

It also uses the **gyroscope**. Turn a panel that lies flat, like a plate on a table, and the jelly is left behind, twists and is then carried along; when the panel stops, it swings on. A fast steady turn drives it to the edge. Tipping the panel is felt sooner and more gently than with the accelerometer alone. The gyroscope first needs its zero, see [IMU](#imu-accelerometer-and-gyroscope).

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal). A gentle movement is still seen in slow motion |
| Size | How large the blob is: about 17 to 51 pixels across at 64×64, default 34. It grows and shrinks at once |
| Tilt force | How strongly it is pulled down; more also makes it flatter. 0 = floats, and only movements towards or away from you make it wobble |
| Softness | Firm ball to very soft jelly that spreads out and leans far |
| Wobble | How strongly it answers a movement and how long it goes on trembling; 0 = hardly at all |
| Color by stretch | The colours shift where the jelly is stretched or squeezed. On by default |
| Demo (no sensor) | Rocks by itself and gets a poke every 5 seconds at normal speed. Also used automatically when no sensor is found |
| Poke now | Works like a button: every click, on or off, pokes the blob. A preset stores its position, so loading one can also do it |

Colours: palette **Default** is a rainbow. The colours run across the blob and slowly wander on. *Jelly* is the first colour slot and only matters with palettes that use it, such as **\* Color 1**. Black places of a palette are filled with a blend of the colours next to them. The white highlight is on the side that is up.

## Tilt Window

<img src="../../images/motionmatrix/window.gif" width="256" alt="Tilt Window, preview">

You look through the panel into a room with a chequered floor, a cube that floats in it and a window to the night at the back, or into a tunnel with glowing rings. Tilt the panel and you look past its edge, as with a real window: near things hardly move, far things move a lot. The perspective is worked out for one pair of eyes 30 cm in front of the middle of a panel of 32 × 32 cm (`EYE` in `window_core.h`: that distance divided by the short side of the panel).

| Control | Does |
|---|---|
| Speed | How fast the cube turns and the tunnel comes towards you (middle = normal). The view follows the tilt at once at any speed |
| Depth | How deep the room is, 0.5 to 4.5 times the short side of the panel; in the tunnel, how far one can see |
| Tilt force | How much the view changes: middle = as with a real window, more = exaggerated, 0 = not at all |
| Tiles | Size of the tiles, 2 to 10 along the short side |
| Sway | How far the view sways by itself when nobody has tilted the panel for 4 seconds; 0 = it stands still |
| Tunnel | On: the tunnel. Off: the room |
| Demo (no sensor) | The view moves by itself. Also used automatically when no sensor is found |
| Straighten now | Works like a button: the way the panel is held now is straight ahead from now on. A preset stores its position, so loading one can also do it |

- **Straight ahead** is the way the panel was held when the effect started, so it works standing, leaning and lying flat. About 4 seconds after it is put down in another position, the view comes back to the middle. In the hands this takes longer: it starts about 5 to 7 seconds after a large tilt (30° or more), and a smaller one fades within about half a minute.
- The floor is on the side that is down. When the panel is turned onto another side, the picture goes dark for a moment and comes back with the floor there.
- It also uses the **gyroscope**: the view follows the hand at once, a push without a tilt moves it less, and turning an upright panel to the left or right works too, which the accelerometer cannot feel. After such a turn the view comes back by itself, because nothing tells the sensor where the front is. The gyroscope first needs its zero, see [IMU](#imu-accelerometer-and-gyroscope).
- Colours: palette **Default** gives the built-in room, and a rainbow in the tunnel. Any other palette colours the walls, the floor and the cube. *Walls* is the first colour slot and only matters with palettes that use it.

## Tilt Ink

<img src="../../images/motionmatrix/ink.gif" width="256" alt="Tilt Ink, preview">

The panel is full of water. Coloured ink runs in at the side that is up, sinks in streaks and curls into whirls; tilt the panel and the streaks are drawn to the new lower side. Inks mix where they meet and slowly fade. Lying flat nothing pulls the ink, so it shoots out near the middle and draws whirls; a small tilt is enough to pull it to a side. Shaking stirs the water.

It also uses the **gyroscope**: the water does not turn with the panel. Turn the panel, standing or lying flat like a plate, and the ink stays where it was in the room, winds up into a spiral and goes on swirling when the panel stops. On an upright panel this also works in Demo and before the gyroscope knows its zero, because gravity shows the turn too.

| Control | Does |
|---|---|
| Speed | Slow motion to double speed (middle = normal) |
| Ink | How much ink: 1 to 5 streaks at a time, thin to thick; 0 = none. When the water is full of ink, less comes in |
| Tilt force | How fast the ink sinks; 0 = it floats |
| Ink stays | How long the ink can be seen: it fades to a third in 1.5 to 27 seconds, default 8 |
| Whirls | How long whirls live and how hard the ink shoots in; 0 = calm, like syrup |
| Demo (no sensor) | Rocks by itself. Also used automatically when no sensor is found |
| Stir now | Works like a button: every click, on or off, stirs the water. A preset stores its position, so loading one can also do it |

Colours: palette **Default** is a rainbow, every streak takes another colour from it. With another palette new ink takes its colours; ink that is already in the water keeps its own until it fades. *Ink* is the first colour slot and only matters with palettes that use it, such as **\* Color 1**. Black places of a palette are filled with a blend of the colours next to them.

## Tilt Level

<img src="../../images/motionmatrix/level.gif" width="256" alt="Tilt Level, preview">

A test screen for the IMU: a spirit level and all six readings of the accelerometer and the gyroscope, live.

- **Top left, the level.** Upright: a tube along the side that is down. Lying flat: a round one. The bubble goes to the side that is up.
- **Top right, large: the angle from level.** Upright: how far the panel is turned, clockwise is positive, from the nearest side being down. Flat: how far it is from horizontal. Green below 0.5°. Below it, small: upright, how far it leans (blue, positive = leaning back); flat, the parts of the angle to the right (red) and down (green).
- **AX, AY, AZ: accelerometer in g. GX, GY, GZ: gyroscope in degrees per second.** The numbers are the mean since the last refresh. The bars are live, a dot is a quarter of the range; the white mark is the furthest point of the last 1.5 seconds.
- Directions: X to the right, Y down, Z into the panel; AY is +1.00 on an upright panel. GZ is positive when the panel turns clockwise.
- **Orange gyroscope numbers:** it does not know its zero yet, so they contain its error; keep the panel still for a second. **NO IMU** in red: the sensor does not answer. Unlike the other effects it does not play by itself then.

| Control | Does |
|---|---|
| Refresh | How often the numbers change, 1 to 8 times a second, default 5. The bars and the bubble are always live |
| Acceleration range | What fills a bar, up to 4 g, default 2 g |
| Turning range | The same for the gyroscope, 20 to 1024 °/s, default about 260 |
| Chip axes (raw) | The six readings as the chip gives them: its own axes, not smoothed, with the error of the gyroscope. The level and the angles stay as they are |
| Demo (no sensor) | Made-up movements, to look at the screen without a sensor |

The accelerometer has a small error of its own that is not corrected, so the level can be off by a degree or more; the size of it on this board was not measured. On 64×32 the screen has a layout of its own, on smaller panels only the bubble is shown, on larger ones everything grows.

## IMU: accelerometer and gyroscope

The QMI8658 on the board is a six-axis IMU (inertial measurement unit): an accelerometer and a gyroscope in one chip. All effects use both.

| Effect | What the gyroscope adds |
|---|---|
| Tilt Fluid, Tilt Sand, Tilt Mercury | Turn a panel that lies flat like a plate: the water, sand or metal is left behind, flies outwards and runs in curves. On an upright panel this is weaker, because gravity is stronger there |
| Tilt Maze, Tilt Holes, Tilt Sketch, Tilt Lava, Tilt Hourglass | "Down" stays steady: pushing or shaking the panel hardly looks like a tilt any more |
| Tilt Sand, Tilt Lava, Tilt Hourglass, Tilt Mercury | A shake is felt in every direction, also to the side |
| Tilt Gello, Tilt Window, Tilt Sketch, Tilt Ink | See their sections |

- A gyroscope shows a few degrees per second even when it is still. The usermod finds this error by itself whenever the panel has not moved for a second (15 seconds while no Tilt effect runs), also later on, when it gets warm. **So put the panel down for a moment after switching it on.** Until then the effects work with the accelerometer alone and the Info page says *looks for its zero, keep the panel still*.
- The Info page shows the rates in degrees per second. *clockwise* is as you see it from the front.
- For the code of an effect: `turningFor(SEGMENT, demo)` gives the rates in rad/s about x (right), y (down) and z (into the panel), already turned and mirrored for the segment. They are 0 without a sensor, in Demo and before the zero is known. `gravityFor(..., true)` gives only which way is down, from both parts of the sensor; without `true` it also contains how the panel is pushed, which makes water slosh. `shakeNow()` is a shake in any direction.

## Orientation

**If the water falls in the wrong direction:** hold the panel upright, open **Info** in the WLED app and press *Panel is upright now* (it takes the segment's Reverse and Transpose settings into account). If it then runs uphill to the left and right, tick `mirror` in Config → Usermods → TiltFluid. The starting orientation follows the axes printed on the board, for a board plugged straight into the back of the panel.

The Info page also shows the sensor reading and the time one step of the simulation takes.

## Good to know

- **Presets store the effect by number.** In WLED 16.1.0 the numbers are 142 (Fluid), 169 (Sand), 170 (Maze), 171 (Lava), 223 (Hourglass; it was 220 in 16.0.1, which is now Analog Clock, so save hourglass presets again after the update), 224 (Holes), 225 (Mercury), 226 (Sketch), 227 (Gello), 228 (Window), 229 (Ink) and 230 (Level). They can change with another WLED version, and other firmware plays another effect for them.
- **I2C.** If the saved config has I2C pins -1/-1, the usermod starts the bus itself on the pins of the board (SDA 47, SCL 48 on the Waveshare), so -1/-1 does not switch I2C off in this build. The bus runs at 400 kHz. For other wiring set the I2C pins in WLED, or build with `-D TILT_FLUID_SDA=... -D TILT_FLUID_SCL=...`.
- **When no Tilt effect runs,** the sensor is still read twice a second for the Info page, which always shows its reading and the calibration button.
- **Hourglass size.** It needs a segment from 7x14 to 255x255 pixels; outside that range only a plain colour is shown.
- Changing the palette from Default to another one with a transition time above 0 shows WLED's party colours for a moment.

## Files

| File | What it is |
|---|---|
| `tilt_fluid.cpp` | Sensor, effects, settings, Info page |
| `motion_core.h` | The IMU: directions of the panel, zero of the gyroscope, both parts of the sensor together, forces while the panel is turned |
| `fluid_core.h`, `sand_core.h`, `maze_core.h`, `holes_core.h`, `lava_core.h`, `glass_core.h`, `mercury_core.h`, `sketch_core.h`, `gello_core.h`, `window_core.h`, `ink_core.h` | The simulations, without any WLED or Arduino code, so they also run on a PC. `holes_core.h` is built on `maze_core.h`; `grid_core.h` has what the games share |
| `imu_core.h` | The screen of Tilt Level, also without WLED code |
| `test/` | PC tests and the preview generators. Example: `cd test && g++ -O2 -std=c++17 -pthread level.cpp -o /tmp/level && /tmp/level` |
| `THIRD_PARTY.md` | Origin of the code and licences |

## Tested

At 64x64 (two chained 64x32 panels) with the default sliders on the Waveshare board: Fluid 34-42 fps, Window about 41 fps, the other effects 43 fps (Maze, Lava, Hourglass, Holes and Sketch were last measured before all effects used the gyroscope). Mercury needs more time with more metal: 34 fps at the largest Amount, 24 fps with the highest Speed as well. The PC tests cover panel sizes from 2x2 to 255x255, extreme slider values, broken sensor input and memory errors (ASan, UBSan). Other boards and sensors have not been tried.
