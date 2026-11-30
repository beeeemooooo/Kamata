// rhi/caps_smoke/check_formats.cpp -- every format of the RHI supports what its consumer uses it for (the consumers are listed in
// rhi/gpu.h, enum Format), and the depth formats can be made as depth-stencil textures.
#include <cstdio>
#include <string>

#include "rhi/caps_smoke/check.h"
#include "rhi/error.h"

namespace kamata::rhi::caps_smoke {
namespace {

struct Need
{
    Format format;
    const char *name;
    uint32_t use;
};

const Need kNeeds[] = {
    {Format::R8Unorm, "R8Unorm", FormatSample | FormatRenderTarget},
    {Format::R32F, "R32F", FormatSample | FormatRenderTarget | FormatTypedUavStore},
    {Format::RG16F, "RG16F", FormatSample | FormatRenderTarget | FormatBlend | FormatTypedUavStore},
    {Format::RGBA8Unorm, "RGBA8Unorm", FormatSample | FormatRenderTarget | FormatBlend | FormatTypedUavStore},
    {Format::RGBA16F, "RGBA16F", FormatSample | FormatRenderTarget | FormatBlend | FormatTypedUavStore},
    {Format::BC1, "BC1", FormatSample},
    {Format::BC4, "BC4", FormatSample},
    {Format::BC7, "BC7", FormatSample},
};

} // namespace

Outcome checkFormats(Device &dev)
{
    Outcome out;
    out.ran = true;
    int missing = 0;
    for (const Need &n : kNeeds)
        if (!dev.supports(n.format, n.use))
        {
            char b[80];
            std::snprintf(b, sizeof b, "%s lacks a use; ", n.name);
            out.note += b;
            ++missing;
        }
    for (const Format depth : {Format::D32F, Format::D32S8})
    {
        TextureDesc td;
        td.fmt = depth;
        td.w = td.h = 16;
        td.usage = UseDepthStencil;
        try
        {
            if (!dev.createTexture(td))
                ++missing, out.note += "a depth texture was not made; ";
        }
        catch (const Error &e)
        {
            ++missing, out.note += std::string("a depth texture failed: ") + e.what() + "; ";
        }
    }
    // A depth-stencil texture with mips is refused: the state tracker moves a mip through the subresource of plane 0 only, and the planes of a depth-
    // stencil texture move together under the one transition of the single-mip path (d3d12_state_tracker.h).
    TextureDesc mipped;
    mipped.fmt = Format::D32S8;
    mipped.w = mipped.h = 16;
    mipped.mips = 2;
    mipped.usage = UseDepthStencil;
    try
    {
        dev.createTexture(mipped);
        ++missing, out.note += "a depth-stencil texture with mips was made; ";
    }
    catch (const Error &)
    {
    }
    out.ok = missing == 0;
    if (out.ok)
        out.note = "8 formats and 2 depth formats as the renderer uses them";
    return out;
}

} // namespace kamata::rhi::caps_smoke
