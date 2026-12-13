# Su-27 Flanker SCE on Windows 11

**Su-27 Flanker** (SSI / Eagle Dynamics) is a flight simulator from 1995, in the
*Squadron Commanders Edition* (version 1.5, 1997). This project makes it run on Windows 11, in a
resizable window and in high resolution, **without changing a single file of the game**.

The game is not part of this repository. You need your own original CD.

**Video: the original and this project side by side**

[![Su-27 Flanker SCE: original vs. remastered (video on YouTube)](https://img.youtube.com/vi/RDG35umi3qE/maxresdefault.jpg)](https://youtu.be/RDG35umi3qE)

## Why

The game runs from a 1997 CD, and on a computer of today it does not work properly:

- the installer is a 16-bit program, and 64-bit Windows cannot start it;
- the editor wants the CD in the drive;
- the simulator covers the whole screen in black with a 640x480 picture in the middle;
- in *Smooth Shading* (OpenGL) the letters are mirrored, and the picture freezes in the cockpit;
- the sound stops 1.5 seconds after the start;
- it shows only 32 pictures per second, and on a wide monitor it has black bars.

There is no source code, and rewriting the machine code would take months. So instead of a
rewrite, a small library is loaded into the original programs while they start, and it fixes all
of this from the inside. The original files on disk are never changed. Delete the launcher and the
library, and the original game is left.

## What you get

- **Installing without the installer:** a Python script unpacks the game from the CD.
- **No CD needed:** the library pretends the CD is there.
- **A normal window:** you can resize, maximize and move it; **Alt+Enter** switches to full
  screen and back. The game is not blurred on a scaled desktop (125 %, 150 %).
- **High resolution:** an own renderer redraws what the game draws, at the window's resolution,
  with antialiasing. The HUD and the instruments are sharp. A mission starts in *high-res smooth*;
  **F12** switches between four ways of drawing: original flat, high-res flat, original smooth,
  high-res smooth, and the next mission starts with the last one. The originals stay exactly as in
  1997.
- **Widescreen:** the high-res modes show more of the world left and right, also in the cockpit.
- **Finer 3D world:** the high-res modes place the scene 4 times finer than 640x480, so distant
  aircraft and terrain keep their exact shape, and put near things before the camera exactly, so
  the runway no longer jumps while taxiing; **Ctrl+F12** compares it with the original.
- **Joystick:** the editor no longer says after a while that there is none; the hat looks
  around and buttons 5 to 16 give the game's commands (lock, chaff, gear, ...).
- **The editor's map with the mouse:** the wheel zooms around the cursor, dragging with the
  right or middle button moves the map.
- **60 pictures per second** instead of 32. The flight itself is not faster.
- **Sound** keeps playing.
- **Screenshots** with **PrtScn**, as large as the window, into `Pictures\Flanker`.

## What you need

- **Windows 11, 64-bit.** Windows 10 should work too, but it is untested.
- **The original CD** of *Su-27 Flanker Squadron Commanders Edition* (v1.5): the disc, a mounted
  ISO, or a copy of its files. The library is made for this exact version of the game:

  ```
  FSIM.LBB  bb4725ce7e5a9a170a430bb5e9d46b3f7764bd412ec414fe1053957c6446d01a
  SU27.EXE  2a2b35a5c9c543aeb818926e4c4d9dff4deb92efa82d36f2cf31e7509747341f
  ```

  With another version, the library leaves its changes to the game's code out and writes
  `unexpected ...` into its log.
- **Python 3** (standard library only), for the installation.
- **A graphics card with OpenGL.** Integrated graphics are enough.
- Only to build it yourself: **Visual Studio 2022 or newer**, with "Desktop development with C++"
  and the x86 tools. No other libraries are needed, and no Visual C++ runtime has to be installed
  to play.

## Getting it running

### From a release (no Visual Studio needed)

1. Download the zip from
   [Releases](https://github.com/marekdovjak/su27-flanker-sce-remastered/releases) and unpack it,
   e.g. to `C:\Games\Flanker`.
2. Make the game folder from the CD (E: is the CD drive or the mounted ISO):

   ```powershell
   cd C:\Games\Flanker
   python -I tools\install.py --source E:\
   ```

   It unpacks the game into `game\` and copies `Flanker.exe` and `flanker_shim.dll` into it.
3. Play: `game\Flanker.exe`.

**Windows Defender or SmartScreen may warn about it.** `Flanker.exe` is not signed, and it loads a
library into another program, which is what some malware does too. That is how the whole project
works (see [How it works](#how-it-works)); the source of both files is in this repository, and you
can build them yourself instead.

### From the source

```powershell
git clone https://github.com/marekdovjak/su27-flanker-sce-remastered.git Flanker
cd Flanker

# 1. Make the game folder game\ from the CD (E: is the CD drive or the mounted ISO).
python -I tools\install.py --source E:\

# 2. Build the launcher and the library. They are copied into game\.
.\build.cmd Release

# 3. Play.
.\game\Flanker.exe
```

In both cases:

- `--source` is the folder that has `su27\hd\data.z` on the CD.
- `install.py --force` makes `game\` again, but it **deletes the saved missions** in it.
- Instead of `build.cmd` you can open `Flanker.sln` in Visual Studio. **F5** starts the game.
- `game\` is in `.gitignore`. Game files never go into git.
- The version is in the files' properties and in the first line of `game\shim_FSIM.log`.

Start one mission directly, without the editor:

```powershell
.\game\Flanker.exe --fsim g s0 d0 m"C:\full\path\to\game\MISSION\AIR1.MIS"
```

Here `g` means Smooth Shading. Without it the game starts in software. `p"...\SWEEP2.TRK"` in place
of `m"..."` plays a recorded flight.

## Keys and settings

| Key in the simulator | What it does |
|---|---|
| **F12**, **Shift+F12** | the next / previous way of drawing |
| **Ctrl+F12** | the finer 3D world off and on (high-res modes) |
| **Alt+Enter** | full screen and back |
| **PrtScn** | a screenshot |
| everything else | as in the original game (F1 cockpit, F2 outside view, S pause, ...) |

The settings are in `game\flanker.ini`, which is made at the first start, with comments. Examples
are the window's scaling, antialiasing, the font of the HUD, pictures per second and
widescreen. All of them are described in
[docs/knowledge-base.md, section 4](docs/knowledge-base.md#4-keys-and-settings).

## How it works

```
Flanker.exe                 the launcher: starts SU27.EXE suspended and adds the library to it
  └─ SU27.EXE + shim        the original mission editor (the CD check is answered here)
       └─ FSIM.LBB + shim   the original simulator (an ordinary EXE, only named .LBB)
```

`flanker_shim.dll` ("the shim") is added to the program's list of libraries in memory before the
program runs, so Windows loads it as one of the program's own libraries. It then:

- redirects calls to Windows and OpenGL in the program's import table: window, CD, DPI, sound,
  keys, picture output;
- puts its own functions into the simulator's table of drawing functions, to record the polygons,
  lines and letters the game draws and to draw them again at a higher resolution;
- changes a few values in the game's memory (the frame time, the camera's width), only after it
  has checked that the expected bytes are there.

The game still does everything itself: flight model, AI, missions, 3D calculation. The shim only
changes how the result reaches the screen.

## The repository

| Path | What it is |
|---|---|
| `src/launcher/` | `Flanker.exe` |
| `src/common/` | loading the library into a program that is starting |
| `src/shim/` | `flanker_shim.dll`: everything else |
| `tools/install.py`, `tools/is3extract.py` | the game folder from the CD (own InstallShield 3 unpacker) |
| `tools/wintest.ps1`, `tools/test/` | automated tests: start a mission, press keys, save screenshots |
| `tools/re.ps1`, `tools/ghidra_scripts/` | looking into the game's machine code with Ghidra |
| `tools/shapes/`, `tools/f25/` | 3D models of the game and of Flanker 2.5 as OBJ (an experiment) |
| `docs/` | everything that was found out |
| `PLAN.md` | what is still planned |

## Documentation

- [docs/knowledge-base.md](docs/knowledge-base.md): **start here.** What was done, how and why,
  the game's addresses, traps, decisions, and how to test.
- [docs/renderer-prototype.md](docs/renderer-prototype.md): the own renderer in detail.
- [docs/fsim-renderer.md](docs/fsim-renderer.md): the simulator's drawing code, with addresses.
- [docs/f25-models.md](docs/f25-models.md): the game's 3D models, and the Flanker 2.5 models
  (tried, switched off).

## For developers and AI assistants

- **Read [docs/knowledge-base.md](docs/knowledge-base.md) first.** Most answers are there,
  especially in "Traps" (section 7).
- **Never change the original files** (`FSIM.LBB`, `SU27.EXE`, the data). Every change is made
  by the shim, in memory.
- **Never commit game files.** `original/`, `game/`, `out/` stay ignored.
- Addresses in the code are only valid for the version with the hashes above.
- C++20, 32-bit (the shim runs inside a 32-bit game), MSVC with /W4, no external libraries.
  Comments and documents in English.
- **Testing:** `tools\test\run.ps1` builds, starts a mission, presses keys and saves screenshots
  into `out\test\`. The simulator is up in about a second. A change in the picture counts as done
  only when screenshots of the original and the new one have been compared side by side. Check
  that no copy of the game is running first, and put `game\flanker.ini` back after a test (F12
  writes the last mode into it).
- For the game's code: let the shim log what the game really does first (`[Debug]
  TraceDriver=1`), then read the code around it in Ghidra (`tools\re.ps1`).

## License

The code, the tools and the documentation of this repository are under the MIT license, see
[LICENSE](LICENSE). The game itself is not part of it.

## Legal

Su-27 Flanker is a trademark of its owners. This project is not affiliated with them, and it
contains no part of the game. You need your own copy of the game to use it.
