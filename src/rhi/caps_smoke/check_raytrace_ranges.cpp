// rhi/caps_smoke/check_raytrace_ranges.cpp -- bottom-level structures made the way a scene needs them: several geometries in one structure,
// each a range of a shared vertex buffer and a shared index buffer (a byte offset to the first vertex and to the first index, a vertex
// stride of 60 bytes with the position first), the shared buffers in GPU memory and moved to a shader-read state for the build, a
// non-opaque geometry whose candidates the ray query decides, a refit of a structure made with allowUpdate, and a compaction.
// The hit map of each stage is compared with the CPU's.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "rhi/caps_smoke/caps_layout.h"
#include "rhi/caps_smoke/check.h"

#include "g_rayq_geom_cs.h"

namespace kamata::rhi::caps_smoke {
namespace {

constexpr uint32_t kStride = 60; // the scene's vertex: a float3 position, then 48 bytes the structure never reads

constexpr Layout kLayout = makeLayout("caps-ray-geom", /*graphics*/ false, {constantsParam(0, 2)}); // heap base, accept non-opaque

struct Quad
{
    float x0, z0, x1, z1;
};

// What the ray of a cell inside `q` must report: the instance id | geometry index << 16, when the geometry is opaque or the ray accepts non-opaque ones.
struct Expect
{
    Quad q;
    uint32_t value;
    bool opaque;
};

uint32_t expectedHit(const std::vector<Expect> &quads, int gx, int gz, bool acceptNonOpaque)
{
    const float px = float(gx) + 0.37f, pz = float(gz) + 0.37f;
    for (const Expect &e : quads)
        if (px >= e.q.x0 && px <= e.q.x1 && pz >= e.q.z0 && pz <= e.q.z1 && (e.opaque || acceptNonOpaque))
            return e.value;
    return CAPS_NO_HIT;
}

void putVertex(uint8_t *vertices, uint32_t at, float x, float y, float z)
{
    uint8_t *v = vertices + uint64_t(at) * kStride;
    std::memset(v, 0x7F, kStride); // finite junk: a wrong stride or offset reads it as a position
    const float p[3] = {x, y, z};
    std::memcpy(v, p, sizeof p);
}

// The four corners of a quad as vertices 0..3 of the range at `first`, and its two triangles as the six indices at `firstIndex` (relative to the range).
void putQuad(uint8_t *vertices, uint32_t first, uint32_t *indices, uint32_t firstIndex, const Quad &q)
{
    putVertex(vertices, first + 0, q.x0, 0, q.z0);
    putVertex(vertices, first + 1, q.x1, 0, q.z0);
    putVertex(vertices, first + 2, q.x0, 0, q.z1);
    putVertex(vertices, first + 3, q.x1, 0, q.z1);
    const uint32_t i[6] = {0, 2, 1, 1, 2, 3};
    std::memcpy(indices + firstIndex, i, sizeof i);
}

// The test's resources and stages. Geometry: structure 1 (instance 1) holds quad A (opaque) and quad B (non-opaque) as ranges of the shared GPU
// buffers; structure 2 (instance 2) holds quad C from CPU-written buffers, so that it can be refitted.
class RangesTest
{
public:
    explicit RangesTest(Harness &h) : H(h), dev(h.device()) {}
    Outcome run();

private:
    static constexpr Quad qa{0, 0, 10, 10}, qb{20, 0, 30, 10}, qc{40, 0, 50, 10}, qcMoved{40, 20, 50, 30};
    // Shared buffers: [3 decoy vertices][A][2 decoys][B] and [6 decoy indices][A][3 decoys][B]; ranges are placed at offsets.
    static constexpr uint32_t kVA = 3, kVB = 3 + 4 + 2, kVertices = kVB + 4;
    static constexpr uint32_t kIA = 6, kIB = 6 + 6 + 3, kIndices = kIB + 6;
    // The refittable structure's own buffers: [2 decoy vertices][C] and [3 decoy indices][C].
    static constexpr uint32_t kVC = 2, kIC = 3;

