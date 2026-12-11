// rhi/caps_smoke/check_indirect.cpp -- bindless indirect draws: 300 quads, each reads its data and its texture out of the descriptor
// heap by index (the set starts behind a spacer set, so its base is not 0), drawn once with a root constant per draw and once by
// ExecuteIndirect. Every pixel of both images must be its cell's texture colour (the cells tile the target); the image hash is
// printed and equals the stored one (docs/BASELINES.md).
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "core/hash.h"
#include "rhi/caps_smoke/caps_layout.h"
#include "rhi/caps_smoke/check.h"

#include "g_indirect_ps.h"
#include "g_indirect_vs.h"

namespace kamata::rhi::caps_smoke {
namespace {

struct TexColor
{
    uint8_t r, g, b, a;
};
TexColor texColor(uint32_t i)
{
    return {uint8_t((i * 37u) & 255u), uint8_t((i * 91u) & 255u), uint8_t((i * 53u) & 255u), 255};
}
uint32_t drawTex(uint32_t draw) { return (draw * 7u) % CAPS_IND_TEX_COUNT; }

struct DrawData
{
    float x, y, w, h;
    uint32_t tex, pad0, pad1, pad2;
};
static_assert(sizeof(DrawData) == 32);

struct IndirectArg
{
    uint32_t drawId, indexCount, instanceCount, startIndex;
    int32_t baseVertex;
    uint32_t startInstance;
};
static_assert(sizeof(IndirectArg) == 24);

constexpr Layout kLayout = makeLayout("caps-indirect", /*graphics*/ true, {constantsParam(0, 2)}); // the draw id and the heap base

uint64_t hashImage(const uint8_t *p, const SubresourceLayout &lay)
{
    uint64_t h = core::kFnvOffset;
    for (uint32_t y = 0; y < CAPS_IND_RT_H; ++y)
        h = core::fnv1a64(p + size_t(lay.rowPitch) * y, CAPS_IND_RT_W * 4, h);
    return h;
}

constexpr uint32_t kIndices[6] = {0, 1, 2, 2, 1, 3};

// The textures and their upload.
std::vector<std::shared_ptr<Texture>> uploadTextures(Harness &H)
{
    Device &dev = H.device();
    std::vector<std::shared_ptr<Texture>> tex(CAPS_IND_TEX_COUNT);
    std::vector<SubresourceLayout> lay(CAPS_IND_TEX_COUNT);
    uint64_t at = 0;
    for (uint32_t i = 0; i < CAPS_IND_TEX_COUNT; ++i)
    {
        TextureDesc td;
        td.w = td.h = CAPS_IND_TEX_SIZE;
        tex[i] = dev.createTexture(td);
        lay[i] = dev.copyLayout(Format::RGBA8Unorm, CAPS_IND_TEX_SIZE, CAPS_IND_TEX_SIZE, at);
        at = lay[i].offset + lay[i].bytes;
    }
    BufferDesc ud;
    ud.bytes = at;
    ud.mem = Memory::Upload;
    auto upload = dev.createBuffer(ud);
    for (uint32_t i = 0; i < CAPS_IND_TEX_COUNT; ++i)
    {
        const TexColor c = texColor(i);
        for (uint32_t y = 0; y < CAPS_IND_TEX_SIZE; ++y)
            for (uint32_t x = 0; x < CAPS_IND_TEX_SIZE; ++x)
                std::memcpy(upload->mapped() + lay[i].offset + size_t(lay[i].rowPitch) * y + x * 4, &c, 4);
    }
    H.once([&](CommandList &cl) {
        for (uint32_t i = 0; i < CAPS_IND_TEX_COUNT; ++i)
        {
            cl.use(tex[i].get(), UseCopyDst);
            cl.copyBufferToTexture(tex[i].get(), 0, upload.get(), lay[i]);
            cl.use(tex[i].get(), UseShaderRead);
        }
    });
    return tex;
}

// The buffers the draws read: per-draw data (also in the set), indices, indirect arguments, and the signature the arguments are made for.
struct DrawBuffers
{
    std::shared_ptr<Buffer> data, index, args;   // `data` is read through the set: it must live as long as the draws
    std::shared_ptr<IndirectSignature> sig;
};
DrawBuffers makeDrawBuffers(Device &dev, DescriptorSet &set, int draws)
{
    // Per-draw data, indices, indirect arguments.
    std::vector<DrawData> dd(draws);
    std::vector<IndirectArg> args(draws);
    for (int i = 0; i < draws; ++i)
    {
        const int cx = i % CAPS_COLS, cy = i / CAPS_COLS;
        dd[i] = {-1.0f + 2.0f * float(cx * CAPS_CELL) / CAPS_IND_RT_W, 1.0f - 2.0f * float(cy * CAPS_CELL) / CAPS_IND_RT_H,
                 2.0f * CAPS_CELL / CAPS_IND_RT_W, 2.0f * CAPS_CELL / CAPS_IND_RT_H, drawTex(uint32_t(i)), 0, 0, 0};
        args[i] = {uint32_t(i), 6, 1, 0, 0, 0};
    }
    BufferDesc dataDesc;
    dataDesc.bytes = sizeof(DrawData) * draws;
    dataDesc.mem = Memory::Upload;
    dataDesc.usage = UseShaderRead;
    dataDesc.stride = sizeof(DrawData);
    auto dataBuf = dev.createBuffer(dataDesc, dd.data(), dataDesc.bytes);
    set.setBuffer(CAPS_DRAWDATA_INDEX, dataBuf.get(), uint32_t(draws), sizeof(DrawData));
    BufferDesc indexDesc;
    indexDesc.bytes = sizeof kIndices;
    indexDesc.mem = Memory::Upload;
    indexDesc.usage = UseIndex;
    auto indexBuf = dev.createBuffer(indexDesc, kIndices, sizeof kIndices);
    BufferDesc argDesc;
    argDesc.bytes = sizeof(IndirectArg) * draws;
    argDesc.mem = Memory::Upload;
    argDesc.usage = UseIndirect;
    auto argBuf = dev.createBuffer(argDesc, args.data(), argDesc.bytes);
    return {dataBuf, indexBuf, argBuf, dev.indirectSignature(kLayout, 0, 1)};
}

std::shared_ptr<Pipeline> makeIndirectPipeline(Device &dev)
{
    GraphicsDesc gd;
    gd.layout = &kLayout;
    gd.vs = {"caps-indirect-vs", ShaderStage::Vertex, g_indirect_vs, sizeof g_indirect_vs};
    gd.ps = {"caps-indirect-ps", ShaderStage::Pixel, g_indirect_ps, sizeof g_indirect_ps};
    gd.depthFormat = Format::Unknown;
    gd.depthStencil.depthTest = false;
    return dev.graphicsPipeline(gd);
}

// The target the draws are made into, its readback buffer and the layout the readback is in.
struct IndirectTarget
{
    std::shared_ptr<Texture> rt;
    SubresourceLayout rlay;
    std::shared_ptr<Buffer> rb;
};
IndirectTarget makeIndirectTarget(Device &dev)
{
    TextureDesc rtd;
    rtd.w = CAPS_IND_RT_W, rtd.h = CAPS_IND_RT_H, rtd.usage = UseRenderTarget;
    rtd.clear.colour[3] = 1.0f; // black, alpha 1: what the pass clears to
    auto rt = dev.createTexture(rtd);
    const SubresourceLayout rlay = dev.copyLayout(Format::RGBA8Unorm, CAPS_IND_RT_W, CAPS_IND_RT_H, 0);
    BufferDesc rbDesc;
    rbDesc.bytes = rlay.bytes;
    rbDesc.mem = Memory::Readback;
    auto rb = dev.createBuffer(rbDesc);
    return {rt, rlay, rb};
}

// Every pixel of the readback is its cell's texture colour (or the clear colour where a cell has no draw); a wrong count is noted in `out`. Returns the image hash.
uint64_t verifyImage(Buffer &rb, const SubresourceLayout &rlay, int draws, const char *what, Outcome &out)
{
    const uint8_t *p = rb.mapped();
    int bad = 0;
    for (uint32_t y = 0; y < CAPS_IND_RT_H; ++y)
        for (uint32_t x = 0; x < CAPS_IND_RT_W; ++x)
        {
            const uint32_t cell = (y / CAPS_CELL) * CAPS_COLS + x / CAPS_CELL;
            const uint8_t *px = p + size_t(rlay.rowPitch) * y + x * 4;
            // a cell with no draw is the clear colour: black, alpha 1
            const TexColor c = int(cell) < draws ? texColor(drawTex(cell)) : TexColor{0, 0, 0, 255};
            if (px[0] != c.r || px[1] != c.g || px[2] != c.b || px[3] != c.a)
                ++bad;
        }
    if (bad)
    {
        char b[160];
        std::snprintf(b, sizeof b, "%s: %d pixels wrong; ", what, bad);
        out.note += b, out.ok = false;
    }
    return hashImage(p, rlay);
}

} // namespace

Outcome checkIndirectDraws(Harness &H, int requestedDraws)
{
    Outcome out;
    Device &dev = H.device();
    if (dev.backend() == Backend::Metal) // Metal refuses indirectSignature/executeIndirect: nothing in the game uses them (debt row D2048)
    {
        out.note = "the Metal backend has no indirect execution";
        return out;
    }
    const int draws = std::min(requestedDraws, CAPS_COLS * CAPS_ROWS);

    const std::vector<std::shared_ptr<Texture>> tex = uploadTextures(H);
    // A set before this test's own, so that its base is not slot 0: the shaders take the base as a root constant.
    auto spacer = dev.createDescriptorSet(17, "caps spacer");
    auto set = dev.createDescriptorSet(CAPS_IND_SET_SIZE, "caps indirect");
    if (set->baseIndex() == 0)
    {
        out.ran = true, out.ok = false, out.note = "the descriptor set starts at heap slot 0 behind a set of 17 entries";
        return out;
    }
    for (uint32_t i = 0; i < CAPS_IND_TEX_COUNT; ++i)
        set->set(i, tex[i].get());

    const DrawBuffers buffers = makeDrawBuffers(dev, *set, draws);
    auto pso = makeIndirectPipeline(dev);
    const IndirectTarget target = makeIndirectTarget(dev);
    const auto &rt = target.rt;
    const SubresourceLayout &rlay = target.rlay;
    const auto &rb = target.rb;
    const auto &indexBuf = buffers.index;
    const auto &argBuf = buffers.args;
    const auto &sig = buffers.sig;

    const uint32_t heapBase = set->baseIndex();
    auto setup = [&](CommandList &cl) {
        PassDesc pd;
        pd.colors[0] = {rt.get(), PassDesc::Clear, {0, 0, 0, 1.0f}};
        cl.use(rt.get(), UseRenderTarget);
        cl.beginPass(pd);
        cl.bindLayout(kLayout);
        cl.setPipeline(pso.get());
        cl.setConstants(0, &heapBase, 1, 1);
        cl.setViewport({0, 0, float(CAPS_IND_RT_W), float(CAPS_IND_RT_H)});
        cl.setScissor({0, 0, CAPS_IND_RT_W, CAPS_IND_RT_H});
        cl.setIndexBuffer(indexBuf.get(), 0, sizeof kIndices);
    };
    auto finish = [&](CommandList &cl) {
        cl.endPass();
        cl.use(rt.get(), UseCopySrc);
    };
    auto direct = [&](CommandList &cl, int) {
        setup(cl);
        for (int i = 0; i < draws; ++i)
        {
            const uint32_t id = uint32_t(i);
            cl.setConstants(0, &id, 1);
            cl.drawIndexed(6, 0, 0);
        }
        finish(cl);
    };
    auto indirect = [&](CommandList &cl, int) {
        setup(cl);
        cl.executeIndirect(sig.get(), uint32_t(draws), argBuf.get(), 0);
        finish(cl);
    };
    auto copyOut = [&](CommandList &cl, int) { cl.copyTextureToBuffer(rb.get(), rlay, rt.get()); };
    auto none = [](int) {};
    auto verify = [&](const char *what) { return verifyImage(*rb, rlay, draws, what, out); };

    H.timed("bindless direct draws", none, direct, copyOut);
    const uint64_t h1 = verify("direct");
    H.timed("bindless ExecuteIndirect", none, indirect, copyOut);
    const uint64_t h2 = verify("indirect");
    H.once([&](CommandList &cl) { direct(cl, 0); copyOut(cl, 0); });
    const uint64_t h3 = verify("direct again");
    out.ran = true;
    if (h1 != h2 || h1 != h3)
        out.ok = false, out.note += "images differ; ";
    char b[200];
    std::snprintf(b, sizeof b, "%d draws, image hash %016llx", draws, static_cast<unsigned long long>(h1));
    out.note += b;
    return out;
}

} // namespace kamata::rhi::caps_smoke
