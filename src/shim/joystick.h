#pragma once
#include <windows.h>

#include <mmsystem.h>

// The joystick (winmm), in the editor and in the simulator. Both read it alike:
// joySetCapture(hwnd, 0, 100, FALSE) only to find out whether there is one,
// then joyGetPosEx(0) with JOY_RETURNRAWDATA, joyGetPosEx found with
// GetProcAddress. Neither handles the MM_JOY* messages a capture sends.
namespace joystick {

// knownSimulator: FSIM.LBB of SCE 1.5, whose joystick data the log may show.
void Init(bool knownSimulator);

// In place of winmm's: today's joySetCapture fails with MMSYSERR_NODRIVER from
// the third call in a process on (5.19), so the editor said "no joystick" after
// its joystick dialog had been opened twice.
MMRESULT SetCapture(HWND hwnd, UINT id, UINT period, BOOL changed);
MMRESULT ReleaseCapture(UINT id);

// The simulator's thread, often: sends the keys of [Joystick] for the hat and
// the buttons to the window with the keyboard focus, while they are held.
void Poll();

// What GetProcAddress gives the game for joyGetPosEx: the real one, whose
// answers go to the log while they change.
FARPROC GetPosEx(FARPROC real);

}  // namespace joystick
