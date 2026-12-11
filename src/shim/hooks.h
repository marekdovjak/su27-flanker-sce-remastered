#pragma once
#include <windows.h>

namespace hooks {

// Hooks the Windows API imports of the game executable (phase 1: log only).
void Install(HMODULE exe);
// Writes call counters of the frequent functions to the log.
void LogSummary();

}  // namespace hooks
