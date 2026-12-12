#pragma once
#include <windows.h>

// The editor's map (SU27.EXE of SCE 1.5) with today's mouse: the wheel zooms
// around the cursor, dragging with the middle or the right button moves the map.
// The original has only Zoom In / Zoom Out / Pan in the menu and the toolbar and
// the scroll bars (knowledge base 5.21).
namespace editor_map {

// Is this the SU27.EXE the addresses are taken from?
bool KnownEditor();

// Watches the messages of the editor's thread (the calling one).
void Init();

}  // namespace editor_map
