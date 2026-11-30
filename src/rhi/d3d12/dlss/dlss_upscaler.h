#pragma once
// The Direct3D 12 half of the DLSS upscaler (K9 AA2): `rhi::TemporalUpscaler` over NVIDIA's Streamline, in DLAA mode only (the output is the render's size: no scaling). Nothing of NVIDIA's is
// linked or shipped: Streamline (sl.interposer.dll, its plugins and nvngx_dlss.dll) is loaded at run time from a folder the host settled (`DeviceOptions::dlssDirectory`, filled by the
// launcher's add-on step when the player chose DLAA), its signature checked before any code runs, and DLSS used only where Streamline reports it supported on the adapter. With DLAA not
// chosen the device never asks for this upscaler and no Streamline DLL is loaded. Private to rhi/d3d12.
//
// Adapted from Fukami (rrv-recomp) src/gsx/gpudlss.{h,cpp} at commit 0512bf73c0429a173b825034da6c78792585907c (file commit e78ace5c), authors by git log --follow: Dani Sandoval (the commit
// also carries a Claude co-author trailer). GPL-3.0. The D3D12 types are the RHI's own here, the projectId and the names are Kamata's.
#include <memory>
#include <string>

#include "rhi/gpu.h"

namespace kamata::rhi::d3d12 {

class DeviceImpl;

// DLSS on `device` from the Streamline files in `directory` (UTF-8); null with `why` when it is not available there (no folder, a file not signed by NVIDIA, a library that does not load,
// an adapter or a driver DLSS does not support). Slow (the plugins load: about a second).
std::unique_ptr<TemporalUpscaler> makeDlssUpscaler(DeviceImpl &device, const std::string &directory, std::string &why);

} // namespace kamata::rhi::d3d12
