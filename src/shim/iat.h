#pragma once
#include <windows.h>

namespace iat {

// Redirects every import of dll!func in module's import address table to hook.
// *original receives the real function (taken from the already loaded dll).
// Returns the number of patched slots (0 if the module does not import it).
int Hook(HMODULE module, const char* dll, const char* func, void* hook, void** original);

}  // namespace iat
