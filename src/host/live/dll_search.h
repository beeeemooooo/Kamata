#pragma once
// Where the program looks for a DLL (K10 review N3): the system's folder and the folders the program names itself, never the folder of the executable or the current folder, so that a DLL planted beside a portable
// kamata.exe is not loaded in place of a system one. The program ships no DLL beside it (SDL3 and libchdr are linked in; NVIDIA's DLSS files are loaded by full path from the folder the host settled). The imports
// that are not Windows "known DLLs" are delay-loaded (src/host/CMakeLists.txt), so that they are resolved after this call. Windows only; elsewhere nothing is done.
#include <string>
#include <string_view>

namespace kamata::host::live {

// The graphics libraries the program delay-loads (d3d12.dll, dxgi.dll; any case): a system without them (or without an entry point of them) has no graphics device, which the program says in its own words
// ("no graphics device: ...", `makeDevice`) instead of the loader's exception.
bool isGraphicsLibrary(std::string_view dll);

// What a failed delay load says: `entry` empty when the library itself could not be loaded, else the function it lacks.
std::string delayLoadFailureText(std::string_view dll, std::string_view entry);

// The first thing `main` does: every later load of a DLL by name searches the system folder and the folders added by `allowDllFolder`.
void restrictDllSearch();

// Adds `folder` to the places a later load by name may search (a DLL of NVIDIA's DLSS files that Streamline's own files load by name). Nothing is done for an empty folder.
void allowDllFolder(const std::string& folder);

// Loads the system's DbgHelp now, so that the crash dump writer finds it loaded in the crash it is written for (it is delay-loaded: a first load inside a crashing process may fail).
void preloadCrashDumpLibrary();

}  // namespace kamata::host::live
