#include "host/live/wine_detect.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace kamata::host::live {

bool runningUnderWine() {
#ifdef _WIN32
  const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");   // loaded in every Windows process
  return ntdll != nullptr && GetProcAddress(ntdll, "wine_get_version") != nullptr;
#else
  return false;
#endif
}

}  // namespace kamata::host::live
