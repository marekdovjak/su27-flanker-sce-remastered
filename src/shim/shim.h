#pragma once
#include <string>

#include "config.h"

// State shared by the parts of the shim, set up once when the DLL loads.
namespace shim {

enum class Program { Editor, Simulator, Other };

extern Program program;      // which game executable the shim is in
extern std::string gameDir;  // folder of flanker_shim.dll, with trailing backslash
extern Config config;

}  // namespace shim
