# Su-27 Flanker SCE on Windows 11: knowledge base

How the game from 1997 was made to run on Windows 11 in a resizable window, with a
sharp picture and 60 pictures per second: what was done, how, why, and what to watch
out for. What is still planned is in `PLAN.md`.

Two other documents go into more detail:

- [renderer-prototype.md](renderer-prototype.md): our own renderer, every fix in it and how it was tested
- [fsim-renderer.md](fsim-renderer.md): what was found out about the simulator's own code, with addresses

## Contents

1. [In short](#1-in-short)
2. [What is where](#2-what-is-where)
3. [From nothing to a running game](#3-from-nothing-to-a-running-game)
4. [Keys and settings](#4-keys-and-settings)
5. [How each thing was solved](#5-how-each-thing-was-solved)
6. [What we know about the game](#6-what-we-know-about-the-game)
7. [Traps](#7-traps)
8. [Decisions and their reasons](#8-decisions-and-their-reasons)
9. [How to find things out and how to test](#9-how-to-find-things-out-and-how-to-test)
10. [What is not done](#10-what-is-not-done)

---

## 1. In short

**The game is not rewritten and its files are not changed.** A small library of ours,
`flanker_shim.dll` ("the shim"), is loaded into the original programs while they start.
In their memory it redirects some calls to Windows and some functions of the game to
our own. Delete the shim and the launcher, and the original game is left.

```
Flanker.exe                 our launcher
  └─ SU27.EXE + shim        the original mission editor and main menu
       └─ FSIM.LBB + shim   the original simulator (an ordinary EXE, only named .LBB)
```

| Problem | Solution | Section |
|---|---|---|
| The installer is 16-bit, Windows 11 cannot run it | our own unpacker in Python | 5.1 |
| The game wants its CD | the shim pretends there is one | 5.4 |
| Black full screen with a small picture in the middle | an ordinary resizable window | 5.5, 5.6 |
| Letters in Smooth Shading are mirrored | the shim turns the bits around | 5.8 |
| The picture freezes in the cockpit in Smooth Shading | the shim shows those pictures itself | 5.9 |
| Only 640x480 | our own renderer, switched with F12 | 5.10 to 5.12 |
| Only 32 pictures per second | a table in the game's memory is changed | 5.13 |
| Silence after 1.5 seconds | the shim gives a lost flag back to the sound buffers | 5.14 |
| Black bars left and right on a wide monitor | the game is given a wider camera and a wider frame for the cockpit | 5.15 |

## 2. What is where

Not in git: `original/` and `game/` (the game is copyrighted; everyone needs their own copy),
`build/`, `out/` (screenshots), `re/` and `tools/_re/` (Ghidra).

| Path | What it is |
|---|---|
| `src/launcher/main.cpp` | `Flanker.exe` |
| `src/common/inject.cpp` | loads the shim into a program that is just starting |
| `src/shim/shim.cpp` | start of the shim: which program is it in, read the settings, switch everything on |
| `src/shim/hooks.cpp`, `iat.cpp` | calls to Windows and OpenGL that are redirected; F12 |
| `src/shim/cdrom.cpp` | the pretended CD |
| `src/shim/window.cpp` | the simulator's window, full screen, DPI |
| `src/shim/gl_present.cpp` | everything the shim draws with OpenGL: scaling, our renderer's drawing |
| `src/shim/driver.cpp` | the simulator's table of drawing functions, and its important memory (`driver.h`) |
| `src/shim/renderer.cpp` | F12 modes, recording what the game draws |
| `src/shim/glyph.cpp` | letters and HUD symbols as sharp shapes |
| `src/shim/smooth_pixels.cpp` | smooth edges of the cockpit |
| `src/shim/fine_space.cpp` | near things placed before the camera exactly (5.20) |
| `src/shim/editor_map.cpp` | the editor's map with the mouse wheel and dragging (5.21) |
| `src/shim/frame_rate.cpp` | pictures per second |
| `src/shim/config.cpp` | `game\flanker.ini` |
| `src/shim/log.cpp` | the logs |
| `tools/install.py`, `is3extract.py` | make `game/` from the CD |
| `tools/wintest.ps1` | test: start a mission, press keys, save screenshots |
| `tools/probe.ps1` | test: start a program and list its windows |
| `tools/re.ps1`, `ghidra_scripts/` | look into the game's machine code |

Comments in the code mention phases of the original plan: 1 launcher and shim, 2 CD,
3 window, 4 resizable window, 4b Smooth Shading at the window's resolution, 7 looking
into the game's code, 8 and 9 our own renderer, 10 switching with F12.

## 3. From nothing to a running game

1. **The game folder:** `python -I tools\install.py --source <CD>` (Python 3, standard library
   only). `<CD>` is the CD's drive, a mounted ISO, or a copy of the CD's files: the folder that
   has `su27\hd\data.z`. Without `--source` it looks in `..\Su27 Flanker Squadron Commanders
   Edition`, beside the repository. It makes `game\`. With `--force` it deletes an existing
   `game\` first, **saved missions included**.
2. **Build:** `build.cmd Release` (`Debug`, `Rebuild` as well), or open `Flanker.sln` in Visual
   Studio 2022 or newer with the C++ x86 tools (toolset v143); F5 starts `game\Flanker.exe`.
   C++20, x86, static runtime, output in `build\`. Both copy `Flanker.exe` and
   `flanker_shim.dll` into `game\`.
3. **Play:** `game\Flanker.exe`. The settings file `game\flanker.ini` is made at the first start.

A single mission, without the editor:

```
game\Flanker.exe --fsim s0 d0 m"<full path>\game\MISSION\AIR1.MIS"      software, as without Smooth Shading
game\Flanker.exe --fsim g s0 d0 m"<full path>\game\MISSION\AIR1.MIS"    Smooth Shading
game\Flanker.exe --fsim s0 d0 p"<full path>\game\MISSION\SWEEP2.TRK"    a recorded flight (demo)
```

The addresses in the code belong to this version of the game (SHA-256):

```
FSIM.LBB  bb4725ce7e5a9a170a430bb5e9d46b3f7764bd412ec414fe1053957c6446d01a
SU27.EXE  2a2b35a5c9c543aeb818926e4c4d9dff4deb92efa82d36f2cf31e7509747341f
```

Before the shim changes the game's code it checks that the expected bytes are there.
If not, it leaves that part as it is and writes `unexpected ...` into the log.

## 4. Keys and settings

| Key in the simulator | What it does |
|---|---|
| **F12**, **Shift+F12** | next / previous way of drawing, see 5.12 |
| **Ctrl+F12** | the finer 3D world (SubPixel and FinePositions) off and on, to compare, see 5.18, 5.20 |
| **Alt+Enter** | full screen and back |
| **PrtScn** | screenshot into `Pictures\Flanker`, see 5.16 |
| S | pause (the game's own) |
| F1, F2 | cockpit, outside view (the game's own) |
| numeric keypad | look around in the cockpit: 4, 6, 8, 2, slanting 7, 9, 1, 3, straight ahead 5 (the game's own) |

| Mouse on the editor's map | What it does |
|---|---|
| **wheel** | zoom in and out around the cursor, see 5.21 |
| **right** or **middle button, dragged** | move the map; a right click without moving is the editor's as before |

`game\flanker.ini` takes effect at the next start. It shows every setting with a comment; a key
that is missing (a file of an older version) is added with its default value at the next start.

| Section | Key | Default | Meaning |
|---|---|---|---|
| CD | `Emulate` | 1 | pretend there is the CD |
| Display | `Windowed` | 1 | 0 = the original full screen, with only the original renderers (5.12) |
| | `DpiAware` | 1 | Windows does not blur the picture on a scaled desktop |
| | `Renderer` | high-res-smooth | how a mission starts: `original-flat`, `high-res-flat`, `original-smooth`, `high-res-smooth`; F12 writes its choice here; empty = as the editor's Smooth Shading says |
| | `Widescreen` | 1 | the high-res modes fill a wide window, see 5.15; 0 = always 4:3 |
| | `SubPixel` | 4 | the high-res modes project the 3D world this many times finer than 640x480, see 5.18; 1 = as the original, at most 8 |
| | `FinePositions` | 1 | the high-res modes place the 3D world before the camera exactly: near ground and objects move smoothly when taxiing, see 5.20; 0 = in the game's steps |
| | `Scaling` | fit | `fit` with black bars (4:3, in widescreen hardly any), `stretch` the whole window, `integer` whole multiples only (a window smaller than 1x: as `fit`) |
| | `Filter` | nearest | enlarging 640x480: `nearest` sharp pixels, `linear` blurred |
| | `FixMirroredText` | 1 | see 5.8 |
| | `OpenGL` | 640x480 | original Smooth Shading: `640x480`, or `native` = the window's resolution (5.7) |
| | `Antialiasing` | 4 | smooth edges: 0, 2, 4, 8; high-res renderers and `OpenGL=native` |
| | `SmoothShading` | 1 | 0 = F12 has only the flat modes in a mission started without Smooth Shading |
| | `Font` | Consolas | letters in the high-res modes; empty = the game's own |
| | `SmoothCockpit` | 1 | smooth edges of the cockpit's picture in the high-res modes, see 5.11 |
| | `FrameRate` | 60 | pictures per second, 32 to 250 (less counts as 32); 0 = the original 32 |
| Capture | `Folder` | | where screenshots go; empty = `Pictures\Flanker` |
| Joystick | `HatUp`, `HatRight`, `HatDown`, `HatLeft` | Num8, Num6, Num2, Num4 | the key the simulator gets while the joystick's hat points there (look around, as in 1996), see 5.19 |
| | `Button1`..`Button4` | | empty: the game itself fires (Space), selects a weapon (Backspace), the cannon (C), the air brake (B) |
| | `Button5`..`Button16` | Tab, \`, Q, E, I, O, G, F, W, P, Num5, 3 | lock, next target, chaff/flares, jammer, radar, EOS, gear, flaps, wheel brakes, chute, look ahead, close combat mode |
| Window | all | | last position of the window, saved by the shim when the simulator closes |
| Debug | `AllStyles` | 0 | F12 also has grey, wireframe and flat with edges |
| | `TraceDriver` | 0 | log what the game draws |
| | `TraceModels` | 0 | log the 3D models the game draws, write their vertices to `game\models\dump`, see 5.17 |
| | `ReplaceModels` | 0 | Flanker 2.5 models in place of the game's (tried, not used), see 5.17 |

**Logs:** `game\shim_SU27.log` (editor) and `game\shim_FSIM.log` (simulator). The one before
is `.prev.log`; a second copy of the game running at the same time has `.<process id>.log`.
Every 5 s the simulator's log has a line `StretchDIBits: 60.0/s` or `SwapBuffers: 60.0/s`.
That is the number of pictures per second.

## 5. How each thing was solved

### 5.1 Installing without the installer

The CD has InstallShield 3, whose first part is a 16-bit program. The whole game is in
one archive, `su27\hd\data.z`. `is3extract.py` reads it (the format is described at its top;
the files inside are compressed with PKWARE "implode"), `install.py` adds the videos and
the help file from the CD. The CD can be on any drive. `install.py` refuses a destination inside
the source and a source inside the destination (`--force` would delete it), and names in the
archive that would lead outside `game\`.

Left out on purpose: `OPENGL32.DLL` and `GLU32.DLL` (Microsoft's software OpenGL from 1996; the
graphics card's own is used instead), `MFC42.DLL` and `MSVCRT.DLL` (Windows 11 has them),
the uninstaller.

### 5.2 Getting the shim into the game

`inject.cpp`. The launcher starts the game's program *suspended* and adds the shim to
the list of libraries the program needs, in memory only. Windows then loads it before
the program runs its first instruction, as any other library of the program. When the
editor starts the simulator, the shim in the editor does the same to it.

### 5.3 Changing what the game does

Three ways, all in memory:

1. **Calls to Windows and OpenGL:** a program calls these through a table of addresses (IAT).
   The shim writes its own addresses there (`hooks.cpp`, the list is at its end). In the
   code a replacement is called `My_Something`, the real function `Real_Something`.
2. **The simulator's own function pointers:** it draws through pointers so that it can
   switch between software and OpenGL. The shim puts its functions in their place.
3. **The simulator's code and data:** only where nothing else was possible.

Everything of kinds 2 and 3:

| Address | What | Why |
|---|---|---|
| `0x43AF19` | jump to `My_SetDriver` at its start | the game fills its drawing table here; ours goes in afterwards |
| `0x482D68` | slots 0 and 11 of the drawing table (all 24 with `TraceDriver`) | end of a picture; polygons with a colour for each corner |
| `0x47E314`, `0x47E318`, `0x47E31C`, `0x47E320` | pointers to: line, polygon, symbol, text | recording what the game draws |
| `0x47E324` | pointer to: picture | noticing the cockpit |
| `0x47E2E8` | pointer to: colour of a pixel | so that the game does not read our key colour |
| `0x43D1B6` | one byte, 1 → 0x7F | the map is always loaded in a form that suits OpenGL too |
| `0x462BB0` | the time of a picture, 18 values | pictures per second |
| `0x465654`, `0x47E2DC` (bit `0x8`) | which driver draws, and "output by software" | switching with F12 |
| `0x42756B` | the call of `0x44ADD1` in `FUN_00427530` → `My_TerrainVertices` | the terrain's polygons placed exactly (5.20) |
| `0x450010` | jump to `My_ModelVertices` at its start | the models' vertices placed exactly (5.20) |

### 5.4 Playing without the CD

`cdrom.cpp`. The editor goes through the drives C: to Z: and looks for one labelled
`Flanker`, then for `<drive>:\su27\cd\video\anatoly.avi`. The shim picks the highest free
letter, says its label is `Flanker`, and turns every path on it into `game\cd\...`. A real CD or
a mounted ISO still works. The simulator itself does not check.

### 5.5 An ordinary window

`window.cpp`. The original window covers the screen and has no frame. The picture is a
second window inside it, exactly 640x480, in the middle.

- The shim tells the game the screen is 640x480, so it puts the inner window at 0, 0 by itself.
- The outer window gets a normal frame. The game may no longer move or resize it.
- The inner window always fills the outer one. The game does not know, it goes on drawing 640x480.
- F10 and Alt alone do not open the window's menu, the game uses these keys.
- The game hides the mouse cursor. The shim hides it only over the picture, not over the frame.
- **DPI:** the game knows nothing about a scaled desktop (125 % etc.), so Windows would
  enlarge its picture and blur it. The shim says the program takes care of that. The
  editor is left as it was.

### 5.6 Scaling the picture

- **Software drawing** ends in one call of `StretchDIBits`. The shim changes where it draws to.
- **OpenGL drawing** goes into an off-screen buffer of 640x480. At the end of the picture
  the shim copies it into the window, enlarged (`gl_present.cpp`).

### 5.7 Smooth Shading at the window's resolution (`OpenGL=native`)

The game computes the 3D scene itself and gives OpenGL finished 2D points in a 640x480 space. The
graphics card fills the polygons, so a larger off-screen buffer is enough for sharp edges.
Text and pictures go into a second, transparent 640x480 buffer laid over it, so they keep
their size. This came before our own renderer and is off by default: the original
modes are meant to look original.

### 5.8 Mirrored letters

The game's font has the leftmost pixel in the lowest bit and tells OpenGL so
(`GL_UNPACK_LSB_FIRST`). The driver (seen on AMD) ignores it for `glBitmap`. The shim does not
pass that setting on and turns the bits around itself.

### 5.9 The picture froze in the cockpit

In Smooth Shading the game still draws the cockpit by software and puts it into the same
window. Once OpenGL has drawn into a window, today's drivers no longer show such a
picture. The shim therefore shows it through OpenGL as well (`glpresent::PresentDib`).

### 5.10 Our own renderer ("high-res")

**The idea:** let the game do all the work as before, and record the polygons, lines,
symbols and letters it draws. Then draw them once more with the graphics card, at the
window's resolution. The game draws finished 2D shapes in the right order, from back to
front, so no 3D calculation is needed.

**The difficult part** is what should stay as the game drew it, mainly the cockpit: where
does it cover the scene? The answer is a **key colour** (palette index 250, which the game
never uses):

1. The game calls its function for a polygon; it gets `My_Polygon`.
2. That records the polygon and lets the original draw it into the game's own picture,
   **but in the key colour**.
3. The cockpit and whatever else comes later is drawn over it as always.
4. In the end the key colour in the game's picture marks exactly where the scene is seen.

Four layers are then put together, from the bottom:

| Layer | Resolution | What for |
|---|---|---|
| the picture as the game would have drawn it (`renderer::Under`) | 640x480 | pixels at edges that the sharp polygons do not quite cover |
| recorded polygons, lines, symbols, letters | the window's, with antialiasing | what it is all about |
| the game's picture, the key colour transparent | 640x480, edges smoothed | the cockpit and the rest |
| what the game drew after the cockpit | the window's | instruments, HUD (5.11) |

**Letters and symbols** are small bitmaps in the game. `glyph.cpp` draws letters with a
Windows font of the same height (Consolas Bold), and turns symbols into smooth shapes.

**Two styles:** *flat* has one colour for each surface, as software drawing; *smooth* has
colours that blend, and translucent smoke and fire, as Smooth Shading. The game decides by
its mode what it draws, so the mode is switched too. For smooth, the game runs its OpenGL
driver with a switch of its own, "output by software" (it uses it for the cockpit); everything
then goes through the functions that we record.

### 5.11 The cockpit

The panel is a ready-made picture of 640x775 and its neighbours (5.15), and everything on it (needles, scales, numbers,
radar) is drawn over it with the same functions as the HUD. That gives two separate jobs:

- **Instruments:** what comes after the panel's picture is kept out of the game's own picture
  and drawn sharp on top. Looking around changes nothing about that: the game just moves the
  picture and adds the one of the side.
- **The panel itself** cannot get more detail, it has none. But its edges can be smooth: an
  edge that is slightly slanted looks like a staircase, so a shader finds each stair and replaces
  it by a slope. It looks far along an edge and is slow, so only the parts of the panel that
  changed are done again.

### 5.12 F12

1. **original: flat**: software, 640x480
2. **high-res: flat**: our renderer
3. **original: smooth**: the game's Smooth Shading, 640x480
4. **high-res: smooth**: our renderer

The game can start with both of its drivers ready only if it starts with Smooth Shading. The
shim therefore always starts it that way, and when the mission runs it goes back to
what was asked for. The key is caught in `PeekMessageA`, the game never sees it. Nothing is lost:
the simulator has no use for F12 (checked 2026-12-12). Its keys go through `FUN_00419e90` (live)
and the switch in `FUN_004381d0` (recordings); F1 to F11 (scan codes 0x3B..0x44, 0x57) are the
views, F12 (0x58) is not there, no instruction compares with 0x58 or with VK_F12 (0x7B), and the
simulator never asks `GetKeyState` or `GetAsyncKeyState`. The editor is left alone.

The choice is written to `flanker.ini` at once (`[Display] Renderer`) and the next mission
starts with it. It counts more than the editor's option Smooth Shading. Without a choice a mission
starts in high-res: smooth; an empty value leaves it to the editor's option.

The high-res renderers show their pictures through OpenGL in the shim's window. In the original
full screen (`Windowed=0`) F12 has only the originals, and a mission that should start in high-res
starts as the editor's option says. If a window has no OpenGL output (no context, no framebuffer
objects), the shim goes back to the original at the first picture, says so in the title and
leaves the high-res renderers out of F12.

### 5.13 60 pictures per second

It was not slow, it was waiting: a table in the game says 31 ms for each picture, i.e. 32 per
second. The shim writes 16 ms into all its rows, makes Windows' clock finer
(`timeBeginPeriod(1)`), and shows the pictures in step with the monitor.

**The flight is not faster.** The simulation has its own steps, 16 per second with 8 steps
of the flight model in each, as many as the time that passed takes. The same flight at
32, 60 and 120 pictures per second had the same clock, speed and height after 14 s.
Recorded flights may look less smooth, they have only 16 steps per second.

### 5.14 Sound

The game went silent 1.5 seconds after the start. It plays its sound (11 kHz, 8 bit, mono) with
four buffers in a circle. When one has been played, it zeroes all of the buffer's flags
(`0x4346CA`), not just "done". Windows 95 did not mind; Windows 11 refuses a buffer without
the flag "prepared", and the game then waits for that buffer forever. `My_waveOutWrite` in
`hooks.cpp` gives the flag back.

### 5.15 Widescreen

Only in the high-res modes. The middle 640 pixels stay exactly what they were (60 degrees),
the world goes on to the left and right of them: about 75 degrees in 16:9. `Frame::extra` pixels
of the game are added on each side, at most 320 (8:3). All in `renderer.cpp`:

- **The scene** (`My_Scene`). The game throws away what its camera does not see, before anything
  is drawn. While its scene function (`0x4504D7`) runs, the camera sees further: its horizontal
  scale (+0x1A) is made smaller and its half width in pixels (+0x20) larger by the same factor, so
  every point stays where it was; its width (+8) is what the sky and the ground are made from.
  The game's own drawing still ends at its clipping rectangle, only our polygons go on.
- **The sky and the ground** (`FUN_0042d9a0`) do not use the scale. They put the bands of the
  sky and the ground under them at the corners of the picture (width +8, height +0xA) and reckon
  how high the horizon is there from the view's half width and half height at a distance:
  10000 and 7500 at 17320 (+0xE5, +0xE7, +0xE9, 60 degrees across). The half width is made larger
  by the same factor as well; without that the horizon of the sky was stretched sideways and in
  a bank lay at another angle than the terrain's: hills stood in the sky and the sky showed
  between them (found 2026-12-12, `Camera::viewX`).
- **The cockpit** (`My_Cockpit`). It is five pictures side by side: in front 640x775, left and
  right of it 320 each, and two more below at the far ends. The game shows a window of 640
  pixels of that, and moves it when the pilot looks around. While its cockpit function (`0x425534`)
  runs, it is given a frame that is wider (`Target`, `Stride`, the clipping rectangle) and the
  view centre is moved by the same amount. It then puts in the neighbouring pictures and
  instruments by itself. The middle is copied back into the game's frame, the sides are
  shown from the wide one.
- It looks for what is in sight only when the pilot turns his head; `0x4631B4` |= 0x10 makes it
  do so when the window changes its shape.
- **The status line** of the outside views is stretched to all of the width.

The map (F10) stays 4:3.

### 5.16 Screenshots

PrtScn saves the next picture as a PNG, as large as it is in the window, without the black bars
(`capture.cpp`). It is read back from OpenGL just before the picture is shown, in each of the
three places that show one: our new renderer, the 8-bit frames, the game's own Smooth Shading.
Without OpenGL it is the 640x480 frame itself. The file is written on a thread of its own, so the
game does not stop; the window's title names it for a few seconds.

Windows 11 opens its Snipping Tool on PrtScn, and a program gets no key press for it. A low-level
keyboard hook therefore takes the key, but only while the simulator's window is in front and no
other key (Win, Alt, Ctrl, Shift) is held. Everywhere else PrtScn does what it always did.

**Video** is left to Windows' Game Bar (Win+Alt+R, into `Videos\Captures`).

### 5.17 3D models (tried)

The game draws each 3D model with `FUN_0044e65c`. An aircraft is a tree of parts, each with its own
matrix. A detour there (`models.cpp`) gets each model with its position and rotation relative to
the camera, before anything is projected. With that, the Su-27 of Flanker 2.5 (textured, 1,359
triangles, converted from its `.cmd` format) was drawn in place of the game's own, in the
high-res modes: same place, the game's shadow and weapons kept, gear up or down as in the game.

It works, but **it is not used**: the game's own models should keep their look, made more
detailed if anything, with 2.5 only as a source of ideas. The code is there, off unless
`[Debug] ReplaceModels=1`. How it works, how to set it up again, what the game's model data look
like and the `.cmd` format: `docs/f25-models.md`.

**The game's own models as OBJ:** with `[Debug] TraceModels=1` the shim writes every model it draws
(vertices, levels of detail, faces with their colours) and every 3 s the whole tree of the nearest
aircraft (each part's matrix and pivot, the colours of its paint scheme, the palette) to
`game\models\dump\`. `tools\shapes\tree2obj.py` puts that together into an OBJ with a group
per part, its MTL, and `parts.json` with each part's pivot and axes. The game's shadow is left out.
Use F2 with `*` so that the own aircraft is the nearest. Faces are type 2 (front and back colour,
normal), 3 (pattern, decals), 4 (only far away), 0 and 1 (lines); colours as `FUN_00434860`.

**More detailed versions of the game's Su-27** (by the Codex CLI and by Meshy), with the outline
and attachment points kept, hardly changed the look: put aside. Details in
`docs/f25-models.md`.

### 5.18 The finer scene (SubPixel)

Only in the high-res modes. The game projects the 3D world onto whole pixels of 640x480. With
`[Display] SubPixel=4` it projects onto pixels 4 times finer, with no change to its code (all in
`renderer.cpp`):

- **The camera** (`My_Scene`). While the scene function (`0x4504D7`) runs, the half width and half
  height in pixels (+0x20, +0x22) and the width and height (+8, +0xA) are made N times larger,
  together with the widescreen change (5.15). The scale (+0x1A) stays. The game then draws the same
  view into a picture N times larger, by itself. What it throws away, its levels of detail and its
  clipping come out the same: a paused frame had the same 1,138 polygons with 5,062 points either
  way, in the same order, and the same after rounding. The clipping rectangle and the view centre
  stay those of 640x480.
- **What the scene draws with** gets the finer coordinates: polygons (`My_Polygon`), lines,
  symbols, text, `GetPixel`, and one pixel (`0x47E310`, the driver's slot "span": `FUN_0045be85(x,
  y, colour)`, the dots of distant objects from `0x40AEA8`). Each records them divided by N
  (`g_sub`, floats) and gives the game's own functions the rounded ones (`Coarse`): the key colour,
  the layer under, `GetPixel`. A dot is recorded as a pixel of the game at its exact place (a line
  without length). `[Debug] ReplaceModels` divides its projection by N too (`renderer::SubPixel`).
- **Ctrl+F12** switches between N and 1 while flying, to compare; the title says which.

What it changes: distant aircraft and objects have their exact shape instead of steps of a whole
pixel, and thin distant terrain (roads, the edges of fields, the coast) keeps its real width.
Rounded to whole pixels it alternated between no height and a whole pixel, which made the
horizon flicker in motion.

What it does not change: near things moving in steps, a slow roll on the runway most of all.
The game places them coarser than any projection, before it projects; 5.20 is about that.

N is 1 to 8. 8 works too (take-off, cockpit, no overflow seen: the coordinates are 16-bit, the
scene's polygons reach about 455 pixels of the game from the centre, at 8 times that is 3,640),
but in a window 1440 pixels high it looks no different from 4: a pixel of the game is only 3
pixels of the window there.

### 5.19 The joystick

Both programs read it the same way (editor `FUN_0041b1ac`, simulator `FUN_00402960`):
`LoadLibrary("winmm.dll")`, `joyGetPosEx` through `GetProcAddress`, `joySetCapture(hwnd, 0, 100,
FALSE)` only to find out whether there is a joystick, then `joyGetPosEx(0)` with the flags `0x18F`
(X, Y, Z, R, buttons and `JOY_RETURNRAWDATA`). Neither handles the `MM_JOY*` messages a capture
sends. With the raw data, Windows 11 gives the device's own units, not 0..65535: a joystick with
14-bit X and Y gave 0..16383 (centre 8191), its twist (R) and slider (Z) 0..255. Everything fits
into the game's signed 16-bit arithmetic.

**"No joystick" in the editor (fixed).** Today's `joySetCapture` (`winmm.dll`) counts the captures of a
process and never counts them down: from the third call on it fails with `MMSYSERR_NODRIVER` (6),
even after `joyReleaseCapture`. Measured outside the game with `tools\joy.ps1 -Capture 4`: 0, 0, 6,
6. The editor captures each time its joystick dialog opens, so the third time (after two
calibrations, or one and a flight) it said the joystick does not exist, and then switched the
joystick off in `su27.ini`. The simulator captures once and was not affected. The shim answers
`joySetCapture` and `joyReleaseCapture` itself (`joystick.cpp`): the window and the number are
checked, the joystick must answer `joyGetDevCaps` and `joyGetPos`, and winmm's capture (a timer
that sends messages no one reads) is not made.

**How the simulator turns the stick into controls** (`FUN_00411280`, every picture):

- whether it flies with the joystick: byte `0x3C` of `su27.ini` (the editor's option, `0x462A28`).
  The command line's `j` is not it.
- `joywin.ini` (86 bytes, written by the editor's calibration, read to `0x47E930` by
  `FUN_00411500`): byte 1 which axes (1 X, 2 Y, 4 rudder, 8 throttle), 16 words for the buttons,
  then for X, Y and R the centre, the dead zone (always 0: the editor subtracts the highest value
  from itself), the lowest and the highest raw value.
- the editor's calibration (`FUN_0040fc3f` when the dialog opens, then every tick of its timer
  `FUN_004105f2`): the first 16 readings give the centre, so the stick must be still then. The
  lowest and highest values start at centre - centre/2 and centre + centre/2 and only grow when
  the stick goes past them (`FUN_00410921`; readings of 0 and above 7/3 of the centre do not
  count). The dialog's bars are drawn against these values, so they look right even if the stick
  never went to its ends.
- when a flight starts, the centres are taken again from where the stick is (`FUN_004115e0`).
- a deflection is (raw - centre) against the distance from the centre to the lowest or highest
  value, at most 1; the control is its square, times `0x1000`, minus the keyboard trim: roll
  `0x462A36` from X, pitch `0x462A34` from Y, rudder `0x462A38` from R. The throttle
  (`0x462A3A`, 0..`0x1000`) goes through a table: `joywin.ini` had raw 4 -> full, 255 -> none.
- buttons: only the first 4 of the joystick, through the table of `joywin.ini` (the editor's
  default: each button one bit). Button 1 does what Space does (`0x462A32` bit 1, set by the key
  handler `FUN_00419e90` for scan code `0x39`), button 2 the bit of the keys 0, Backspace and
  Caps Lock (`0x0B`, `0x0E`, `0x3A`), buttons 3 and 4 are passed on as the keys C and B
  (`FUN_00453310` with `0x2E` and `0x30`, from `0x406AD6`). The others are not read.

**The hat, and other buttons as keys.** The game reads neither the hat nor more than 4 buttons:
its flags lack `JOY_RETURNPOV`. In 1996 a hat came as combinations of the 4 buttons (the editor's
joystick types *Flightstick Pro* and *ThrustMaster* fill the button table so), and the game turned
them into the keypad's 4, 6, 8 and 2 (`0x406A71`): looking around, one step per key. Today's
joysticks report the hat as an angle (POV). `[Joystick]` in `flanker.ini` gives each direction of
the hat and each of the 16 buttons a key; by default the hat has the keypad's 8, 6, 2 and 4 and
buttons 5 to 16 the commands of the Thrustmaster files that came with the game (`game\New
missions\JOYSTICK\*.M50`, the game's keys with their meaning): Tab lock, \` next target, Q
chaff and flares, E jammer, I radar, O EOS, G gear, F flaps, W wheel brakes, P chute, keypad 5
straight ahead, 3 close air combat. Buttons 1 to 4 stay empty, the game has them.
`joystick::Poll` (from `My_PeekMessageA`, every 10 ms at most) reads joystick 0 with
`JOY_RETURNPOV | JOY_RETURNBUTTONS | JOY_RETURNRAWDATA` and posts `WM_KEYDOWN`/`WM_KEYUP` with the scan code to the
window that has the keyboard focus, so only while the simulator is in front. The game takes the
scan code from the message (`FUN_004041d0`, extended keys get `0x20` added), not the virtual key:
the place of the key, not its letter. The names in `[Joystick]` therefore give the scan codes of
a US keyboard (the game's manual), whatever the layout; on a Slovak one `MapVirtualKey` would
have swapped Y and Z. A diagonal of the hat holds two keys. The hat's keys repeat while held with
the keyboard's delay and speed (Windows' settings), so the keypad's view keys keep turning the
view (one step per key, measured with posted keys). Buttons do not repeat: a button held a moment
too long would switch the gear twice. Tried with a Thrustmaster-like joystick (14-bit X and Y,
twist, slider, 16 buttons, hat; Marek, 2026-12-12): the hat turns the view, and stick, rudder
and throttle work together with it. `Ctrl+` before a key holds Ctrl with it (the game reads Ctrl from its messages, Shift
from `GetKeyState`, so Shift is not offered).

**It misbehaved in flight: an unfinished calibration.** The `joywin.ini` saved by the editor had X
and Y 4096 to 12288 and R 64 to 192: exactly the starting values of the calibration around a
centre of 8192 and 128, so the stick never went to its ends while the dialog was open. With
that, half the travel of the stick gives a full deflection (and a quarter a quarter, the curve
is a square). Calibrated again with the stick, the twist and the slider moved to both ends, it
flies right (Marek, 2026-12-12): X 400..16383, Y 519..16375, R 20..255, the controls reach
±`0x1000` only at the ends and the throttle follows the whole slider. The ends do not reach 0
because readings of 0 do not count. The buttons were not tried yet. With the stick still, the controls were 0 (roll, pitch, rudder) and the throttle
followed the slider. The shim logs it now: `joyGetPosEx` with the raw values while they change
(at most 5 times a second, 400 lines), and in the simulator also the `joywin.ini` values and the
controls the flight model got from the reading before (`before: roll ... throttle ...`).

### 5.20 Near things without steps (FinePositions)

Taxiing slowly, the stripes of the runway and other near things jumped, a little now and then;
in the air everything was smooth. `fine_space.cpp`, only in the high-res modes, **Ctrl+F12**
switches it off and on together with SubPixel.

**Why it jumped** (measured 2026-12-12, outside view, `T_FTOFF.MIS`). The game puts every vertex
into camera space as a 16-bit number before it projects. `FUN_00427220(transform, shift)` prepares
that: the model's or tile's offset from the camera (+0x12, ints) `>> shift`, times the camera's
scale (+0x1A..+0x1E: the view is x = ±z, y = ±z there, 0.26 to 0.53), rounded; the unit is then
`2^shift / scale` units of the game. The vertex functions `0x44ADD1` (2 coordinates) and `0x44B000`
(3) apply it. The terrain is a tree of tiles of 65.5 km down to 4 km (`FUN_00442bb0`,
`FUN_00442510`, the transform `0x484D10`, shift 7, 5, 3; shift 1 is only the dots on the ground,
`FUN_0040aee9`). The runway lies in a tile of 4 km with shift 3: steps of 15 to 30 units of the
game (0.5 to 1 m), and the whole runway jumps by one when the camera has gone that far. A 16-bit
transform cannot be finer for a tile that size. Models have shift 0 mostly: steps of 2 to 4 units.

**What the shim does.** It computes the vertices itself, in place of `0x44ADD1` for the
terrain's polygons (the one call at `0x42756B` in `FUN_00427530`) and of `FUN_00450010` for the
models (both of their vertices at once): from the exact offset and matrix (+0x00, +0x12, +0x68,
the camera's scale), in the finest unit that fits that one call: the largest coordinate below
8,000, from 1/16 of the game's unit up, never coarser than the game's. 8,000 because the
game's clipping (`0x410B6C`) computes in 16 bits with sums of two coordinates of two vertices,
such as `(z0 - x0) - (z1 - x1)`; at first it was 16,000 and the runway's big polygon under the
camera overflowed into a wrong triangle (Marek, after landing; a check of every edge counted
such overflows while taxiing with 16,000 and none with 8,000). The outcode flags are
those of the game's functions (z ≤ 1, x and y beyond ±z), and so is the returned AND of them.
That every call has its own unit does not matter: the clipping and the projection after it
(`FUN_00410ff9`, `FUN_004110ac`) compare x and y with z and divide by z, the unit cancels out.
Not touched: the transform itself (other code reads its exponent +0x69, `FUN_0044ce90`), and the
projected mode (+0x1E = 1, `FUN_00427480`).

Measured on the same taxi and take-off (both in each picture, the error of the corners' place on
the screen against the exact one, near ones 3 to 60 m ahead, in quarter pixels of the game):
terrain 21 on average, at most 210, now 0.69 and at most 12; models 1.3 and 3.3, now 0.18 and
0.48. Marek, taxiing: it looks a lot better (2026-12-12).

The positions themselves are still whole units (3.1 cm: 32 units per metre, measured against
the HUD 2026-12-13; the altitude is `pos.y >> 5` metres) and change in steps of the simulation
(1/128 s, 5.13). That is far less than before; moving the drawn position ahead between the steps,
as recordings do (`0x407C30`, `0x462B98`, at most 20 ms there), is not done.

### 5.21 The editor's map with the mouse

The editor's map had no wheel and could not be dragged: in 1996 it had only Zoom In, Zoom Out,
Previous Scale and Entire Map (menu View, toolbar, grey + and -), the tool Pan (Ctrl+M: drag, the
map moves when the button is let go) and the scroll bars. `editor_map.cpp`, only in the editor
of SCE 1.5 (time stamp `0x3395920E`, image size `0x8B000`).

**How the editor's map works** (SU27.EXE, found 2026-12-12). The map window `CMapeWinView`
(`0x45E110`, an MFC `CWnd`, its `m_hWnd` at +0x20) hands the mouse to the map object
(`0x453134`) through `FUN_0042a77f`, which passes it to the current tool. The object, packed:
+0x04 and +0x06 the window's width and height (shorts), +0x12 the centre north (±3,200,000),
+0x16 the scale (0xC80 up to 16,000,000 = the whole map), +0x1A the centre east (±6,400,000),
+0x22 "recompute at the next drawing", +0x8CE.. a ring of 40 views for Previous Scale. Its message
map is at `0x44A8F8`: WM_LBUTTONDOWN/UP/DBLCLK, WM_MOUSEMOVE, WM_RBUTTONDOWN (cancels Pan and
Zoom, opens the context menus on the press), WM_HSCROLL/VSCROLL; no wheel, no middle button.
Functions: `FUN_0041c020(map, &east, &north, x | y << 16)` the point of the map under a pixel
(the centre + an offset that depends only on the scale and the window), `FUN_0042e710(map,
draw)` keeps the scale within its limits, puts the view into the ring, updates the scroll bars and
the toolbar, draws if asked; `FUN_004071c7(map)` draws; `FUN_00419c5c()` the scroll bars. Zoom In
is the tool `0x42a85d` (a click halves the scale there, a box fits it), Zoom Out `FUN_0042e91b`
doubles it, Pan is the tool `0x42a83e`. All are `__thiscall`/`__fastcall` of MSVC and keep EBX.
Command numbers: `tools\res.py game\SU27.EXE` lists the menus, keys and texts.

**What the shim does.** A `WH_GETMESSAGE` hook of the editor's thread sees the mouse before MFC:

- **wheel** over the map window: each notch the scale by √2, the point under the cursor stays
  (its offset from the centre grows with the scale); out to the whole map the map is centred as
  Entire Map does it, the editor cannot move it there. Each notch goes into Previous Scale.
- **middle button**: dragging moves the map at once, the point under the cursor stays under it.
- **right button**: held, and moved more than a few pixels, it drags as the middle one. Let go
  without moving, the editor gets its press then, and its context menu opens on the release
  instead of the press. At the whole map there is nothing to move, the press goes to the editor
  at once.
- During a drag each picture is drawn without the ring; the drag goes into it once at the end.

Marek: dragging with the right button and zooming with the wheel work (2026-12-12).

## 6. What we know about the game

### Files

| File | What it is |
|---|---|
| `SU27.EXE` | editor and main menu (MFC 4.2, ordinary Windows graphics) |
| `FSIM.LBB` | the simulator, 565 kB, an ordinary 32-bit EXE; SCE 1.5 has the time stamp `0x33969070` and the image size `0x12A000` in its header, the shim changes the code and data of no other (`shim.cpp`) |
| `FSIM.EXE` | simulator of version 1.0 (1995), not used |
| `MAP.LBB`, `MAP0.LBB` | the map (Crimea) |
| `SHPLIB.LBB` | 3D models |
| `SW00.IMG` to `SW07.IMG`, `SU27.PCX` | pictures (not looked into) |
| `TECH.DAT` | technical data |
| `MISSION\*.MIS`, `*.TRK` | missions, recorded flights |
| `cd\su27\cd\Video\*.AVI` | videos in Indeo 3.2, which Windows 11 does not have |
| `cd\su27\cd\HELP\FLANKER.HLP` | help in a format Windows 11 cannot open |

The formats of the data files were not needed and are not known. In a mission file the time of
day is the number at offset 8, in 1/16 s.

### The simulator

- **Start:** `fsim.lbb [g] s0 d0 m"<mission>"`; `g` = Smooth Shading, `p"<track>"` in place of `m` plays
  a recorded flight. The options are in the editor under *File → Program Setup → Preferences →
  Other*.
- **Always 640x480**, software and OpenGL alike. The software picture has 256 colours; 10 to 245
  are the game's, the rest are reserved for Windows.
- **It draws back to front,** finished 2D polygons. There is no depth (z-buffer), neither in
  software nor in OpenGL.
- **Drawing goes through a table of 24 functions** at `0x482D68`, filled for mode 1 (software)
  or 8 (OpenGL). There is also a mode 2, never used, with the same picture as software.
- **Models skip the table** and call the polygon function through the pointer `0x47E318`.
- **The end of a flight** is the dialog "Do you want to return to Mission Editor?".
- **Other things it uses:** sound with `waveOut*`, the joystick with `joySetCapture`, `joyGetPosEx`
  and `joywin.ini` (5.19), TCP/IP for several players (`WSOCK32`). Videos and help are started as
  `mplayer` and `winhlp32` with paths on the CD (the shim turns them into `game\cd\...`).
- **Saved games** go to `HKLM\Software\SSI\SU27\SavedGames`; Windows redirects that to the
  user's part of the registry by itself, nothing needs to be done.

### The editor

- It draws its map into an 8-bit picture as large as its window, with a palette of its own;
  that it gets 32 bits per pixel from `GetDeviceCaps` does not bother it.
- Options of the simulator, under *File → Program Setup → Preferences → Other*: `Smooth
  Shading`, `Autoswitch to resolution 640x480` (the original ran full screen, at the desktop's
  resolution or at 640x480) and `Use Microsoft DirectX` (never looked into).
- Without the CD it says "No CD/correct files - Please, insert the Flanker CD-ROM" (5.4).

### Addresses worth knowing

All with meaning and types in `src/shim/driver.h`, more in [fsim-renderer.md](fsim-renderer.md).

| Address | What |
|---|---|
| `0x47E290` | where software drawing goes (a pointer to 8-bit pixels) |
| `0x465084` | the 640x480 picture |
| `0x47E2A2`, `0x47E2A4` | centre of the view; all points are relative to it, y goes down |
| `0x47E2A6` | the clipping rectangle |
| `0x47E2AE`, `0x47E2B2`, `0x47E2B4` | colour, kind of filling, pattern |
| `0x465654` | mode: 1 software, 8 OpenGL |
| `0x47E2DC` | flags: `0x8` output by software, `0x10` the next polygon is smoke |
| `0x4629F4` | step of the start, 7 = the mission runs |
| `0x44E65C` | draws the 3D models |
| `0x4381D0` | main loop of the simulation |
| `0x436750` | waits and shows the picture |

## 7. Traps

These cost the most time.

- **The game's drawing functions do not keep the EBX register**, and our compiler relies on
  it. They are only called through the small wrappers in `renderer.cpp` (`SoftPolygon`, `SoftLine`, ...). Without
  them colours are random.
- **A repaint of the window sends the same picture again without any polygons.** Hence
  our renderer keeps the polygons of the last picture. A screenshot with `PrintWindow`
  counts as a repaint as well.
- **The first picture comes before OpenGL is ready.** Nothing may be switched until the
  mission runs (`driver::MissionRuns`).
- **Key colour:** 0 and 7 cannot be used, the game draws distant objects with them.
- **The OpenGL driver hides a number in the upper byte of a symbol's width.** Software then takes it
  for the width and the HUD falls apart. `My_Symbol` removes it.
- **Filling mode 6** exists only for the OpenGL driver. Software fills it black.
- **Patterns must not be averaged.** Fire is a red and yellow chessboard with yellow in the same
  pattern on top; the result is yellow.
- **Polygons must be filled as the game does it** (`FillBands` in `gl_present.cpp`): in horizontal
  bands and half a pixel wider. A triangle fan gives wrong shapes, some polygons are not convex.
- **Screenshots in full screen are old.** The graphics driver shows full screen past the desktop. Only
  DXGI desktop duplication sees the real picture.
- **The original's frame time is a table, not one number.** When a picture is late, the game goes
  one row down, to a slower one. All rows have to be changed.
- **All `joyGetPosEx` calls of a process must agree on `JOY_RETURNRAWDATA`.** winmm keeps one
  mode per joystick (`joyGetPosEx`, `0x10010263`): a call that asks for the other one unacquires
  the DirectInput device, sets `DIPROP_CALIBRATIONMODE` and acquires it again. The shim's own
  reading of the hat without raw data, every 10 ms, left the game's stick, rudder and throttle
  at the centre for a whole flight (5.19).
- **winmm's `joySetCapture` works only twice in a process** (5.19). A test of the joystick
  dialog passes twice and fails the third time.
- **A synchronized folder** (OneDrive and the like) may lock files while they are built. If it gets
  in the way, keep the repository, or at least `build\` and `game\`, outside it.

## 8. Decisions and their reasons

- **No rewrite.** There is no source code, and rewriting the machine code would take many months. What
  was missing (window, CD, sharpness) can be had from outside.
- **C++, 32-bit, no other libraries.** The shim runs inside a 32-bit game.
- **OpenGL for our renderer, not Direct3D.** The game draws into the same window with
  OpenGL anyway, one context can be used for both.
- **The originals stay original:** 640x480 with jagged edges, as in 1997. Sharpness is what the
  high-res modes are for.
- **high-res: flat keeps the bands in the sky** of the original. high-res: smooth blends them.
- **Letters in Consolas Bold:** of the fonts every Windows 11 has, the closest to the
  game's (same weight, zero with a slash).
- **Integrated graphics are enough.** On a laptop with two cards Windows gives an unknown
  program the saving one. Measured: integrated Intel graphics manage about 230 pictures per
  second, and the dedicated card draws exactly the same picture. For a test, the NVIDIA card can be chosen with
  the environment variable `SHIM_MCCOMPAT=0x800000001`, set before the game is started.
- **A change in the picture is done only when** screenshots of the original and the new one have
  been compared side by side.

## 9. How to find things out and how to test

### Looking into the game's code

Ghidra 12.2 and JDK 25 go into `tools\_re\` (addresses for download at the top of `re.ps1`).

```
& .\tools\re.ps1 -Import                                   once, takes minutes
& .\tools\re.ps1 -Query "dec:0043af19" -QueryOut re\out\q.txt
& .\tools\re.ps1 -Gui
```

| Query | Result |
|---|---|
| `dec:ADDR` | the function as C |
| `dis:FROM-TO` | machine instructions |
| `refs:FROM-TO` | who uses these addresses |
| `callers:ADDR` | who calls the function |
| `mk:ADDR` | as `dec`, for code Ghidra did not recognize as a function |
| `grep:REGEX` | every instruction whose text matches, e.g. `"grep:\+ 0x69\]"` for who reads a field (no comma in it) |

What worked well: first let the shim log calls (`TraceDriver=1` for drawing), so it is
clear what the game really does. Only then read the code around it.

### Testing

```
powershell -NoProfile -ExecutionPolicy Bypass -File tools\wintest.ps1 -OutDir out\t -Mission AIR1.MIS -Keys F2,S,F12,F12,F12,F12
```

It starts a mission, presses keys in its window, saves a screenshot after each and closes the
game. The help at its top says more. The simulator is up in about 1 s. First check that no
game is running already.

- **The same moment in all modes:** pause with S, then F12 four times.
- **Is the original untouched?** After a full round of F12 it must not differ by a single pixel.
- **Recorded flights fly by themselves,** so they show a lot without a pilot. Day: `SWEEP1.TRK`,
  `SWEEP2.TRK`; night: `PINPOINT.TRK`, `SHIP2.TRK`; explosions: `GATTACK1.TRK`, `GATTACK2.TRK`; the
  longest: `game\New missions\MISSIONS\SCRAMBLE\SCRAMBLE.TRK`.
- **A test that presses F12 changes the mode of the next mission** (`Renderer` in `flanker.ini`): put
  the file back afterwards.
- **A crash every time at the same moment:** in `T_FREEF.MIS` without a pilot the plane hits the ground at
  game time 12:50:23. Good for comparing the flight before and after a change.
- **Outside view close up:** F2, then the keypad's `*` zooms in (`Multiply` for wintest), `/` out,
  2 4 6 8 move around the plane.

Helpers in `tools\test\` (the help is at the top of each):

| Script | What it does |
|---|---|
| `run.ps1` | build, `wintest.ps1`, then the lines of the log that match; pictures in `out\test\<name>` |
| `test_install.py` | tests of `install.py`, no CD needed: `python -I tools\test\test_install.py` |
| `grid.ps1`, `four.ps1` | pictures side by side, labelled; `four.ps1` cuts them to the game's 4:3 picture |
| `perf.ps1` | GPU, CPU and memory of the simulator during a recorded flight |
| `sound.ps1` (+ `AudioMeter.cs`) | is there sound: the peak level of the simulator's audio |
| `objs.ps1` | reads the simulator's memory while it runs (the cockpit's objects) |
| `peek.ps1` | starts a mission and reads the simulator's memory with a few lines of PowerShell (`-Read`) |
| `SendKey.cs` | a real key press (PrtScn), only while the simulator is in front |

**A release:** change the version in `src\common\version.h`, then `tools\release.ps1` builds Release and
packs `out\release\su27-flanker-sce-remastered-<version>.zip`; it goes to a GitHub release of the tag `v<version>`.

`tools\joy.ps1`: what winmm says about the joysticks, with the game's flags (`-Flags 0x18F`), while
moving (`-Watch 10`) and the capture limit (`-Capture 4`); run it with the 32-bit PowerShell
(`C:\Windows\SysWOW64\WindowsPowerShell\v1.0\powershell.exe`). `wintest.ps1 -Joystick` (also
`run.ps1`) flies with it; the joystick must also be on in the editor (`su27.ini`, 5.19).
Without Ghidra, `dumpbin /disasm` of Visual Studio reads `FSIM.LBB`, `SU27.EXE` and Windows' own
DLLs (`C:\Windows\SysWOW64\winmm.dll`).

`tools\pe.py`: the header and imports of a PE file. `tools\res.py`: the menus, keys and texts of a PE
file with their command numbers. `tools\imm.py`: where a value appears in the code of
`FSIM.LBB`. `tools\shapes\tree2obj.py`: a model of the game as OBJ (5.17); `tools\shapes\objgroups.py`:
keeps or drops groups of an OBJ. `tools\f25\`: Flanker 2.5
(`docs/f25-models.md`).

## 10. What is not done

### Limits of the picture

- **The panel of the cockpit has no more detail than in 640x480.** Its edges are smooth and the
  instruments on it sharp, but the numbers on the dials and the labels are part of the picture.
- **Corners of the scene's polygons lie on a grid 4 times finer than 640x480** (5.18); the
  cockpit and everything 2D on whole pixels, because that is what the game sends.
- **Positions are still whole units of the game (3.1 cm)** and the simulation goes in steps of
  1/128 s (5.20); the drawn position could be moved ahead between them as in recordings.
- **The original modes and the map are 4:3.** Only the high-res modes are wide (5.15).
- **Distant roads** are continuous in the high-res modes, the original shows them dotted.

### Not tested

- a fight flown by a human, a flight longer than a few minutes
- the whole way through the editor: start a mission, fly, come back, start another
- the mouse in the simulator: its position is not converted to 640x480 (it does not seem to be used)
- the keys of `[Joystick]` for buttons 5 to 16 (5.19), several players over the network
- minimizing, Alt+Tab
- videos and help (they need formats Windows 11 does not have)
- "Use Microsoft DirectX" in the editor's options
- a replaced palette, e.g. flashes (no wrong colours were seen so far)

### Ideas

The two that are planned are in [PLAN.md](../PLAN.md): a vector cockpit and modern controls.
Others:

- **Detailed 3D models:** tried and put aside (5.17).
- a wider field of view
- videos converted to a format of today, help as a web page
