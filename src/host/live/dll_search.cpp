#include "host/live/dll_search.h"

#include <cstdio>
#include <filesystem>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "host/path_text.h"
#endif

namespace kamata::host::live {

bool isGraphicsLibrary(std::string_view dll) {
  std::string lower(dll);
  for (char& c : lower) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
  return lower == "d3d12.dll" || lower == "dxgi.dll";
}

std::string delayLoadFailureText(std::string_view dll, std::string_view entry) {
  if (entry.empty()) return std::string(dll) + " could not be loaded (this system has no Direct3D 12)";
  return std::string(dll) + " has no " + std::string(entry) + " (this system's Direct3D 12 is too old)";
}

#ifdef _WIN32

void restrictDllSearch() {
  if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_USER_DIRS)) std::fprintf(stderr, "kamata: the DLL search could not be restricted (error %lu): the system's default stays\n", GetLastError());
}

void allowDllFolder(const std::string& folder) {
  if (folder.empty()) return;
  const std::filesystem::path path = pathFromUtf8(folder);
  if (!path.is_absolute() || AddDllDirectory(path.c_str()) == nullptr) std::fprintf(stderr, "kamata: %s could not be added to the DLL search (the files are loaded by full path all the same)\n", folder.c_str());
}

void preloadCrashDumpLibrary() { LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); }

#else

void restrictDllSearch() {}
void allowDllFolder(const std::string&) {}
void preloadCrashDumpLibrary() {}

#endif

}  // namespace kamata::host::live
