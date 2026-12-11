# Our own renderer + F12 switching

Status: **ground, sky, hills, roads, models, shadows, smoke and fire are drawn at
the window's resolution.** Checked from original / new screenshots side by side: runway stripes, edge dots, shadow, ground
and sky, explosion, lines and the HUD (pictures 16–19), the four F12 modes, the status
line and the letters (pictures 20–23), flames, explosion, smoke and night (24–27).

A change in the picture counts as done only when such screenshots have been compared.

## What works

- **F12 in the simulator** (`hooks.cpp`, `My_PeekMessageA`): a key press (not an
  auto-repeat, with `PM_REMOVE`) calls `renderer::Cycle()` and puts the renderer's
  name into the window title (`window::ShowRenderer`). The message becomes `WM_NULL`,
  the game never sees F12. **Shift+F12** goes the other way, so an original and its
  high-res version can be compared with F12, Shift+F12, F12, ... (F11 is taken: an
  outside view.)
- **Order:** original: flat → high-res: flat → original: smooth →
  high-res: smooth → back. The originals stay 640x480, jagged edges included; the
  resolution of the window is what the new renderer is for. `[Debug] AllStyles=1` adds
  grey, wireframe and flat + edges.
- **All four in every game** (`driver.cpp`): a game told to start with the software
  driver is started with OpenGL as well (the OpenGL start prepares both), and when the
  mission runs (`driver::MissionRuns`) it goes back to software. `driver::Select`
  then switches the driver and the mode variable `0x465654`, by which the engine
  chooses what to draw (one colour per face / a colour per point). `[Display]
  SmoothShading=0` turns that off: a software game then has only the flat renderers.
- **High-res: smooth:** the mode is 8, so the game sends its smooth polygons, with bit
  `0x8` in `0x47E2DC` set in every frame (`renderer::My_Present`), so that everything
  else is drawn in software and shown with `StretchDIBits`, as the cockpit in Smooth
  Shading. `My_SmoothPoly` records the polygons with a colour per point
  (`glShadeModel(GL_SMOOTH)`).
- **Our own GL context in a software game** (`gl_present.cpp`, `CreateOwnContext`):
  created once, when the renderer wants to present through OpenGL.
- **Recording polygons** (`renderer.cpp`, `My_Polygon`): replaces the software
  rasterizer in the pointer `0x47E318`, not slot 15 of the driver table. 3D models
  (`0x44FA92`) and smooth polygons (`0x43AD10`) call it directly, past the table.
  With the new renderer on and 3 ≤ n ≤ 128 the polygon is stored (absolute points =
  relative + ViewX/Y, colour, pattern, clip rectangle from `0x47E2A6`), then the
  original function is called with the key colour and the colour is put back. These
  stay with the original code: drawing off the screen (mirrors), `FillMode` 3
  (depends on the pixels below) and the rectangles of the instruments
  (`FUN_0045b85b`, recognized by the return address).
- **Recording lines** (`My_Line`): replaces the pointer `0x47E314`, all lines end
  there. They are drawn as wide as the game's: one pixel per column or row.
- **Recording symbols and letters** (`My_Symbol`, `My_Text`): replace `0x47E31C` and
  `0x47E320`. Both are one-colour bitmaps (the fonts 8x8 and 8x16), so most of the HUD
  and the distant dots come this way. `glyph.cpp` turns each bitmap into triangles
  once: areas (letters, arrows) get slopes in place of steps in their outline, lines
  one pixel wide (scales, marks, circles) become straight lines or curves. Only the
  transparent mode (`0x47E2B0` & 0xC = 0, the only one seen) is replaced.
- **Cockpit:** the panel and the frames of the canopy are one picture of 640x480, or two
  when the pilot looks to a side. The game draws it into every frame with `0x47E324`, called from
  `0x40455F`, and then the HUD and the instruments on it. `My_Image` notices that call: what
  is drawn after it (lines, symbols, letters, rectangles) is recorded with `Poly::over`, not
  put into the 8-bit frame, and drawn sharp on top of everything. Hence the needles, scales,
  numbers and the radar are sharp in all directions of view.
