# Plan

What is still to be done. Everything that is done, and how, is in
[docs/knowledge-base.md](docs/knowledge-base.md).

Neither is a must.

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
