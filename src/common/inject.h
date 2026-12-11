#pragma once
#include <windows.h>

namespace inject {

// Name of the shim DLL. It must sit next to the game's executables, because the
// injected import entry names it without a path (the exe's folder is searched first).
inline constexpr char kShimDll[] = "flanker_shim.dll";

// Adds kShimDll as an extra import of the main executable of a process that was
// created with CREATE_SUSPENDED and has not run yet. When the process resumes,
// the Windows loader loads the shim like any other DLL the exe imports, on the
// main thread, before the exe's entry point. Nothing is written to disk; only the
// process's in-memory copy of the PE header gets a new import directory.
// Returns false and sets error (if not null) to a short reason on failure.
bool AddShimImport(HANDLE process, const char** error = nullptr);

}  // namespace inject
