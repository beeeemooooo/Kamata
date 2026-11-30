// rhi/caps_smoke/check_raytrace.cpp -- inline ray queries: a bottom-level structure for a ground quad and one for a box, a
// top-level structure of 15 instances, a compute pass that shoots one vertical ray per cell and writes the instance id it hits.
// The hit map is compared with the CPU's and its hash equals the stored one (docs/BASELINES.md); the top-level structure is
// rebuilt and refitted in place with the instances moved, each time from a state that differs from the one checked.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "core/hash.h"
#include "rhi/caps_smoke/caps_layout.h"
#include "rhi/caps_smoke/check.h"

#include "g_rayq_cs.h"

namespace kamata::rhi::caps_smoke {
namespace {

constexpr int kBoxes = 14;

constexpr Layout kLayout = makeLayout("caps-ray", /*graphics*/ false, {constantsParam(0, 1)}); // the heap base

void boxOrigin(int k, int shift, int &ix, int &iz)
{
    ix = (k % 7) * 9 + shift;
    iz = (k / 7) * 10 + 3;
}
uint32_t expectedHit(int gx, int gz, int shift)
{
    for (int k = 0; k < kBoxes; ++k)
    {
        int ix, iz;
        boxOrigin(k, shift, ix, iz);
        if (gx >= ix && gx <= ix + 1 && gz >= iz && gz <= iz + 3)
            return uint32_t(k);
    }
    return CAPS_GROUND_ID;
}

constexpr int kInstances = 1 + kBoxes;
constexpr uint32_t kHitCount = CAPS_GRID * CAPS_GRID;
constexpr uint64_t kHitBytes = kHitCount * 4;

// The two bottom-level structures (the ground quad, the unit box), the top-level one of the instances, and the instances' buffer.
struct RayScene
{
    std::shared_ptr<AccelStruct> gblas, bblas, tlas;
    std::shared_ptr<Buffer> instBuf;
};
RayScene makeRayScene(Device &dev)
{
    // Ground quad and unit box.
    const float gv[4][3] = {{-1, 0, -1}, {65, 0, -1}, {-1, 0, 65}, {65, 0, 65}};
    const uint32_t gi[6] = {0, 2, 1, 1, 2, 3};
    float bv[8][3];
    for (int c = 0; c < 8; ++c)
        bv[c][0] = float(c & 1), bv[c][1] = float((c >> 1) & 1), bv[c][2] = float((c >> 2) & 1);
    const uint32_t bi[36] = {0, 1, 3, 0, 3, 2, 4, 6, 7, 4, 7, 5, 0, 4, 5, 0, 5, 1,
                             2, 3, 7, 2, 7, 6, 0, 2, 6, 0, 6, 4, 1, 5, 7, 1, 7, 3};
    auto upload = [&](const void *d, uint64_t n) {
        BufferDesc bd;
        bd.bytes = n;
        bd.mem = Memory::Upload;
        return dev.createBuffer(bd, d, n);
    };
    auto gvb = upload(gv, sizeof gv), gib = upload(gi, sizeof gi), bvb = upload(bv, sizeof bv), bib = upload(bi, sizeof bi);
    const TriangleGeometry gg{gvb.get(), 4, 12, gib.get(), 6}, bg{bvb.get(), 8, 12, bib.get(), 36};
    auto gblas = dev.createBlas({&gg, 1});
    auto bblas = dev.createBlas({&bg, 1});

    BufferDesc instDesc;
    instDesc.bytes = sizeof(AccelInstance) * kInstances;
    instDesc.mem = Memory::Upload;
    auto instBuf = dev.createBuffer(instDesc);
    AccelStruct *refs[] = {gblas.get(), bblas.get()};
    auto tlas = dev.createTlas({instBuf.get(), kInstances, true, refs, 2});
    return {gblas, bblas, tlas, instBuf};
}

// The hit map the compute pass writes (one instance id per ray), its readback, and the descriptor set that holds both it and the top-level structure.
struct HitBuffers
{
    std::shared_ptr<Buffer> hit, hitRead;
    std::shared_ptr<DescriptorSet> set;
};
HitBuffers makeHitBuffers(Device &dev, AccelStruct &tlas)
{
    BufferDesc hitDesc;
    hitDesc.bytes = kHitCount * 4;
    hitDesc.usage = UseShaderWrite;
    hitDesc.stride = 4;
    hitDesc.initial = UseShaderWrite;
    auto hit = dev.createBuffer(hitDesc);
    BufferDesc readDesc;
    readDesc.bytes = hitDesc.bytes;
    readDesc.mem = Memory::Readback;
    auto hitRead = dev.createBuffer(readDesc);
    auto set = dev.createDescriptorSet(CAPS_RAY_SET_SIZE, "caps ray");
    set->setBuffer(CAPS_HIT_INDEX, hit.get(), kHitCount, 4, true);
    set->setAccel(CAPS_TLAS_INDEX, &tlas);
    return {hit, hitRead, set};
}

std::shared_ptr<Pipeline> makeRayPipeline(Device &dev)
{
    ShaderRef cs{"caps-ray-cs", ShaderStage::Compute, g_rayq_cs, sizeof g_rayq_cs};
    return dev.computePipeline(kLayout, cs);
}

// One run of the check: the scene, the hit buffers, the compute pipeline, and the steps that build, move, dispatch and verify.
struct RayRun
{
    RayRun(Harness &harness, Outcome &outcome)
        : H(harness), out(outcome), scene(makeRayScene(harness.device())), hits(makeHitBuffers(harness.device(), *scene.tlas)),
          pso(makeRayPipeline(harness.device())), heapBase(hits.set->baseIndex())
    {
    }

