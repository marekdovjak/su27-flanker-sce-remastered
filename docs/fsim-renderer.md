# FSIM.LBB: renderer layer (phase 7, working notes)

Source: Ghidra 12.2 headless (`tools\re.ps1`), binary `game\FSIM.LBB`
(SHA-256 `bb4725ce…d01a`, identical to the original). Addresses are virtual
addresses in the image (base 0x400000). Function names are so far Ghidra's
`FUN_xxxxxxxx`.

## Driver table

The engine does not draw directly. All drawing goes through a **table of 24
function pointers** at `0x482D68`–`0x482DC4`. The function
`FUN_0043af19(short mode)` writes one of three drivers into it:

| mode | driver |
|---|---|
| 1 | software renderer (8-bit DIB, flat shading). Some entries come from other pointers (`PTR_FUN_0047e2ec`, `0047e310`–`0047e324`), so variants are selected elsewhere (e.g. by shading mode) |
| 2 | wrapper of the software driver (`FUN_00456xxx`): most entries just call the same functions as mode 1 (through the same `PTR_FUN_0047e3xx` pointers), symbols/sprites go to a common helper function. The game never selects it: `FUN_0041ca30` sets it only for argument 2, startup (`FUN_0041cb60`) passes 0 (software) or 1 (`g`/`G`, OpenGL). Tried (2026-12-11, temporary in-memory change of the instruction at `0x41CAB1`): the game runs, the exterior is pixel for pixel identical to mode 1. Probably a skeleton for a planned hardware driver or a debugging layer |
| 8 | OpenGL ("Smooth Shading"), module `0x43D5B0`–`0x440900` |

In Smooth Shading the game, when switching to the cockpit, switches the table
to the software driver and then back. That is why the cockpit is drawn in
software and sent through `StretchDIBits` (see the freeze fix in phase 4b).

**Significance for the next phases:** the table is exactly the interface
between the engine and the rasterizer. After `FUN_0043af19`, the shim can
replace the entries with its own functions and receive everything the engine
draws, before rasterization: polygons in 2D screen coordinates, colors from
the palette, text, sprites, clipping. This holds for the software mode as
well as the cockpit. It is the input for frame capture (phase 8) and for our
own renderer (phase 9), including a flat look at high resolution.

## Entries (preliminary, derived from the OpenGL driver)

Coordinates are integers in 640x480 space (the OpenGL driver shifts them with
`glTranslatef` by the center of the game window and draws in
`glOrtho(-320,319,239,-240)`). Colors are palette indices (`FUN_004408c0`
returns the current index, the RGB table is at `0x46489C`). "SW" is the entry
of the software driver (mode 1).

