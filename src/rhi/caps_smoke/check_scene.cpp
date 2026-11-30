// rhi/caps_smoke/check_scene.cpp -- one instanced, indexed draw shaped like the renderer's: textures with mips reached by heap
// index and sampled through a static sampler, two colour targets (RGBA8 and RG16F, the second blended), a reversed-Z depth test
// whose result must not depend on the draw order, back-face culling (one quad is wound the wrong way and must not show), a
// per-instance Unorm8x4 vertex attribute (the tint), and then a D32S8 pass whose stencil clear and stencil test decide what is
// drawn. The pixels read back are compared with what the CPU computes.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>

#include "rhi/caps_smoke/caps_layout.h"
#include "rhi/caps_smoke/check.h"

#include "g_scene_ps.h"
#include "g_scene_vs.h"

namespace kamata::rhi::caps_smoke {
namespace {

struct InstanceData
{
    float x, y, w, h, z;
    uint32_t tex, pad0, pad1;
};
static_assert(sizeof(InstanceData) == 32);

constexpr Layout kLayout = makeLayout("caps-scene", /*graphics*/ true, {constantsParam(0, 2)}); // the heap base and the mip

constexpr int kCells = 2;                      // a 2 x 2 grid of cells
constexpr int kCellPixels = CAPS_RT_W / kCells;
// 128, 64 and 32 over 255: a value that converts to a byte exactly, not on a rounding tie, so that every vendor reads the same byte
constexpr float kClearColor[4] = {128.0f / 255.0f, 64.0f / 255.0f, 32.0f / 255.0f, 1.0f};
constexpr float kClearVectors[4] = {0.25f, 0, 0, 0}; // the motion-vector target's start
constexpr uint8_t kClearStencil = 3;                 // the stencil pass's clear

struct Rgba
{
    uint8_t r, g, b, a;
};
Rgba texelOf(uint32_t tex, uint32_t mip)
{
    return {uint8_t(10 + 60 * tex), uint8_t(20 + 40 * mip), uint8_t(200 - 30 * tex - 10 * mip), 255};
}

// Six quads: two pairs overlap in a cell, in both draw orders (the nearer first, the nearer last), and two stand alone.
// The far quad of a pair must lose whichever comes first. Reversed-Z: a larger depth is nearer.
// `mirrored`: wound the other way round, so back-face culling removes it; `tint`: the per-instance colour (R in the low byte).
struct Quad
{
    int cell;
    float z;
    uint32_t tex;
    bool mirrored;
    uint32_t tint;
};
constexpr uint32_t kWhite = 0xFFFFFFFFu, kNoBlue = 0xFF00FFFFu;
// The seventh quad is the nearest in cell 3 and would cover it if it were not culled.
const Quad kQuads[] = {{0, 0.75f, 0, false, kWhite}, {1, 0.25f, 1, false, kWhite}, {2, 0.5f, 2, false, kNoBlue},
                       {3, 0.5f, 0, false, kWhite},  {0, 0.25f, 1, false, kWhite}, {1, 0.75f, 2, false, kWhite},
                       {3, 0.9f, 1, true, kWhite}};
constexpr int kQuadCount = 7;
const uint32_t kWinnerOfCell[kCells * kCells] = {0, 2, 2, 0}; // the texture each cell shows
const bool kCellLosesBlue[kCells * kCells] = {false, false, true, false};

// The motion-vector target is blended additively (the colour target is not): it starts at (0.25, 0) and every quad that passes
// the depth test adds (0.25, -0.5). A cell that shows one quad ends at (0.5, -0.5), one that drew two at (0.75, -1.0). A device
// that applied the colour target's blend state to both would leave the vectors at (0.25, -0.5).
const int kDrawsOfCell[kCells * kCells] = {1, 2, 1, 1};
uint16_t halfOf(float f) // the values this test produces are exactly representable
{
    return f == 0.5f ? 0x3800 : f == 0.75f ? 0x3A00 : f == -0.5f ? 0xB800 : 0xBC00; // 0.5, 0.75, -0.5, -1.0
}

// The D32S8 pass: depth and stencil are cleared (stencil to 3); a draw with the stencil reference 3 shows its quad (cell 0), and
// a draw with reference 4 of two quads (cells 0 and 1) shows nothing, so cell 1 stays the clear colour. Returns the number of
// wrong pixels read back from `color` (copied into `readback` at `colorLayout`).
int stencilPass(Harness &H, const Layout &layout, GraphicsDesc desc, DescriptorSet &set, Buffer &indexBuffer,
                const VertexBinding &tints, Texture &color, Texture &vectors, const SubresourceLayout &colorLayout, Buffer &readback)
{
    Device &dev = H.device();
    desc.depthFormat = Format::D32S8;
    desc.depthStencil.stencil = true;
    desc.depthStencil.stencilFunc = Compare::Equal;
    auto pso = dev.graphicsPipeline(desc);
    TextureDesc dt;
    dt.fmt = Format::D32S8, dt.w = CAPS_RT_W, dt.h = CAPS_RT_H, dt.usage = UseDepthStencil;
    dt.clear.stencil = kClearStencil;
    auto depth = dev.createTexture(dt);
    H.once([&](CommandList &cl) {
        PassDesc pd;
        pd.colors[0] = {&color, PassDesc::Clear, {kClearColor[0], kClearColor[1], kClearColor[2], kClearColor[3]}};
        pd.colors[1] = {&vectors, PassDesc::Clear, {kClearVectors[0], kClearVectors[1], kClearVectors[2], kClearVectors[3]}};
        pd.depth = depth.get();
        pd.depthLoad = PassDesc::Clear;
        pd.clearStencil = kClearStencil;
        cl.use(&color, UseRenderTarget);
        cl.use(&vectors, UseRenderTarget);
        cl.use(depth.get(), UseDepthStencil);
        cl.beginPass(pd);
        cl.bindLayout(layout);
        cl.setPipeline(pso.get());
        const uint32_t constants[2] = {set.baseIndex(), 0};
        cl.setConstants(0, constants, 2);
        cl.setViewport({0, 0, float(CAPS_RT_W), float(CAPS_RT_H)});
        cl.setScissor({0, 0, CAPS_RT_W, CAPS_RT_H});
        cl.setIndexBuffer(&indexBuffer, 0, 6 * sizeof(uint32_t));
        cl.setVertexBuffers(0, &tints, 1);
        cl.setStencilRef(3);
        cl.drawIndexed(6, 0, 0, 1);
        cl.setStencilRef(4);
        cl.drawIndexed(6, 0, 0, 2);
        cl.endPass();
        cl.use(&color, UseCopySrc);
        cl.copyTextureToBuffer(&readback, colorLayout, &color);
    });
    int bad = 0;
    auto at = [&](int cell) {
        const int px = (cell % kCells) * kCellPixels + kCellPixels / 2, py = (cell / kCells) * kCellPixels + kCellPixels / 2;
        return readback.mapped() + colorLayout.offset + size_t(colorLayout.rowPitch) * py + px * 4;
    };
    const Rgba shown = texelOf(kWinnerOfCell[0], 0); // instance 0 is the quad of cell 0 with texture 0
    const uint8_t *c0 = at(0), *c1 = at(1);
    if (c0[0] != shown.r || c0[1] != shown.g || c0[2] != shown.b || c0[3] != shown.a)
        ++bad;
    if (c1[0] != 128 || c1[1] != 64 || c1[2] != 32 || c1[3] != 255)
        ++bad;
    return bad;
}

constexpr uint32_t kIndices[6] = {0, 1, 2, 2, 1, 3};
const VertexAttr kTintAttr{"COLOR", 0, VertexFormat::Unorm8x4, 0, 0, /*perInstance*/ true};

// The textures: CAPS_TEX_COUNT of them, each a chain of solid mips, uploaded through the layouts of one chain.
std::vector<std::shared_ptr<Texture>> uploadTextures(Harness &H)
{
    Device &dev = H.device();
    SubresourceLayout chain[CAPS_TEX_MIPS];
    dev.copyLayoutChain(Format::RGBA8Unorm, CAPS_TEX_SIZE, CAPS_TEX_SIZE, CAPS_TEX_MIPS, 0, chain);
    const uint64_t perTexture = (chain[CAPS_TEX_MIPS - 1].offset + chain[CAPS_TEX_MIPS - 1].bytes + 511) & ~uint64_t(511);
    BufferDesc staging;
    staging.bytes = perTexture * CAPS_TEX_COUNT;
    staging.mem = Memory::Upload;
    auto upload = dev.createBuffer(staging);
    std::vector<std::shared_ptr<Texture>> textures;
    for (uint32_t t = 0; t < CAPS_TEX_COUNT; ++t)
    {
        TextureDesc td;
        td.w = td.h = CAPS_TEX_SIZE;
        td.mips = CAPS_TEX_MIPS;
        textures.push_back(dev.createTexture(td));
        for (uint32_t m = 0; m < CAPS_TEX_MIPS; ++m)
        {
            const uint32_t size = CAPS_TEX_SIZE >> m;
            const Rgba c = texelOf(t, m);
            for (uint32_t y = 0; y < size; ++y)
                for (uint32_t x = 0; x < size; ++x)
                    std::memcpy(upload->mapped() + perTexture * t + chain[m].offset + size_t(chain[m].rowPitch) * y + x * 4, &c, 4);
        }
    }
    H.once([&](CommandList &cl) {
        for (uint32_t t = 0; t < CAPS_TEX_COUNT; ++t)
        {
            cl.use(textures[t].get(), UseCopyDst);
            for (uint32_t m = 0; m < CAPS_TEX_MIPS; ++m)
            {
                SubresourceLayout at = chain[m];
                at.offset += perTexture * t;
                cl.copyBufferToTexture(textures[t].get(), m, upload.get(), at);
            }
            cl.use(textures[t].get(), UseShaderRead);
        }
    });
    return textures;
}

// The instance data (one quad each), the indices, the per-instance tints and the binding of the tints.
struct SceneBuffers
{
    std::shared_ptr<Buffer> instances, indexBuffer, tintBuffer;
    VertexBinding tintBinding;
};
SceneBuffers makeSceneBuffers(Device &dev)
{
    std::vector<InstanceData> data(kQuadCount);
    for (int i = 0; i < kQuadCount; ++i)
    {
        const float cell = 2.0f / kCells;
        const int cx = kQuads[i].cell % kCells, cy = kQuads[i].cell / kCells;
        const float left = -1.0f + cx * cell + 0.05f * cell, size = 0.9f * cell;
        // mirrored: the corners run right to left, which turns the triangles' winding over
        data[i] = {kQuads[i].mirrored ? left + size : left, 1.0f - cy * cell - 0.05f * cell, kQuads[i].mirrored ? -size : size, size,
                   kQuads[i].z, kQuads[i].tex, 0, 0};
    }
    BufferDesc dd;
    dd.bytes = sizeof(InstanceData) * kQuadCount;
    dd.mem = Memory::Upload;
    dd.usage = UseShaderRead;
    dd.stride = sizeof(InstanceData);
    auto instances = dev.createBuffer(dd, data.data(), dd.bytes);
    BufferDesc ib;
    ib.bytes = sizeof kIndices;
    ib.mem = Memory::Upload;
    ib.usage = UseIndex;
    auto indexBuffer = dev.createBuffer(ib, kIndices, sizeof kIndices);
    std::vector<uint32_t> tints(kQuadCount);
    for (int i = 0; i < kQuadCount; ++i)
        tints[i] = kQuads[i].tint;
    BufferDesc tb;
    tb.bytes = sizeof(uint32_t) * kQuadCount;
    tb.mem = Memory::Upload;
    tb.usage = UseVertex;
    auto tintBuffer = dev.createBuffer(tb, tints.data(), tb.bytes);
    return {instances, indexBuffer, tintBuffer, VertexBinding{tintBuffer.get(), 0, uint32_t(tb.bytes), sizeof(uint32_t)}};
}

// The descriptor set: the textures and the instance data.
std::shared_ptr<DescriptorSet> makeSceneSet(Device &dev, const std::vector<std::shared_ptr<Texture>> &textures, Buffer &instances)
{
    auto set = dev.createDescriptorSet(CAPS_SET_SIZE, "caps scene");
    for (uint32_t t = 0; t < CAPS_TEX_COUNT; ++t)
        set->set(t, textures[t].get());
    set->setBuffer(CAPS_INSTANCE_INDEX, &instances, kQuadCount, sizeof(InstanceData));
    return set;
}

// The pipeline's description: the tint attribute, two colour targets (the second blended), reversed-Z depth, back-face culling.
GraphicsDesc sceneDesc()
{
    GraphicsDesc gd;
    gd.layout = &kLayout;
    gd.vs = {"caps-scene-vs", ShaderStage::Vertex, g_scene_vs, sizeof g_scene_vs};
    gd.ps = {"caps-scene-ps", ShaderStage::Pixel, g_scene_ps, sizeof g_scene_ps};
    gd.attrs = &kTintAttr;
    gd.attrCount = 1;
    gd.colorFormats[0] = Format::RGBA8Unorm;
    gd.colorFormats[1] = Format::RG16F;
    gd.depthFormat = Format::D32F;
    gd.depthStencil.depthTest = gd.depthStencil.depthWrite = true;
    gd.depthStencil.depthFunc = Compare::Greater;
    gd.raster.cull = CullMode::Back;
    gd.blend[1] = {true, BlendFactor::One, BlendFactor::One, BlendFactor::One, BlendFactor::One, BlendOp::Add, BlendOp::Add, 0xF};
    return gd;
}

// The two colour targets, the depth target, and the readback buffer that holds both colour targets one after the other.
struct SceneTargets
{
    std::shared_ptr<Texture> color, vectors, depth;
    SubresourceLayout colorLayout, vectorLayout;
    std::shared_ptr<Buffer> readback;
};
SceneTargets makeSceneTargets(Device &dev)
{
    TextureDesc rt;
    rt.w = CAPS_RT_W, rt.h = CAPS_RT_H, rt.usage = UseRenderTarget;
    std::copy(std::begin(kClearColor), std::end(kClearColor), rt.clear.colour);
    auto color = dev.createTexture(rt);
    rt.fmt = Format::RG16F;
    std::copy(std::begin(kClearVectors), std::end(kClearVectors), rt.clear.colour);
    auto vectors = dev.createTexture(rt);
    TextureDesc dt;
    dt.fmt = Format::D32F, dt.w = CAPS_RT_W, dt.h = CAPS_RT_H, dt.usage = UseDepthStencil;
    auto depth = dev.createTexture(dt);
    const SubresourceLayout colorLayout = dev.copyLayout(Format::RGBA8Unorm, CAPS_RT_W, CAPS_RT_H, 0);
    const SubresourceLayout vectorLayout = dev.copyLayout(Format::RG16F, CAPS_RT_W, CAPS_RT_H, colorLayout.offset + colorLayout.bytes);
    BufferDesc rb;
    rb.bytes = vectorLayout.offset + vectorLayout.bytes;
    rb.mem = Memory::Readback;
    auto readback = dev.createBuffer(rb);
    return {color, vectors, depth, colorLayout, vectorLayout, readback};
}

// What one mip's draw uses: the pipeline, the descriptor set, the buffers and the targets.
struct SceneRun
{
    std::shared_ptr<Pipeline> pso;
    std::shared_ptr<DescriptorSet> set;
    SceneBuffers buffers;
    SceneTargets targets;
};

// The scene drawn with the textures' mip `mip` and both colour targets copied to the readback buffer.
void drawMip(Harness &H, const SceneRun &run, uint32_t mip)
{
    const SceneTargets &t = run.targets;
    H.once([&](CommandList &cl) {
        PassDesc pd;
        pd.colors[0] = {t.color.get(), PassDesc::Clear, {kClearColor[0], kClearColor[1], kClearColor[2], kClearColor[3]}};
        pd.colors[1] = {t.vectors.get(), PassDesc::Clear, {kClearVectors[0], kClearVectors[1], kClearVectors[2], kClearVectors[3]}};
        pd.depth = t.depth.get();
        pd.depthLoad = PassDesc::Clear;
        cl.use(t.color.get(), UseRenderTarget);
        cl.use(t.vectors.get(), UseRenderTarget);
        cl.use(t.depth.get(), UseDepthStencil);
        cl.beginPass(pd);
        cl.bindLayout(kLayout);
        cl.setPipeline(run.pso.get());
        const uint32_t constants[2] = {run.set->baseIndex(), mip};
        cl.setConstants(0, constants, 2);
        cl.setViewport({0, 0, float(CAPS_RT_W), float(CAPS_RT_H)});
        cl.setScissor({0, 0, CAPS_RT_W, CAPS_RT_H});
        cl.setIndexBuffer(run.buffers.indexBuffer.get(), 0, sizeof kIndices);
        cl.setVertexBuffers(0, &run.buffers.tintBinding, 1);
        cl.drawIndexed(6, 0, 0, kQuadCount);
        cl.endPass();
        cl.use(t.color.get(), UseCopySrc);
        cl.use(t.vectors.get(), UseCopySrc);
        cl.copyTextureToBuffer(t.readback.get(), t.colorLayout, t.color.get());
        cl.copyTextureToBuffer(t.readback.get(), t.vectorLayout, t.vectors.get());
    });
}

// The number of wrong pixels in the readback of mip `mip`: each cell's colour and motion vectors, and the corner outside every quad.
int wrongPixels(const SceneTargets &t, uint32_t mip)
{
    int bad = 0;
    for (int cell = 0; cell < kCells * kCells; ++cell)
    {
        const int px = (cell % kCells) * kCellPixels + kCellPixels / 2, py = (cell / kCells) * kCellPixels + kCellPixels / 2;
        const uint8_t *c = t.readback->mapped() + t.colorLayout.offset + size_t(t.colorLayout.rowPitch) * py + px * 4;
        Rgba want = texelOf(kWinnerOfCell[cell], mip);
        if (kCellLosesBlue[cell])
            want.b = 0; // the tint of that cell's quad has no blue
        if (c[0] != want.r || c[1] != want.g || c[2] != want.b || c[3] != want.a)
            ++bad;
        uint16_t v[2];
        std::memcpy(v, t.readback->mapped() + t.vectorLayout.offset + size_t(t.vectorLayout.rowPitch) * py + px * 4, 4);
        const float quads = float(kDrawsOfCell[cell]);
        if (v[0] != halfOf(0.25f + 0.25f * quads) || v[1] != halfOf(-0.5f * quads))
            ++bad;
    }
    const uint8_t *corner = t.readback->mapped() + t.colorLayout.offset; // outside every quad: still the clear colour
    if (corner[0] != 128 || corner[1] != 64 || corner[2] != 32 || corner[3] != 255)
        ++bad;
    return bad;
}

} // namespace

Outcome checkScene(Harness &H)
{
    Outcome out;
    Device &dev = H.device();

    const std::vector<std::shared_ptr<Texture>> textures = uploadTextures(H);
    // The instance data, the indices, the descriptor set.
    SceneBuffers buffers = makeSceneBuffers(dev);
    auto set = makeSceneSet(dev, textures, *buffers.instances);
    const GraphicsDesc gd = sceneDesc();
    auto pso = dev.graphicsPipeline(gd);
    SceneTargets targets = makeSceneTargets(dev);
    const SceneRun run{pso, set, buffers, targets};

    int bad = 0;
    for (uint32_t mip = 0; mip < CAPS_TEX_MIPS; ++mip)
    {
        drawMip(H, run, mip);
        bad += wrongPixels(targets, mip);
    }
    bad += stencilPass(H, kLayout, gd, *set, *buffers.indexBuffer, buffers.tintBinding, *targets.color, *targets.vectors, targets.colorLayout, *targets.readback);
    out.ran = true;
    out.ok = bad == 0;
    char b[160];
    std::snprintf(b, sizeof b, "%d mips x (4 cells, 2 targets with a blend on one, depth, cull, tint attribute) and a D32S8 stencil pass: %d wrong", CAPS_TEX_MIPS, bad);
    out.note = b;
    return out;
}

} // namespace kamata::rhi::caps_smoke
