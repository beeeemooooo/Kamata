// The failure hook of the delay-loaded imports (K10 review N3 follow-up; part of the programs, not of a library: the linker takes the hook's symbol from the executable's own objects). A graphics library that is
// missing (d3d12.dll, dxgi.dll: an old system) would raise a structured exception at the first call into it; here it becomes the `rhi::Error` that `makeDevice` turns into "no graphics device: ...". Any other
// delay-load failure keeps the loader's own behaviour.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <delayimp.h>

#include "host/live/dll_search.h"
#include "rhi/error.h"

namespace {

FARPROC WINAPI onDelayLoadFailure(unsigned notification, PDelayLoadInfo info) {
  if (notification != dliFailLoadLib && notification != dliFailGetProc) return nullptr;
  if (info == nullptr || info->szDll == nullptr || !kamata::host::live::isGraphicsLibrary(info->szDll)) return nullptr;
  const char* entry = notification == dliFailGetProc && info->dlp.fImportByName ? info->dlp.szProcName : "";
  const std::string text = kamata::host::live::delayLoadFailureText(info->szDll, entry);
  kamata::rhi::fail(static_cast<long>(info->dwLastError), text.c_str(), __FILE__, __LINE__);
}

}  // namespace

extern "C" const PfnDliHook __pfnDliFailureHook2 = onDelayLoadFailure;
#endif