| slot | OpenGL (mode 8) | SW (mode 1) | parameters | preliminary meaning |
|---|---|---|---|---|
| `0x482D68` | `0043d9e6` | `0043acf0` | – | end of frame / present (`SwapBuffers`, display lists) |
| `0x482D6C` | `0043e91b` | `PTR 0047e314` | x1,y1,x2,y2 | line |
| `0x482D70` | `0043ec1d` | `0045b6dd` | n, short* points, color | polyline / polygon outline |
| `0x482D74` | `0043eea3` | `0043ad23` | n, short* points, symbol | the same bitmap symbol at each point (OpenGL: `glPointSize`) |
| `0x482D78` | `00440894` | `0043ae55` | – | replay of a stored display list (static part) |
| `0x482D7C` | `0043f6fa` | `0045b8f7` | char* | text |
| `0x482D80` | `0043ea11` | `0045b776` | x1,y1,x2,y2,width | thick line (`glLineWidth`) |
| `0x482D84` | `0043eb0b` | `PTR 0047e2ec` | x1,y1,x2,y2 | line/rectangle with attribute change |
| `0x482D88` | `0043f421` | `0043ad7a` | x, y, color | marker / small symbol |
| `0x482D8C` | `0043ae28` | `0043ae28` | ptr | common helper |
| `0x482D90` | `0043d981` | `0043ade1` | – | driver shutdown (`wglDeleteContext`) |
| `0x482D94` | `0043e63b` | `0043ad02` | a, b, byte* | polygon with smooth shading (`glShadeModel`) |
| `0x482D98` | `0043f258` | `PTR 0047e31c` | symbol, x, y | one-colour bitmap symbol at a position (display list, `glScissor`) |
| `0x482D9C` | `0043f64b` | `0045babc` | x1,y1,x2,y2 | clipping rectangle (`glScissor`) |
| `0x482DA0` | `0043f740` | `0043b310` | int | setting (color/mode) |
| `0x482DA4` | `0043df07` | `PTR 0047e318` | n, short* points | **filled polygon** (main scene drawing) |
| `0x482DA8` | `0043f5b7` | `PTR 0047e310` | a, b, color | segment/span |
| `0x482DAC` | `0043f9f2` | `0043add1` | ushort | end of display list |
| `0x482DB0` | `0043f79d` | `0045b8b5` | x, y, char*, length | text with background (status line, `glRectf`) |
| `0x482DB4` | `00440826` | `0043adf1` | – | start of display list recording |
| `0x482DB8` | `0043fa43` | `PTR 0047e324` | short*, a, b | image / sprite (indexed, `glPixelMapfv`) |
| `0x482DBC` | `00440874` | `0043ae01` | – | end of display list recording |
| `0x482DC0` | `0043b23a` | `0043b23a` | a, b, c | common |
| `0x482DC4` | `0043f95e` | `0043add1` | ushort | start of display list |

Functions the software driver reaches through pointers, all `__cdecl`, coordinates
relative to the view centre (`0x47E2A2`, `0x47E2A4`), clipped to `0x47E2A6`–`0x47E2AC`,
drawn with the color `0x47E2AE`:

| pointer | function | parameters | meaning |
|---|---|---|---|
| `0x47E2E8` | `0045be96` | x, y | color at a point |
| `0x47E314` | `0045beeb` | x1,y1,x2,y2 | clipped line, both end pixels drawn |
| `0x47E318` | `0045beb8` | n, short* points | filled polygon |
| `0x47E31C` | `0045bec5` | symbol, x, y | bitmap symbol |
| `0x47E320` | `0045bed6` | x, y, char*, n | text, font at `0x47E2B8` |

- They do not keep EBX.
- **Symbol:** words width, height, x and y of its origin, bytes per row, then the rows.
  Bit `0x8000` of the height says that the bits of the bytes are in reading order from
  the lowest one; the first drawing reverses them and sets it. OpenGL keeps a display
  list number in the upper byte of "bytes per row".
- **Font:** a word, words width and height, then 256 bitmaps. The game uses 8x8 and 8x16.

Other places:
- `FUN_00436750`: the only call to `StretchDIBits` (presenting the software
  frame), `FUN_00436660`: `CreateDIBSection`, `FUN_004364c0`/`FUN_00436540`:
  palettes.
- `FUN_0043d755`: OpenGL initialization (called from `FUN_0043ae7c`).

## Verified at runtime (2026-12-11)

`[Debug] TraceDriver=1` in `game\flanker.ini` (shim
`src/shim/driver.cpp`): a hook on `FUN_0043af19` (jump + prologue
trampoline) wraps the 24 table entries after every call, logs the call counts
per frame about every 5 s, and one frame in detail (caller, parameters,
polygon points, text) every 10 s.

**Cockpit in Smooth Shading:** the table is *not switched*, the OpenGL driver
(8) stays active. Its functions test flags in `DAT_0047e2dc` (bit `0x8` =
software output, `0x1`, `0x10`, …) and in the cockpit they draw with the
software rasterizer into an 8-bit buffer (e.g. polyline calls `FUN_0045b6dd`).
"present" then returns 0 and the game shows the frame through `FUN_00436750`
(`StretchDIBits`). `FUN_004213a3`/`FUN_004458fa` (switch to 1) were not called
in these tests.

**Typical frame (mission AIR1):**