    // The instances at `shift`: the ground, and the boxes moved along.
    void writeInstances(int shift) const
    {
        AccelInstance *d = reinterpret_cast<AccelInstance *>(scene.instBuf->mapped());
        std::memset(d, 0, sizeof(AccelInstance) * kInstances);
        d[0].transform[0] = d[0].transform[5] = d[0].transform[10] = 1.0f;
        d[0].idAndMask = CAPS_GROUND_ID | (0xFFu << 24);
        d[0].blas = scene.gblas->gpuAddress();
        for (int k = 0; k < kBoxes; ++k)
        {
            int ix, iz;
            boxOrigin(k, shift, ix, iz);
            AccelInstance &in = d[1 + k];
            in.transform[0] = 2.0f, in.transform[5] = 1.0f, in.transform[10] = 4.0f;
            in.transform[3] = float(ix), in.transform[11] = float(iz);
            in.idAndMask = uint32_t(k) | (0xFFu << 24);
            in.blas = scene.bblas->gpuAddress();
        }
    }
    void dispatch(CommandList &cl) const
    {
        cl.bindLayout(kLayout);
        cl.setConstants(0, &heapBase, 1);
        cl.setPipeline(pso.get());
        cl.dispatch((CAPS_GRID + 7) / 8, (CAPS_GRID + 7) / 8, 1);
        cl.storageBarrier(hits.hit.get());
    }
    void copyHits(CommandList &cl) const
    {
        cl.use(hits.hit.get(), UseCopySrc);
        cl.copyBuffer(hits.hitRead.get(), 0, hits.hit.get(), 0, kHitBytes);
        cl.use(hits.hit.get(), UseShaderWrite);
    }
    // The hit map against the CPU's at `shift` (a wrong count is noted in `out`); returns its hash.
    uint64_t verify(const char *what, int shift) const
    {
        const uint32_t *h = reinterpret_cast<const uint32_t *>(hits.hitRead->mapped());
        int bad = 0;
        for (int z = 0; z < CAPS_GRID; ++z)
            for (int x = 0; x < CAPS_GRID; ++x)
                if (h[z * CAPS_GRID + x] != expectedHit(x, z, shift))
                    ++bad;
        if (bad)
        {
            char b[160];
            std::snprintf(b, sizeof b, "%s: %d of %u rays wrong; ", what, bad, kHitCount);
            out.note += b, out.ok = false;
        }
        return core::fnv1a64(h, kHitBytes);
    }
    void buildAll(CommandList &cl) const
    {
        cl.buildAccel(scene.gblas.get());
        cl.buildAccel(scene.bblas.get());
        cl.accelBarrier(scene.gblas.get());
        cl.accelBarrier(scene.bblas.get());
        cl.buildAccel(scene.tlas.get());
        cl.accelBarrier(scene.tlas.get());
    }
    void timeBuilds() const
    {
        auto none = [](int) {};
        auto nopost = [](CommandList &, int) {};
        H.timed("BLAS build (ground + box)", none, [&](CommandList &cl, int) {
            cl.buildAccel(scene.gblas.get());
            cl.buildAccel(scene.bblas.get());
            cl.accelBarrier(scene.gblas.get());
            cl.accelBarrier(scene.bblas.get());
        }, nopost);
        auto move = [&](int i) { writeInstances(i & 1); };
        H.timed("TLAS full rebuild (15 instances)", move, [&](CommandList &cl, int) {
            cl.buildAccel(scene.tlas.get());
            cl.accelBarrier(scene.tlas.get());
        }, nopost);
        H.timed("TLAS update in place (15 instances)", move, [&](CommandList &cl, int) {
            cl.buildAccel(scene.tlas.get(), true);
            cl.accelBarrier(scene.tlas.get());
        }, nopost);
        H.timed("ray query dispatch (64 x 64 rays)", none, [&](CommandList &cl, int) { dispatch(cl); }, nopost);
    }
    // The instances at `shift`, the top-level structure rebuilt (or, with `inPlace`, refitted), the rays shot and verified.
    uint64_t moveTo(const char *what, int shift, bool inPlace) const
    {
        writeInstances(shift);
        H.once([&](CommandList &cl) {
            if (inPlace)
                cl.buildAccel(scene.tlas.get(), true);
            else
                cl.buildAccel(scene.tlas.get());
            cl.accelBarrier(scene.tlas.get());
            dispatch(cl);
            copyHits(cl);
        });
        return verify(what, shift);
    }

