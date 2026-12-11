#pragma once
#include <windows.h>

#include <string>

// Emulated Flanker CD (phase 2).
//
// The editor looks for the CD by calling GetVolumeInformationA on c:\ .. z:\
// until it finds the volume label "Flanker", then reads <drive>:\su27\cd\...
// The shim picks a free drive letter, reports the label "Flanker" for it, and
// redirects every path on that drive to game\cd\ (filled by tools/install.py).
namespace cdrom {

void Init();
bool Active();

// GetVolumeInformationA for the fake drive; false if root is not the fake drive.
bool FakeVolume(LPCSTR root, LPSTR name, DWORD nameSize, LPDWORD serial, LPDWORD maxLen, LPDWORD flags, LPSTR fs,
                DWORD fsSize);

// "<fake>:\a\b" -> "<game>\cd\a\b". Returns false (out untouched) for other paths.
bool Redirect(LPCSTR path, std::string& out);

// Same for every "<fake>:\..." inside a command line or MCI command.
bool RedirectInText(LPCSTR text, std::string& out);

}  // namespace cdrom
