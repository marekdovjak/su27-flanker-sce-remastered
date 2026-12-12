# Plan

What is still to be done. Everything that is done, and how, is in
[docs/knowledge-base.md](docs/knowledge-base.md).

None is a must.

## Pictures in step with the monitor

On a 144 Hz monitor every motion slides a little unevenly. The game draws every 16 ms
(62.5 pictures a second, knowledge base 5.13), the monitor shows a new picture every 6.9 ms,
so each picture stays for 2 or 3 of them (13.9 or 20.8 ms), while the game always moves the
world by 16 ms. Seen in the taxi measurements of 2026-12-12 (pictures 13.6 to 21.5 ms apart).

- Time the pictures by the monitor (72 or 144 a second at 144 Hz, any refresh rate) and give
  the game the time that really passed (`FUN_00416a60`, `0x462B80`, `0x462B88`); the ms of
  its clock are whole, the remainder has to be carried.
- Then also move the drawn positions ahead between the simulation's steps of 1/128 s
  (`0x407C30` with `0x462B98`, knowledge base 5.20): at 144 pictures a second some pictures
  would have no step at all.
- First measure: the time between pictures on the screen against the game's clock.

## Sharp numbers on the instruments

The numbers on the dials and the labels of the panel are part of the cockpit's pictures,
made for 640x480, and stay blurred in the high-res modes (knowledge base 5.11, section 10).
Sharp only if each is drawn again: with the shim's letters (`glyph.cpp`) or as vectors, at
the place and in the colours of the original. Goes with the vector cockpit below.

- Work by hand for every instrument and every direction of view.

## Vector cockpit

The large shapes of the cockpit (arches, frames, rims of the dials) redrawn as vectors, so
that close up they are not wavy. Today they are part of pictures made for a screen of
640x480, and the high-res modes only smooth their edges (knowledge base 5.11).

- Work by hand for every direction of view (the cockpit is five pictures side by side,
  knowledge base 5.15).
- The result may differ a little from the original.

## Modern controls

XInput gamepads, HOTAS and joysticks through DirectInput or Raw Input, mapping of axes and
buttons. The game itself only knows the old joystick API (`joySetCapture`, `joywin.ini`).

- First test what the game does with a joystick of today as it is.
- Then decide what the shim has to translate.
