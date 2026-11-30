#pragma once
// The Direct3D 12 half of the FSR 2.2.1 upscaler (K9 AA1): `rhi::TemporalUpscaler` over AMD's host code and backend (third_party/fsr2), the shaders baked by DXC (fsr2_shaders.cpp).
// Private to rhi/d3d12: the rest of the program sees it as a TemporalUpscaler from `Device::createUpscaler(UpscalerKind::Fsr)`.
#include <memory>
#include <string>

#include "rhi/gpu.h"

namespace kamata::rhi::d3d12 {

class DeviceImpl;

// FSR 2 on `device`, in native mode (the render size is the output's: no scaling) with a reversed-Z depth and vectors in texture units. Never null today (the context of a view is
// made by `prepare`); a device that cannot run the compute shaders is refused there.
std::unique_ptr<TemporalUpscaler> makeFsrUpscaler(DeviceImpl &device, std::string &why);

} // namespace kamata::rhi::d3d12
