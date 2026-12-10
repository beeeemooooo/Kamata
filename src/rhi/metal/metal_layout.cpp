// rhi/metal/metal_layout.cpp -- the copy layout (see metal_layout.h). Written fresh for Kamata; the Direct3D 12 backend (d3d12_copy_layout.cpp) is the reference
// for what each number means.
#include "rhi/metal/metal_layout.h"

#include <algorithm>
#include <cstdio>

namespace kamata::rhi::metal {

namespace {

uint64_t alignUp(uint64_t v, uint64_t a) { return (v + a - 1) & ~(a - 1); }

void refuseDepth(Format f, const char *call)
{
    if (formatInfo(f).depth || formatInfo(f).blockBytes == 0)
    {
        char message[100];
        std::snprintf(message, sizeof message, "%s: a depth or unknown format has no copy layout", call);
        fail(kLimitExceeded, message, __FILE__, __LINE__);
    }
}

// One subresource placed at `offset` (already aligned). `bytes` runs to the end of the last row, not to the end of the pitch-aligned footprint.
SubresourceLayout place(Format f, uint32_t w, uint32_t h, uint64_t offset)
{
    const FormatInfo fi = formatInfo(f);
    const uint32_t blocksW = (w + fi.blockW - 1) / fi.blockW;
    const uint32_t blocksH = (h + fi.blockH - 1) / fi.blockH;
    const uint64_t rowBytes = uint64_t(blocksW) * fi.blockBytes;
    SubresourceLayout l;
    l.offset = offset;
    l.rowPitch = uint32_t(alignUp(rowBytes, kRowPitchAlignment));
    l.rows = blocksH;
    l.bytes = uint64_t(blocksH ? blocksH - 1 : 0) * l.rowPitch + rowBytes;
    l.backendFormat = uint32_t(f);
    l.width = blocksW * fi.blockW, l.height = blocksH * fi.blockH; // rounded up to the block, as Direct3D 12's footprint is
    return l;
}

} // namespace

SubresourceLayout layoutOne(Format f, uint32_t w, uint32_t h, uint64_t baseOffset)
{
    refuseDepth(f, "copyLayout");
    return place(f, w, h, alignUp(baseOffset, kPlacementAlignment));
}

void layoutChain(Format f, uint32_t w, uint32_t h, uint32_t levels, uint64_t baseOffset, SubresourceLayout *out)
{
    refuseDepth(f, "copyLayoutChain");
    uint64_t at = alignUp(baseOffset, kPlacementAlignment);
    for (uint32_t l = 0; l < levels; ++l)
    {
        out[l] = place(f, std::max(w >> l, 1u), std::max(h >> l, 1u), at);
        at = alignUp(out[l].offset + out[l].bytes, kPlacementAlignment);
    }
}

} // namespace kamata::rhi::metal