| | polygon | smoothPoly | polyline | line | glyph | span | textBox | thickLine | clipRect | setView |
|---|---|---|---|---|---|---|---|---|---|---|
| cockpit, software | 157 | – | 54 | 19 | 18 | 6 | 9 | 5 | 3 | 5 |
| cockpit, OpenGL | 338 | 22 | 54 | 19 | 18 | 6 | 9 | 5 | 3 | 5 |
| exterior, OpenGL | 343 | 89 | 12 | 1 | 10 | 16 | 1 | – | 1 | 2 |

**Verified parameters:**
- `polygon (n, short* xy)`: the only caller is `0x4192B3`. The points are
  relative to the center of the current view (−320…320, −240…240, **y down**)
  and already clipped to the screen edge (±321). The color is not a parameter,
  it is the global "current index" (`FUN_004408c0`). For a widescreen picture
  this means that the engine does the clipping to width 640 before the driver.
- `smoothPoly (n, short* xy, ptr)`: caller `0x419296`, the third parameter is
  another array (probably vertex colors/brightness). Not called in software
  mode.
- `polyline (n, short* xy, color)`, `line (x1,y1,x2,y2)`,
  `thickLine (x1,y1,x2,y2,width)`: HUD, distant aircraft, status line frame.
- `glyph (ptr, x, y)`: small bitmap symbols (data around `0x465838`).
- `span (x, y, ptr)`: short horizontal runs (ground, distant objects).
- `textBox (x, y, char*, length)`: HUD numbers, status line
  ("Outside … Spd: 0 Hdg: 65 …").
- `setView (ptr)`: switches the current view / coordinate system (the offset
  center in `DAT_0047e2a2/a4`). The status line is drawn in absolute pixels
  (`line 0,462 → 639,462`).
- `clipRect (x1,y1,x2,y2)`: the scene above the cockpit panel (`…,319,127`) or
  above the status line (`…,319,221`), smaller rectangles for HUD elements.
- `beginListC4 (3)` / `endListAC (1)`: recording of the static part of the
  cockpit.
- `present`: once per frame, called from `0x4367EC`.

## Mode (verified at runtime, 2026-12-11)

- The WORD `0x465654` is the mode (1 software, 8 OpenGL). Besides `FUN_0043af19` the
  engine itself reads it: models (`FUN_0044e65c`) and the sky (`0x42DBFA`, `0x42DEEB`)
  are flat polygons with 1, `smoothPoly` otherwise.
- The map loader (`FUN_0043d130`, at `0x43D1AF`) cuts polygons into convex ones only
  if the mode is not 1.
- `FUN_0043ae7c` with mode 8 initializes both drivers: the software one
  (`FUN_0045b946`) and OpenGL (`FUN_0043d755`). A game started with 8 can therefore be
  switched in flight: set `0x465654`, call `FUN_0043af19`.
- `0x4629F4`: steps of the start (`FUN_0040f200`), 7 = the mission runs. The first
  present comes at step 0, before the OpenGL context exists.
- The colours of `smoothPoly` are the engine's: palette index = colour + `0x47E35C` (10).
- Status line of the outside views: `FUN_0044b744`. A black line at y = 462, a
  rectangle (0,463)–(639,480) in colour 7, the text at (10,463) with the font at
  `0x462D18`. The OpenGL driver draws the rectangle as (0.8, 0.8, 0.8, 0.3) over the
  scene (`0x43F79D`).

## Cockpit (verified at runtime, 2026-12-11)

- `FUN_00425534` draws a frame of the cockpit: the scene, slot 23 (`beginListC4`), then a list of
  objects at `0x481648` (its choice comes from `0x4631F0`), each with its function at
  vtable + 4, then slot 17.
- The first one is the cockpit's picture: `FUN_0040453d` calls the function for pictures through
  `0x47E324` (`FUN_0045bb6b`: picture, 0, scroll; at the view centre; with transparent pixels).
  Looking to a side, the view centre moves by 320 pixels (up and down by 160) and a second
  picture is drawn. The only other picture is the tape of the artificial horizon (`0x41DA09`).