- **Edges of the cockpit's picture** (`smooth_pixels.cpp`, `[Display] SmoothCockpit`): a shader
  looks how far each stair of an edge goes and replaces it by a slope, so that curves and
  slanting edges become smooth; shades of nearly the same colour blend. It only draws the tiles
  of 32x32 pixels again that changed (`UpdateSmoothed`): drawing all of it in every frame took
  59 % of the Intel graphics in place of 34 %.
- **Letters** (`glyph::Letter`): outlines of a font of Windows (`[Display]
  Font=Consolas`, bold), scaled so that its H is as large as the H of the game's font.
  Consolas Bold is the closest of the fonts every Windows 11 has: same weight and
  slashed zero. What is not a letter, digit or sign (frames, arrows of the code page)
  keeps the bitmap turned into triangles.
- **Status line of the outside views:** its rectangle is recorded as a polygon, so the
  letters over it are sharp too. In the smooth style it is translucent like the one of
  the OpenGL driver, and the scene goes on below it.
- **Lines, symbols and letters do not mark the key colour:** into the 8-bit frame they
  are drawn only where it does not have the key, i.e. over the cockpit
  (`DrawOntoFrame`). Over polygons just the sharp version is seen.
- **Ground and sky** (`FUN_0042d9a0`) are ordinary polygons, they were missing only
  because of their `FillMode`: 0 solid, 1/4 pattern of two colours (8x8 bits at
  `0x47E2B4`, bit set = `Colour`, otherwise `Colour2`), 2/5 pattern with holes (shadow,
  smoke). In a Smooth Shading game they come through `smoothPoly` with mode 6; with
  software output that becomes 0, and 2 for shadows.
- **Flames, smoke and explosions in high-res: smooth** are translucent, as the OpenGL
  driver draws them (`0x43DF07`): how many of the pattern's first 16 bits are set says
  how opaque they are. A puff of smoke (flag `0x10` in `0x47E2DC`, set at `0x4549E6`) is
  solid in the middle and fades out to its edge (`0x43DC78`). Shadows stay a pattern
  there too.
- **Patterns** are drawn with `glPolygonStipple` in window pixels. Do not average
  them: fire is a red/yellow checkerboard with yellow in the same pattern on top, the
  result is yellow.
- **Composition** (`PresentDib`, the `newRenderer` branch): the new renderer's FBO
  (MSAA) is cleared to black, `DrawPolys` draws the recorded polygons at the window's
  resolution, then the 8-bit frame goes over them with the key index (250)
  transparent, then resolve and blit to the window.
  - `DrawPolys`: the centre of a game pixel is a whole number (ortho shifted by 0.5),
    scissor from the clip rectangle, styles Flat/Grey/Wireframe/Edges. Polygons are
    filled in horizontal bands by pairing edges (`FillBands`), as the game's
    rasterizer does, half a game pixel wider because the game also fills the pixels
    its edges run through. What has no height is not drawn. Roads thinner than a game
    pixel get a thin outline (`Thin`); the game draws only some of their pixels.

## Verified facts

1. The key **must not be 0 or 7**: the game draws distant objects (dots, `0x40ADF0`)
   with them. The key is 250, one of the system's reserved colours; the game's palette
   is 10–245. The log says which reserved colours the game used. The same function
   reads the colour of the ground below the dot through `0x47E2E8`, hence
   `My_GetPixel`.
2. The re-entry guard is needed: without it the inner call was recorded once more
   with the key colour.
3. The first present of a game comes before its OpenGL context exists. Switching the
   driver that early leaves it without the context and the fonts.
4. Frames of the game: 63 polygons in the cockpit on the ground (AIR1), 200–450 in
   flight. About 32 frames per second in flight, the game's own limit.

## Causes found (2026-12-11)

- **Black area instead of polygons:** when the window is repainted the game sends the
  same frame again, without polygons (0 polygons and another DC in the log).
  `PrintWindow` in `wintest.ps1` apparently does that too, so it was on every
  screenshot. Fix: `renderer::FrameShown()` keeps the polygons of the last frame.
