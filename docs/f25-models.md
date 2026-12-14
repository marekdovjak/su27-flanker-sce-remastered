# Flanker 2.5 models in place of the game's (tried, not used)

**Status:** this works, but it is switched off and not used. The decision was that the
game keeps the look of its own models. Flanker 2.5 is only a source of ideas for making them more
detailed. The code, the tools and the converted Su-27 are kept in case it is wanted one day.

Switched on by `[Debug] ReplaceModels=1` in `game\flanker.ini`. It works only in the high-res modes
(F12), with OpenGL. Without the switch the shim does not even hook the game's model drawing.

## What it does

In the high-res modes the Su-27 is drawn with the textured Su-27 of Flanker 2.5 (1999, Eagle
Dynamics, 1,359 triangles, 512x512 camouflage). It is drawn where the game would draw its own:
same place, same rotation, same moment in the order of drawing. Of the game's own model only these
are kept:

- its shadow on the ground;
- the weapons on the pylons (bombs, missiles), drawn by the game as usual. They are hidden behind
  our model where it is nearer.

With the landing gear down, the gear-down variant of the 2.5 model is drawn.

## How to set it up again

You need your own Flanker 2.5 CD. Game data, ours or Flanker 2.5's, never goes into git.

1. **Get the files from the Flanker 2.5 CD** (an InstallShield 6 CD with
   `data1.hdr`, `data1.cab`, `data2.cab`; `<cd>` is its drive or a mounted ISO):
   ```
   python -I tools\f25\iscab.py <cd>\data1.hdr list
   python -I tools\f25\iscab.py <cd>\data1.hdr extract <dir> "*SU-27*"
   ```
   Wanted: `Bazar\World\Shapes\SU-27.cmd` and from `Bazar\World\Textures\` the files
   `SU-27-OKRAS-1.bmp`, `kabina-night.bmp`, `nomera.tga`, `Sopla.bmp`, `SOPLA-F.bmp`,
   `RUSSIA-PLANE-COMMON.bmp` and `SU27-30-FONAR.tga`.
2. **Convert to OBJ:**
   ```
   python -I tools\f25\cmd2obj.py SU-27.cmd SU-27.obj
   python -I tools\f25\cmd2obj.py SU-27.cmd SU-27-gear-down.obj --gear-down
   ```
   `--arg 70=0.7` selects another paint scheme, here OKRAS-8, which is the Russian Knights.
   `--info` prints the tree of the file. `python -I tools\f25\render.py SU-27.obj prev` draws
   four previews without any library.
3. **Make `game\models\su-27\`** with both OBJs and their MTLs. In the MTLs, change the paths in
   `map_Kd` to just the file names, and put the textures beside them. Then add `replace.ini`:
   ```
   [Model]
   Replaces=r607_v56_s0,r607_v58_s0
   Obj=SU-27.obj
   GearObj=SU-27-gear-down.obj
   Gear=r86_v26_s0,r23_v76_s0,r64_v34_s0,r35_v127_s0,r79_v18_s0,r112_v8_s0,r131_v14_s0
   Keep=r117_v168_s0,r244_v178_s0,r32_v8_s0,r57_v102_s0,r7_v40_s0
   Scale=63
   Axes=x,y,z
   ```
4. `[Debug] ReplaceModels=1`. The log `game\shim_FSIM.log` then says
   `models: ...SU-27.obj: 1359 triangles, 20 parts, 10 textures`.

`replace.ini`:

| Key | Meaning |
|---|---|
| `Replaces` | signatures of the game's models (roots of a tree, see below) that ours replaces |
| `Obj`, `GearObj` | ours; the second one with the landing gear down (optional) |
| `Gear` | parts of the game's model that it draws only with the gear down: when one is drawn, `GearObj` is used |
| `Keep` | parts of the game's model that are still drawn (weapons) |
| `Scale` | game units per unit of the OBJ; the game's models have about 63 per metre (the world is 32 per metre: the models are twice their real size) |
| `Axes` | which axis of the OBJ is the game's x (nose), y (up), z (right wing), e.g. `-z,y,x` |
| `Offset` | moves ours, in game units |

The OBJ reader knows `v`, `vt`, `vn`, `f` (polygons too), `usemtl` and `mtllib`. In the MTL it
reads `Kd`, `d` (below 1 means see-through, drawn last) and `map_Kd` (BMP 8/24/32 bits, TGA 24/32
bits). In a texture, alpha below one half is cut out.

## How the game draws a model

Found while doing this. It is also what would be needed for making the game's own models more
detailed.

- **`FUN_0044e65c`** draws one model: `__thiscall`, ECX = the model, then `(colours, lod)`; the
  callee pops 8 bytes. It begins with `55 8B EC 6A FF`, so it can be detoured.
- **A model's fields** are u16 offsets counted from `*(BYTE**)0x465EA0`:
  - +3 radius
  - +9 scale shift (vertices << shift)
  - +0xF LOD table
  - +0x11 vertices (u16 count, then x, y, z shorts)
  - +0x13 faces and parts
  - +0x17 shadow
  - +0x19 colours
- **An aircraft is a tree.** The root is drawn from `0x41319C` / `0x4131DF` (return addresses
  `0x4131A1`, `0x4131E4`). Its parts are drawn from `FUN_0044dc90` (return `0x44E568`) with their
  own matrix; that is how control surfaces and the gear move. Many parts are halves, drawn twice:
  the second time mirrored in z.
- **The matrix** is in the current camera (`*(BYTE**)0x462414`), at +0x24:
  - `short r[9]`, 14-bit: camera x = (r0·x + r3·y + r6·z) / 16384, y: r1, r4, r7, z: r2, r5, r8
  - then `int t[3]`: the model's origin relative to the camera
  - The camera's axes: x right, y down, z forward.
- **The projection:**
  - screen x = cx + a·X/Z, screen y = cy + b·Y/Z
  - a = half width (camera +0x20) · scale x (+0x1A) / scale z (+0x1E)
  - b = half height (+0x22) · scale y (+0x1C) / scale z
  - cx, cy: `0x47E2A2`, `0x47E2A4`
- **The model's axes:** x nose, y up, z right wing, right-handed. That is the same as Flanker 2.5.
  About 63 units per metre: span ±463, the 2.5 model ±7.35 m. The world itself is 32 units per
  metre (measured against the HUD, 2026-12-13), so the game's models are about twice their real size.
- **Signature**, used to recognise a model: `r<radius>_v<vertices>_s<shift>`.
  `[Debug] TraceModels=1` logs every tree as it is drawn, every 3 s, and writes each model's
  vertices to `game\models\dump\<signature>.obj`.

### The Su-27 of the game

| Signature | What it is |
|---|---|
| `r607_v56_s0`, `r607_v58_s0` | the root (two variants; all paint schemes share them, the colours come with the call) |
| `r499_v254_s0` / `r499_v264_s0`, `r652_v44_s0`, `r238_v75_s0` / `r238_v115_s0`, `r222_v40_s0` | fuselage, in halves |
| `r346_v20_s0`, `r255_v8_s0`, `r167_v8_s0` | wing, flaperon, flap |
| `r134_v19_s0`, `r238_v39_s0`, `r257_v35_s0`, `r114_v8_s0` | stabilizer, fins, rudder |
| `r88_v92_s0` | nozzles |
| `r45_v20_s0`, `r35_v56_s0`, `r135_v9_s0`, `r53_v18_s0`, `r26_v22_s0` | cockpit, pilot, canopy |
| `r140_v44_s0` | wingtip rails (not missiles) |
| `r31_v24_s0` | pylons under the wings |
| `r370_v8_s0`, `r310_v63_s0`, `r286_v8_s0`, `r203_v23_s0` | markings: flag, star, board number |
| `r86_v26_s0`, `r23_v76_s0`, `r64_v34_s0`, `r35_v127_s0`, `r79_v18_s0`, `r112_v8_s0`, `r131_v14_s0` | landing gear and its doors (only when down) |
| `r117_v168_s0`, `r244_v178_s0`, `r32_v8_s0`, `r57_v102_s0`, `r7_v40_s0` | weapons in `GATTACK1.TRK` |

## How the shim does it (`models.cpp`, `renderer.cpp`, `gl_present.cpp`)

1. The detour on `0x44E65C` looks at each root. If it has a replacement and the mode is high-res,
   it records a "model" entry into the frame (`renderer::RecordModel`) at that point of the order
   of drawing.
2. Then it lets the game draw its model with `renderer::HideModel(true)`. Every polygon of it is
   dropped, except the shadow.
3. Parts in `Keep` are drawn as usual, with `renderer::SetDepth` = the distance of their nearest
   vertex. Parts in `Gear` switch to `GearObj` (`renderer::SetModelMesh`).
4. `gl_present` draws the entry with the game's projection as an OpenGL matrix. It clears the depth
   buffer first (the new renderer's FBOs have one now), and uses light from above in the camera's
   axes.
5. Polygons with a depth (the kept parts, the shadow far away) are tested against it with
   `glDepthRange(d, d)`. Everything else is drawn in the game's order, as before.

## The game's own model made more detailed (tried, put aside)

Later the same day: the game's Su-27 was exported as OBJ (`tools\shapes\tree2obj.py`, see
knowledge base 5.17) and made more detailed, keeping its outline, its parts and every attachment
point:

- **Codex CLI:** 9,572 triangles, flat colours; checked by its own script (outline within 2
  units, all original vertices and pivots in place). Round wheels, open intakes and nozzles, thin
  wings; otherwise it looks the same as the original.
- **Meshy:** 23,271 triangles, smooth, the nose longer and sharper. Drawn in the game with
  the replacement above (`game\models\su-27-meshy\`, `Scale=1`, the gear-up variant made with
  `tools\shapes\objgroups.py --drop` of the gear groups). The game's weapons sat on its pylons.
  Many of its faces were wound inwards and showed dark; replaced models are now lit on both sides
  (`GL_LIGHT_MODEL_TWO_SIDE` in `gl_present.cpp`), which fixed it.

With the outline kept, neither changes the look enough to be worth it: **put aside**.

## What it would still need

- **Paint schemes:** the game has several (Russian Knights "95", sea-blue "01" ...). Ours is
  always OKRAS-1. OKRAS-8 of 2.5 is the Russian Knights. The game's scheme could be told from
  the colours it passes.
- **Moving parts:** control surfaces, airbrake and the gear in motion stay still. The 2.5 file has
  all of them as animations (`cmd2obj.py --arg`); the game's part matrices could drive them.
- **Afterburner, damage, lights:** not looked at.
- **Board numbers and flags** of the game are dropped; 2.5 has its own (`nomera.tga`, args 31/32).
- **Light** comes from above the camera, not from the sun.
- **Only the Su-27.** Every other type needs its signatures found (TraceModels) and its 2.5 model
  converted. The CD has 590 `.cmd` files, and the converter reads them all.

## The `.cmd` format of Flanker 2.5

Decoded in December 2026. Nothing was found on the web: forums of 2003 to 2011 say it is Eagle
Dynamics' old shape format, older than `.lom`, and that no importer exists. Lock On's ModelViewer
could only show it.

- **Byte order and offsets:** little-endian. Every offset in the file is relative to file
  position `0x38`.
- **What the file is:** a memory image of the engine's objects. Unused bytes are `0xCD`, and there
  are stale pointers.
- **Header:** the offset of the texture table (at the end: u32 count, then 32-byte names),
  bounding box, radius, maximum visibility distance, and 9 hit segments.
- **Node 0x0A, group:** a name, the number of children, and an offset into a shared list of
  child offsets.
- **Node 0x1F, LOD switch:** up to 16 distances and roots. The Su-27 has 5: 351, 1172, 3515,
  8788 and 70304 m.
- **Node 0x0C, conditions and animations:** each record is
  `op, p1[3], p2[3], r0, r1, a0, a1, ?, arg`. It acts on the siblings that follow it.
  - `t = clamp((value[arg] - a0) / (a1 - a0))`; bit `0x10000` of arg reverses it.
  - op 3: visible if `a0 <= value <= a1`
  - op 1: rotate `r0..r1` degrees about the axis p1→p2
  - op 0: move along it
  - op 2: move and scale (the drag chute)
  - The stored vertices are the pose with the gear down.
- **Node 0x22, mesh:** offsets of positions, normals and UVs (D3D style, v from the top), u16
  indices, triangles, lines or points, a texture index and a material (ambient, diffuse,
  specular RGBA; diffuse alpha < 1 means see-through).
- **Arguments of the Su-27:**
  - 0, 3, 5: gear
  - 9 to 14: flaperons and slats
  - 15, 16: stabilizers
  - 17, 18: rudders
  - 21: airbrake
  - 27: red stars or Ukrainian roundels
  - 28, 29: nozzles and afterburner
  - 31, 32: digits of the board number
  - 35 to 37 and 71: drag chute
  - 38: canopy
  - 53 to 68: damage
  - 70: paint scheme, 0.0 to 0.9 for OKRAS-1 to 10
- **Not decoded:** a few header and flag fields and the collision grid. None of them changes the
  geometry.

Tools in `tools\f25\`:

| File | What it does |
|---|---|
| `iscab.py` | reads the InstallShield 6 cabinets of the CD |
| `cmd2obj.py` | converts `.cmd` to OBJ + MTL |
| `render.py` | draws previews without any library |
| `batchtest.py` | parses every `.cmd` of a folder |
| `dumpc.py` | hex and float dump of nodes |
