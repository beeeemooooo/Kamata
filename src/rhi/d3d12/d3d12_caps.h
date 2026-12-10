// Split out of src/gsx/gpu/d3d12/d3d12_device.cpp of Fukami (rrv-recomp) at commit a8f9d66b23607a8492b85311743d8dcc9da4a64f; imported in K0 (commit 1acf869 of k0/gpu-import) and adapted in Kamata.
// Authors by git log --follow (39 commits): Dani Sandoval. GPL-3.0; imported with the owner's OK (2026-11-01).
// Audit: docs/research/gsx-import-audit.md (name scan clean for the file it comes from).
//
// rhi/d3d12/d3d12_caps.h -- what a Direct3D 12 device can do, asked once. Private to rhi/d3d12/.
#pragma once

#include "rhi/d3d12/d3d12_common.h"
#include "rhi/gpu.h"

namespace kamata::rhi::d3d12 {

// Throws rhi::Error when `device` cannot reach descriptors by heap index (shader model 6.5 and resource binding tier 3: the
// unbounded descriptor tables over the heap of rhi/heap_spaces.h need tier 3), which every layout of the RHI relies on.
void requireBindlessHeap(ID3D12Device *device);

// The capabilities of `device` (`device5`: its raytracing interface, null on a runtime without it; `queue`: the direct queue,
// for the timestamp frequency); from the options: what the adapter's report of the shader-written stencil reference is made into (`shaderStencilRef`) and the car split
// (`carSplit`: `resolveCarSplit`, off unless asked). Needs no other state of the device.
Caps probeCaps(ID3D12Device *device, ID3D12Device5 *device5, ID3D12CommandQueue *queue, const DeviceOptions &o);

} // namespace kamata::rhi::d3d12