    Harness &H;
    Outcome &out;
    RayScene scene;
    HitBuffers hits;
    std::shared_ptr<Pipeline> pso;
    uint32_t heapBase;
};

} // namespace

Outcome checkRayQueries(Harness &H)
{
    Outcome out;
    Device &dev = H.device();
    if (!dev.caps().rayQuery)
    {
        out.note = "needs inline ray queries (raytracing tier 1.1 or newer)";
        return out;
    }
    const RayRun run(H, out);

    run.writeInstances(0);
    H.once([&](CommandList &cl) { run.buildAll(cl); run.dispatch(cl); run.copyHits(cl); });
    const uint64_t hashA = run.verify("first build", 0);
    run.timeBuilds();

    // What the timed loops leave depends on the iteration count, so the structure is walked through known states: a full rebuild
    // to the shifted boxes, an in-place update back to the first positions, one forward again, a full rebuild to the start. An
    // update that did nothing leaves the previous state and the hits differ.
    run.moveTo("full rebuild to the shifted boxes", 1, false);
    run.moveTo("update back to the first positions", 0, true);
    run.moveTo("update to the shifted boxes", 1, true);
    const uint64_t hashB = run.moveTo("full rebuild to the first positions", 0, false);

    out.ran = true;
    if (hashA != hashB)
        out.ok = false, out.note += "hit map changed between identical builds; ";
    char b[160];
    std::snprintf(b, sizeof b, "%d instances, hit map hash %016llx", kInstances, static_cast<unsigned long long>(hashA));
    out.note += b;
    return out;
}

} // namespace kamata::rhi::caps_smoke