- All instruments are lines, symbols, texts and rectangles. Nothing in the cockpit is
  drawn past these functions.
- The scene ends at row 367 of the screen. The cockpit's picture has a few transparent pixels
  below that, where old pixels stay: a small fault of the original.

## Frame rate and time (verified at runtime, 2026-12-11)

- `FUN_00436750` waits with `Sleep` until the picture is due (`0x462B80`), then presents.
  The time from one picture to the next comes from a table of 18 levels at `0x462BB0`
  (ms, spare ms, count): 31, 39, 47, 55, 63, ... The level is at `0x462BAC`. A late picture
  moves one level down the table, enough spare time in a row one level back. Hence at most
  32 pictures per second.
- **The simulation does not depend on it.** `FUN_004381d0` runs as many steps of 1/16 s
  (`0x462B70`) as the time that passed takes (`FUN_00416a60`), with 8 steps of the flight
  model in each, i.e. 128 per second; the part of the last one is in `0x462B94`. How late
  a picture was is added to the time (`0x462B7C`).
- Old recordings (`FM10`, the demos) have only the steps of 1/16 s, between them the game
  guesses up to 20 ms ahead (`0x462B98`).
- Each picture `FUN_004381d0` calls vtable + 0x2C (`ahead` = `0x462B98`) of every object with
  flag 0x4000. For aircraft that is `0x407C30`: drawn matrix +0x31 and position +0x43 (ints) from
  the simulation's +0x13 and +0x25, plus speed +0x9B (units per 1/16 s) * ahead * 16 / 1000 while
  the game runs (`0x462BA8`). The flight model's step (vtable + 0x28, `0x407780`, 128 per second)
  keeps the position in 1/32 unit at +0x210. Live, `0x462B98` is 0 (set only if `0x462B9C`).

## Camera space (verified at runtime, 2026-12-12)

- `FUN_00402d20` makes the camera's world-to-camera transform at +0x28 (pointer at +0x24) from
  its own position and matrix at +0xA1 (`FUN_004588c0`).
- `FUN_00427220(transform, shift)` prepares a model's or a terrain tile's transform for its
  vertices: offset from the camera (+0x12, ints) `>> shift`, times the camera's scale; matrix and
  offset shortened further if the offset needs more than 14 bits (the exponent at +0x69). The
  vertices come out as shorts: `0x44B000` (3D) and `0x44ADD1`, pointers at +0x75 and +0x71.
  Camera space is therefore in steps of `2^shift / scale` units.
- Terrain: `FUN_00442bb0` sets the camera's transform to `0x484D10` and goes through a tree of
  tiles (`FUN_00442510`, level in `0x465DD4`): level 0 tiles of 2^21 units (65.5 km, shift 7),
  level 2 shift 5, level 4 (4 km, shift 3), level 6 only the dots on the ground (`FUN_0040aee9`,
  shift 1). A tile object's vtable + 0x14 (`FUN_0043d030`) draws its items: polygons through
  `FUN_00427530` (`0x4319a0`, `0x40c5a0`): `0x44ADD1` into camera space, then clipped and projected
  by `FUN_00410ff9`; `FUN_0044ce90` places the objects on the tile.
- Clipping and projection (`FUN_00410e9d`, `FUN_00410ff9`, `FUN_004110ac`): outcodes per vertex
  (0x10 z <= 1, 1/2 x beyond -z/+z, 4/8 y), x and y compared with z and divided by it; the unit of
  camera space cancels out. The shim's `fine_space.cpp` relies on that (knowledge base 5.20).
- The shim (`src/shim/frame_rate.cpp`, `[Display] FrameRate=60`) puts the same period into
  all levels and shows the pictures in step with the monitor. The same flight at 32, 60 and
  120 pictures per second: the same clock, speed and height after 14 s, explosions and
  views move as fast as before.

## Next steps
1. ~~Verify the meaning of the entries at runtime~~ (done, see above).
2. Name the functions in the Ghidra project (script), add parameter types.
3. ~~Find where the engine calls `FUN_0043af19`~~ (done, see "Mode").