- **Runway stripes filled wrong, water across the runway** a fan
  from the centre of the polygon's bounding box also fills area outside, if the centre
  is not inside the polygon.
- **Black dots on edges** (fin leading edge, runway edge): pixels of the key colour
  the sharp polygon does not cover. Fix: the polygon is drawn once more in its own
  colour into a buffer of ours (`renderer::Under()`, by changing the pointer
  `0x47E290` for a moment), and that is the lowest layer of the picture.
- **The game's rasterizer does not keep EBX** (`0x45CB6A`: `xor ebx,ebx`), and MSVC
  relies on it. Hence it is only called through `SoftPolygon` and `SoftLine` (naked
  wrappers). Without them a random colour went back to the game.
- **Black shadow in a Smooth Shading game:** the software rasterizer does not know
  `FillMode` 6 and fills it black. The shim turns it into 2, as in a software game.
- **Horizontal lines on the horizon, rounded corners:** came from an outline one game
  pixel wide, replaced by the widening in `FillBands`.
- **Yellow sky in high-res: smooth:** colours of `smoothPoly` are the engine's, the
  palette index is 10 (`0x47E35C`) higher.
- **Broken HUD and instruments after a visit to original: smooth:** the OpenGL driver
  keeps the number of a display list in the symbol itself (upper byte of "bytes per
  row"), the software one takes it for a width. `My_Symbol` removes it.
- **Stray triangle on the horizon:** edges of very thin polygons cross each other, the
  bands are now also split where they do.

## Known differences from the original

- The picture of the cockpit has no more detail than in 640x480, only its edges are smooth.
  What is drawn into it (numbers on the dials, labels of the switches) stays rough.
- Distant roads are continuous; in the original they are dotted or missing in places.

## Tests (2026-12-11)

- **Same picture:** paused demos, the original against the high-res version of the same
  moment, pixel by pixel (day, night, ground, air, cockpit, outside views). After a round
  of F12 the original comes back without a single different pixel. The high-res ones
  differ only in lines, letters and roads, which are sharp on purpose.
- **Window:** 1280x960, 1600x700, 700x1000, 640x480, full screen and back, F12 in all.
- **4 minutes of SCRAMBLE.TRK** with F12 every 8 s: 29–32 frames per second in all four
  modes (the game's own limit), memory stays at 58 MB.
- GDI objects grow by 2–3 with every `PrintWindow` of `wintest.ps1`, not otherwise.

## How to test

```
cmd /c "build.cmd Release"
tools\wintest.ps1 -OutDir <scratch>\new_X -Mission AIR1.MIS -Keys F12
tools\wintest.ps1 -OutDir <scratch>\new_X -Mission AIR1.MIS -Keys F12,F12,F12,F12,F2,F12
tools\wintest.ps1 -OutDir <scratch>\new_X -Gl -Mission AIR1.MIS -Keys F12,F12,F12
```

**The S key pauses the game**, so `-Keys F2,S,F12` gives the original and the new picture
of the same moment (smoke moves even then). Without a pilot the plane in
`t_freef.mis` hits the ground at game time 12:50:23, 22 s after the start.

**Recorded flights (`game\MISSION\*.TRK`) are the game's demos**: they fly by themselves
and change views, F12 and S work meanwhile. `-Mission SWEEP2.TRK` plays one (the
simulator's parameter `p"<track>"` in place of `m"<mission>"`). Night: `PINPOINT.TRK`,
`SHIP2.TRK`; explosions and smoke: `GATTACK1.TRK`, `GATTACK2.TRK`; the longest one:
`New missions\MISSIONS\SCRAMBLE\SCRAMBLE.TRK`.

`-Keys` also takes `Shift+F12`. The screenshots are `key{n}_{key}.png`, the log is `game\shim_fsim.log` (a
`renderer: ...` line at every switch).

## Still to do

- Combat flown by a human, a flight longer than a few minutes.
