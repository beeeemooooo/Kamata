// rhi/metal/metal_formats.mm -- the RHI's formats as Metal knows them, and what the device supports of them (K13 phase 2). Written fresh for Kamata.
#import <Metal/Metal.h>

#include <cstdio>

#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

MTLPixelFormat pixelFormat(Format f)
{
    switch (f)
    {
    case Format::R8Unorm: return MTLPixelFormatR8Unorm;
    case Format::R32F: return MTLPixelFormatR32Float;
    case Format::RG16F: return MTLPixelFormatRG16Float;
    case Format::RGBA8Unorm: return MTLPixelFormatRGBA8Unorm;
    case Format::RGBA16F: return MTLPixelFormatRGBA16Float;
    case Format::D32F: return MTLPixelFormatDepth32Float;
    case Format::D32S8: return MTLPixelFormatDepth32Float_Stencil8;
    case Format::BC1: return MTLPixelFormatBC1_RGBA;
    case Format::BC4: return MTLPixelFormatBC4_RUnorm;
    case Format::BC7: return MTLPixelFormatBC7_RGBAUnorm;
    default: return MTLPixelFormatInvalid;
    }
}

bool formatSupports(id<MTLDevice> device, Format f, uint32_t use)
{
    const FormatInfo fi = formatInfo(f);
    if (fi.blockBytes == 0)
        return false;
    if (fi.compressed && !device.supportsBCTextureCompression)
        return false;
    // Depth and compressed formats are sampled; the colour formats of the renderer are also targets and written by a shader. Blending: R32F is not
    // claimed (its support varies between Apple GPUs and the renderer has a fallback for a format that does not blend).
    if ((use & (FormatRenderTarget | FormatTypedUavStore | FormatBlend)) && (fi.depth || fi.compressed))
        return false;
    if ((use & FormatBlend) && f == Format::R32F)
        return false;
    return true;
}

} // namespace kamata::rhi::metal