    std::shared_ptr<Buffer> gpuBuffer(const void *data, uint64_t bytes, uint32_t usage);
    void makeGeometry();
    void makeStructures();
    void makeDispatch();
    void dispatchAndCopy(CommandList &cl, uint32_t accept);
    void buildBlas(CommandList &cl);
    void setInstances(AccelStruct *a, AccelStruct *b);
    void verify(const char *what, bool accept);
    void stageRanges();
    void stageRefit();
    void stageCompaction();

    Harness &H;
    Device &dev;
    Outcome out;
    int failures = 0;
    std::vector<Expect> quads;
    std::vector<uint8_t> cV;
    std::vector<uint32_t> cI;
    std::shared_ptr<Buffer> vb, ib, cvb, cib, instBuf, hit, hitRead;
    std::shared_ptr<AccelStruct> blas1, blas2, tlas;
    std::shared_ptr<DescriptorSet> set;
    std::shared_ptr<Pipeline> pso;
};

std::shared_ptr<Buffer> RangesTest::gpuBuffer(const void *data, uint64_t bytes, uint32_t usage)
{
    BufferDesc d;
    d.bytes = bytes;
    d.usage = usage;
    auto buf = dev.createBuffer(d);
    BufferDesc sd;
    sd.bytes = bytes;
    sd.mem = Memory::Upload;
    auto stage = dev.createBuffer(sd, data, bytes);
    H.once([&](CommandList &cl) {
        cl.use(buf.get(), UseCopyDst);
        cl.copyBuffer(buf.get(), 0, stage.get(), 0, bytes);
        cl.use(buf.get(), usage | UseNonPixelRead); // what a build that reads it needs, with the state a draw needs kept
    });
    return buf;
}

void RangesTest::makeGeometry()
{
    std::vector<uint8_t> sharedV(uint64_t(kVertices) * kStride);
    std::vector<uint32_t> sharedI(kIndices, 0);
    for (uint32_t v = 0; v < kVertices; ++v)
        putVertex(sharedV.data(), v, -500.0f, 0, -500.0f);
    putQuad(sharedV.data(), kVA, sharedI.data(), kIA, qa);
    putQuad(sharedV.data(), kVB, sharedI.data(), kIB, qb);
    vb = gpuBuffer(sharedV.data(), sharedV.size(), UseVertex);
    ib = gpuBuffer(sharedI.data(), sharedI.size() * 4, UseIndex);

    cV.assign(uint64_t(kVC + 4) * kStride, 0);
    cI.assign(kIC + 6, 0);
    for (uint32_t v = 0; v < kVC + 4; ++v)
        putVertex(cV.data(), v, -500.0f, 0, -500.0f);
    putQuad(cV.data(), kVC, cI.data(), kIC, qc);
    BufferDesc cvd;
    cvd.bytes = cV.size();
    cvd.mem = Memory::Upload;
    cvb = dev.createBuffer(cvd, cV.data(), cV.size());
    BufferDesc cid;
    cid.bytes = cI.size() * 4;
    cid.mem = Memory::Upload;
    cib = dev.createBuffer(cid, cI.data(), cI.size() * 4);
}

void RangesTest::makeStructures()
{
    const TriangleGeometry geoms1[2] = {
        {vb.get(), 4, kStride, ib.get(), 6, uint64_t(kVA) * kStride, uint64_t(kIA) * 4, /*opaque*/ true},
        {vb.get(), 4, kStride, ib.get(), 6, uint64_t(kVB) * kStride, uint64_t(kIB) * 4, /*opaque*/ false},
    };
    const TriangleGeometry geom2 = {cvb.get(), 4, kStride, cib.get(), 6, uint64_t(kVC) * kStride, uint64_t(kIC) * 4, true};
    blas1 = dev.createBlas({geoms1, 2, false, true});
    blas2 = dev.createBlas({&geom2, 1, true, true});
    if (blas1->compactedBytes() != 0 || blas1->bytes() == 0 || blas1->scratchBytes() == 0)
    {
        out.note += "a new structure reports no sizes or a compacted size; ";
        ++failures;
    }
    BufferDesc instDesc;
    instDesc.bytes = sizeof(AccelInstance) * 2;
    instDesc.mem = Memory::Upload;
    instBuf = dev.createBuffer(instDesc);
    setInstances(blas1.get(), blas2.get());
    AccelStruct *refs[] = {blas1.get(), blas2.get()};
    tlas = dev.createTlas({instBuf.get(), 2, false, refs, 2});
}

void RangesTest::setInstances(AccelStruct *a, AccelStruct *b)
{
    AccelInstance *d = reinterpret_cast<AccelInstance *>(instBuf->mapped());
    std::memset(d, 0, sizeof(AccelInstance) * 2);
    for (int k = 0; k < 2; ++k)
    {
        d[k].transform[0] = d[k].transform[5] = d[k].transform[10] = 1.0f;
        d[k].idAndMask = uint32_t(k + 1) | (0xFFu << 24);
    }
    d[0].blas = a->gpuAddress();
    d[1].blas = b->gpuAddress();
}

void RangesTest::makeDispatch()
{
    const uint32_t hitCount = CAPS_GRID * CAPS_GRID;
    BufferDesc hitDesc;
    hitDesc.bytes = hitCount * 4;
    hitDesc.usage = UseShaderWrite;
    hitDesc.stride = 4;
    hitDesc.initial = UseShaderWrite;
    hit = dev.createBuffer(hitDesc);
    BufferDesc readDesc;
    readDesc.bytes = hitDesc.bytes;
    readDesc.mem = Memory::Readback;
    hitRead = dev.createBuffer(readDesc);
    set = dev.createDescriptorSet(CAPS_RAY_SET_SIZE, "caps ray ranges");
    set->setBuffer(CAPS_HIT_INDEX, hit.get(), hitCount, 4, true);
    set->setAccel(CAPS_TLAS_INDEX, tlas.get());
    ShaderRef cs{"caps-ray-geom-cs", ShaderStage::Compute, g_rayq_geom_cs, sizeof g_rayq_geom_cs};
    pso = dev.computePipeline(kLayout, cs);
}

void RangesTest::dispatchAndCopy(CommandList &cl, uint32_t accept)
{
    const uint32_t words[2] = {set->baseIndex(), accept};
    cl.bindLayout(kLayout);
    cl.setConstants(0, words, 2);
    cl.setPipeline(pso.get());
    cl.dispatch((CAPS_GRID + 7) / 8, (CAPS_GRID + 7) / 8, 1);
    cl.storageBarrier(hit.get());
    cl.use(hit.get(), UseCopySrc);
    cl.copyBuffer(hitRead.get(), 0, hit.get(), 0, hit->bytes());
    cl.use(hit.get(), UseShaderWrite);
}

void RangesTest::verify(const char *what, bool accept)
{
    const uint32_t *h = reinterpret_cast<const uint32_t *>(hitRead->mapped());
    int bad = 0;
    for (int z = 0; z < CAPS_GRID; ++z)
        for (int x = 0; x < CAPS_GRID; ++x)
            if (h[z * CAPS_GRID + x] != expectedHit(quads, x, z, accept))
                ++bad;
    if (bad)
    {
        char b[160];
        std::snprintf(b, sizeof b, "%s: %d of %d rays wrong; ", what, bad, CAPS_GRID * CAPS_GRID);
        out.note += b;
        ++failures;
    }
}

void RangesTest::buildBlas(CommandList &cl)
{
    cl.use(vb.get(), UseVertex | UseNonPixelRead);
    cl.use(ib.get(), UseIndex | UseNonPixelRead);
    cl.buildAccel(blas1.get());
    cl.buildAccel(blas2.get());
    cl.accelBarrier(blas1.get());
    cl.accelBarrier(blas2.get());
}

void RangesTest::stageRanges()
{
    H.once([&](CommandList &cl) {
        buildBlas(cl);
        cl.buildAccel(tlas.get());
        cl.accelBarrier(tlas.get());
        dispatchAndCopy(cl, 0);
    });
    verify("ranges, non-opaque candidates rejected", false);
    H.once([&](CommandList &cl) { dispatchAndCopy(cl, 1); });
    verify("ranges, non-opaque candidates accepted", true);
}

// C moves to z 20..30 (same topology), the structure is updated in place, the top level rebuilt over it.
void RangesTest::stageRefit()
{
    putQuad(cV.data(), kVC, cI.data(), kIC, qcMoved);
    std::memcpy(cvb->mapped(), cV.data(), cV.size());
    quads[2].q = qcMoved;
    H.once([&](CommandList &cl) {
        cl.buildAccel(blas2.get(), true);
        cl.accelBarrier(blas2.get());
        cl.buildAccel(tlas.get());
        cl.accelBarrier(tlas.get());
        dispatchAndCopy(cl, 1);
    });
    verify("refit of a bottom-level structure", true);
}

// Full rebuilds (the size is recorded by a full build), the sizes read back, a copy into structures of that size, a top level over them.
void RangesTest::stageCompaction()
{
    H.once([&](CommandList &cl) {
        buildBlas(cl);
        cl.queryCompactedSize(blas1.get());
        cl.queryCompactedSize(blas2.get());
    });
    const uint64_t s1 = blas1->compactedBytes(), s2 = blas2->compactedBytes();
    if (s1 == 0 || s2 == 0 || s1 > blas1->bytes() || s2 > blas2->bytes())
    {
        char b[160];
        std::snprintf(b, sizeof b, "compacted sizes %llu and %llu of %llu and %llu; ", (unsigned long long)s1, (unsigned long long)s2,
                      (unsigned long long)blas1->bytes(), (unsigned long long)blas2->bytes());
        out.note += b;
        ++failures;
    }
    auto c1 = dev.createCompactedBlas(*blas1), c2 = dev.createCompactedBlas(*blas2);
    if (!c1 || !c2)
    {
        out.note += "no compacted structure; ";
        ++failures;
        return;
    }
    setInstances(c1.get(), c2.get());
    AccelStruct *crefs[] = {c1.get(), c2.get()};
    auto tlas2 = dev.createTlas({instBuf.get(), 2, false, crefs, 2});
    set->setAccel(CAPS_TLAS_INDEX, tlas2.get());
    H.once([&](CommandList &cl) {
        cl.compactAccel(c1.get(), blas1.get());
        cl.compactAccel(c2.get(), blas2.get());
        cl.accelBarrier(c1.get());
        cl.accelBarrier(c2.get());
        cl.buildAccel(tlas2.get());
        cl.accelBarrier(tlas2.get());
        dispatchAndCopy(cl, 1);
    });
    verify("compacted structures", true);
    char b[160];
    std::snprintf(b, sizeof b, "compacted %llu -> %llu and %llu -> %llu bytes", (unsigned long long)blas1->bytes(), (unsigned long long)s1,
                  (unsigned long long)blas2->bytes(), (unsigned long long)s2);
    out.note += b;
}

Outcome RangesTest::run()
{
    if (!dev.caps().rayQuery)
    {
        out.note = "needs inline ray queries (raytracing tier 1.1 or newer)";
        return out;
    }
    // A at (instance 1, geometry 0), B at (1, 1) non-opaque, C at (2, 0).
    quads = {{qa, 1u, true}, {qb, 1u | (1u << 16), false}, {qc, 2u, true}};
    makeGeometry();
    makeStructures();
    makeDispatch();
    stageRanges();
    stageRefit();
    stageCompaction();
    out.ran = true;
    out.ok = failures == 0;
    return out;
}

} // namespace

Outcome checkRayRanges(Harness &H)
{
    return RangesTest(H).run();
}

} // namespace kamata::rhi::caps_smoke
