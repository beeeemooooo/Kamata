// Split out of src/gsx/gpu/d3d12/d3d12_device.cpp of Fukami (rrv-recomp) at commit a8f9d66b23607a8492b85311743d8dcc9da4a64f; imported in K0 (commit 1acf869 of k0/gpu-import) and adapted in Kamata.
// Authors by git log --follow (39 commits): Dani Sandoval. GPL-3.0; imported with the owner's OK (2026-11-01).
// Audit: docs/research/gsx-import-audit.md (name scan clean for the file it comes from).
//
// rhi/d3d12/d3d12_caps.cpp -- the capability probe (see d3d12_caps.h). The traps of the K0 spike are kept in the code
// (docs/research/rhi-spike-2026-11-01.md): an unknown shader model is an error, not a lower answer, and the raytracing tier is
// compared as the raw value because the SDK's enum stops at 1.1.
#include "rhi/d3d12/d3d12_caps.h"

#include <cstdio>

namespace kamata::rhi::d3d12 {
namespace {

// The highest shader model the device accepts, asked from the highest known value downward; 0 when none answers.
int highestShaderModel(ID3D12Device *device)
{
    for (int sm = 0x68; sm >= 0x60; --sm)
    {
        D3D12_FEATURE_DATA_SHADER_MODEL f{static_cast<D3D_SHADER_MODEL>(sm)};
        if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &f, sizeof f)))
            return static_cast<int>(f.HighestShaderModel);
    }
    return 0;
}

} // namespace

void requireBindlessHeap(ID3D12Device *device)
{
    D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
    const bool haveOptions = SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof options));
    const int shaderModel = highestShaderModel(device);
    if (haveOptions && options.ResourceBindingTier >= D3D12_RESOURCE_BINDING_TIER_3 && shaderModel >= 0x65)
        return;
    char message[200];
    std::snprintf(message, sizeof message,
                  "the adapter lacks bindless descriptor heap access (needs shader model 6.5 and resource binding tier 3, has shader model 0x%X and tier %d)",
                  shaderModel, haveOptions ? int(options.ResourceBindingTier) : 0);
    fail(kUnsupportedAdapter, message, __FILE__, __LINE__);
}

Caps probeCaps(ID3D12Device *device, ID3D12Device5 *device5, ID3D12CommandQueue *queue, const DeviceOptions &o)
{
    Caps caps;
    D3D12_FEATURE_DATA_D3D12_OPTIONS options{};
    const bool reported = SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &options, sizeof options)) && options.PSSpecifiedStencilRefSupported;
    caps.shaderStencilRef = o.shaderStencilRef == ShaderStencilRef::Auto ? reported : o.shaderStencilRef == ShaderStencilRef::On;
    caps.splitCarItems = resolveCarSplit(o.carSplit, Backend::D3D12); // off unless asked (gpu.h)
    D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5{};
    // Compared as the raw value: the SDK's enum stops at 1.1 and the RTX reports 1.2 (raw 12).
    caps.rayQuery = device5 && SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof options5)) &&
                    static_cast<int>(options5.RaytracingTier) >= 11;
    UINT64 frequency = 0;
    if (SUCCEEDED(queue->GetTimestampFrequency(&frequency)))
        caps.timestampFrequency = frequency;
    return caps;
}

} // namespace kamata::rhi::d3d12
