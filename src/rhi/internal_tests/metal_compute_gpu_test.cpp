// Compute pipelines and the binding model on the platform's backend (K13 phase 2, slice B1): root constants, root buffers, a descriptor set of heap buffers and textures,
// null entries, a depth texture read by a shader, and an IEEE-strict multiply-add, through rhi/gpu.h only. The shaders are shaders/compute_test.hlsl. Exits 77 (a skip)
// when no device can be made, or when this build baked no DXIL or has no shader converter (kUnsupportedAdapter).
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "g_compute_bindings_cs.h"
#include "g_compute_depth_cs.h"
#include "g_compute_mad_cs.h"
#include "g_compute_mip_cs.h"
#include "g_compute_null_cs.h"
#include "rhi/gpu.h"

// Not tests/check.h: nothing under src/ includes the test layer (cmake/CheckLayering.cmake).
static int g_failures = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

using namespace kamata::rhi;

namespace {

// b0: the heap base, a scale and an offset; t0 a root SRV; u0 a root UAV.
constexpr Layout kLayout = makeLayout("compute_test", false, {constantsParam(0, 3, StageCompute), bufferParam(0, StageCompute), rwBufferParam(0, StageCompute)});

constexpr uint32_t kW = 16, kH = 8, kTexels = kW * kH;

template <class F>
bool refusesWith(long code, F call) {
  try {
    call();
  } catch (const Error& e) {
    return e.code == code;
  }
  return false;
}

std::shared_ptr<Buffer> upload(Device& d, uint64_t bytes, uint32_t stride, const void* init = nullptr) {
  BufferDesc b;
  b.bytes = bytes, b.mem = Memory::Upload, b.stride = stride;
  return d.createBuffer(b, init, init ? bytes : 0);
}
std::shared_ptr<Buffer> storage(Device& d, uint64_t bytes, uint32_t stride) {
  BufferDesc b;
  b.bytes = bytes, b.stride = stride, b.usage = UseShaderWrite;
  return d.createBuffer(b);
}
std::shared_ptr<Buffer> readback(Device& d, uint64_t bytes) {
  BufferDesc b;
  b.bytes = bytes, b.mem = Memory::Readback;
  return d.createBuffer(b);
}

template <class F>
void run(Device& d, F record) {
  CommandList* cl = d.begin();
  record(*cl);
  d.wait(d.submit(cl));
}

std::shared_ptr<Pipeline> pipeline(Device& d, const char* name, const unsigned char* blob, size_t bytes) {
  return d.computePipeline(kLayout, ShaderRef{name, ShaderStage::Compute, blob, bytes});
}

float halfToFloat(uint16_t h) {
  const int e = (h >> 10) & 31, m = h & 1023;
  const float v = e == 0 ? std::ldexp(float(m), -24) : e == 31 ? INFINITY : std::ldexp(float(m | 1024), e - 25);
  return (h >> 15) ? -v : v;
}

uint32_t bitsOf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, sizeof u);
  return u;
}
void setLayoutState(CommandList& cl, Pipeline* p, uint32_t base, uint32_t scale, uint32_t offset) {
  cl.setPipeline(p);
  const uint32_t words[3] = {base, scale, offset};
  cl.setConstants(0, words, 3);
}

// ---- the descriptor heap -----------------------------------------------------------------------------------------------------------------

void heapRuns(Device& d) {
  {
    auto a = d.createDescriptorSet(1000);
    CHECK(a->count() == 1000 && a->baseIndex() == 0);
    auto b = d.createDescriptorSet(24);
    CHECK(b->baseIndex() == 1000);
  }
  // Both are gone: the whole heap (2^18 entries, the Direct3D 12 heap's size) is one run again, and then there is no room for one entry more.
  auto all = d.createDescriptorSet(1u << 18);
  CHECK(all->baseIndex() == 0);
  CHECK(refusesWith(kLimitExceeded, [&] { (void)d.createDescriptorSet(1); }));
  CHECK(refusesWith(kLimitExceeded, [&] { (void)d.createDescriptorSet(0); }));
  all.reset();
  CHECK(d.createDescriptorSet(5)->baseIndex() == 0);
}

// ---- root constants, root buffers, heap buffers and a heap texture ----------------------------------------------------------------------------

void bindings(Device& d) {
  auto cs = pipeline(d, "bindings", g_compute_bindings_cs, sizeof g_compute_bindings_cs);
  CHECK(cs->layout().paramCount == 3 && !cs->graphics());
  // Pipelines are the caller's (as on Direct3D 12): asking again makes another one, from the converted library the device kept by the shader's content, so a copy of the
  // bytes at another address is the same shader.
  const std::vector<unsigned char> copy(g_compute_bindings_cs, g_compute_bindings_cs + sizeof g_compute_bindings_cs);
  auto again = pipeline(d, "bindings (a copy)", copy.data(), copy.size());
  CHECK(again != cs && again->layout().paramCount == 3);

  auto pad = d.createDescriptorSet(5); // so that the set under test does not start at entry 0
  auto set = d.createDescriptorSet(3);
  CHECK(set->baseIndex() == 5 && set->count() == 3);

  std::vector<uint32_t> in(kTexels), rootIn(kTexels);
  for (uint32_t i = 0; i < kTexels; ++i) in[i] = i * 3 + 1, rootIn[i] = i * 0x01010101u;
  auto inBuf = upload(d, in.size() * 4, 4, in.data());
  auto rootInBuf = upload(d, rootIn.size() * 4, 0, rootIn.data());
  auto out = storage(d, kTexels * 4, 4), rootOut = storage(d, kTexels * 4, 0);
  TextureDesc td;
  td.fmt = Format::RGBA16F, td.w = kW, td.h = kH, td.usage = UseShaderWrite;
  auto image = d.createTexture(td);
  set->setBuffer(0, inBuf.get(), kTexels, 4, false);
  set->setBuffer(1, out.get(), kTexels, 4, true);
  set->set(2, image.get(), {}, true);

  const SubresourceLayout imageAt = d.copyLayout(Format::RGBA16F, kW, kH, 0);
  auto outBack = readback(d, kTexels * 4), rootBack = readback(d, kTexels * 4), imageBack = readback(d, imageAt.bytes);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kLayout);
    setLayoutState(cl, cs.get(), set->baseIndex(), 5, 7);
    cl.setBuffer(0, rootInBuf.get());
    cl.setBuffer(0, rootOut.get(), 0, true);
    cl.dispatch(kW / 8, kH / 8, 1);
    cl.copyBuffer(outBack.get(), 0, out.get(), 0, kTexels * 4);
    cl.copyBuffer(rootBack.get(), 0, rootOut.get(), 0, kTexels * 4);
    cl.copyTextureToBuffer(imageBack.get(), imageAt, image.get(), 0);
  });
  const uint32_t* o = reinterpret_cast<const uint32_t*>(outBack->mapped());
  const uint32_t* r = reinterpret_cast<const uint32_t*>(rootBack->mapped());
  bool ok = true;
  for (uint32_t y = 0; y < kH; ++y)
    for (uint32_t x = 0; x < kW; ++x) {
      const uint32_t i = y * kW + x;
      const uint16_t* t = reinterpret_cast<const uint16_t*>(imageBack->mapped() + imageAt.offset + y * imageAt.rowPitch) + x * 4;
      ok = ok && o[i] == in[i] * 5 + 7 && r[i] == (rootIn[i] ^ i) && halfToFloat(t[0]) == float(i) && halfToFloat(t[1]) == float(in[i]) && halfToFloat(t[2]) == 5.0f &&
           halfToFloat(t[3]) == 7.0f;
    }
  CHECK(ok);

  // A second list over the same state: the constants change between two dispatches of one encoder (a new argument buffer each), and a use() between them is a barrier.
  run(d, [&](CommandList& cl) {
    setLayoutState(cl, cs.get(), set->baseIndex(), 2, 1);
    cl.setBuffer(0, rootInBuf.get());
    cl.setBuffer(0, rootOut.get(), 0, true);
    cl.dispatch(kW / 8, kH / 8, 1);
    cl.use(out.get(), UseShaderWrite);
    const uint32_t scaleAndOffset[2] = {3, 11};
    cl.setConstants(0, scaleAndOffset, 2, 1);
    cl.dispatch(kW / 8, kH / 8, 1);
    cl.copyBuffer(outBack.get(), 0, out.get(), 0, kTexels * 4);
  });
  ok = true;
  for (uint32_t i = 0; i < kTexels; ++i) ok = ok && o[i] == in[i] * 3 + 11;
  CHECK(ok);

  // Thousands of dispatches in one list outgrow the 64 KiB ring (it doubles); the list is used again afterwards, once its fence has passed.
  for (int pass = 0; pass < 2; ++pass) {
    run(d, [&](CommandList& cl) {
      setLayoutState(cl, cs.get(), set->baseIndex(), 1, 0);
      cl.setBuffer(0, rootInBuf.get());
      cl.setBuffer(0, rootOut.get(), 0, true);
      for (uint32_t k = 0; k < 4000; ++k) {
        const uint32_t offset = k + pass * 4000;
        cl.setConstants(0, &offset, 1, 2);
        cl.dispatch(1, 1, 1);
      }
      cl.copyBuffer(outBack.get(), 0, out.get(), 0, kTexels * 4);
    });
    ok = true;
    for (uint32_t y = 0; y < 8; ++y)
      for (uint32_t x = 0; x < 8; ++x) ok = ok && o[y * kW + x] == in[y * kW + x] + 3999 + pass * 4000;
    CHECK(ok);
  }
}

// ---- lists in flight --------------------------------------------------------------------------------------------------------------------

// Many lists submitted before the GPU is done with the first: each keeps the argument ring its own dispatches wrote (a list is handed out again, with its ring, only once
// its fence has passed), so each result is the one of its own constants.
void inFlight(Device& d) {
  auto cs = pipeline(d, "bindings", g_compute_bindings_cs, sizeof g_compute_bindings_cs);
  constexpr uint32_t kLists = 12;
  std::vector<uint32_t> in(kTexels), rootIn(kTexels);
  for (uint32_t i = 0; i < kTexels; ++i) in[i] = i + 1, rootIn[i] = i;
  auto inBuf = upload(d, in.size() * 4, 4, in.data());
  auto rootInBuf = upload(d, rootIn.size() * 4, 0, rootIn.data());
  auto rootOut = storage(d, kTexels * 4, 0);
  TextureDesc td;
  td.fmt = Format::RGBA16F, td.w = kW, td.h = kH, td.usage = UseShaderWrite;
  auto image = d.createTexture(td);
  std::vector<std::shared_ptr<DescriptorSet>> sets;
  std::vector<std::shared_ptr<Buffer>> outs, backs;
  for (uint32_t k = 0; k < kLists; ++k) {
    sets.push_back(d.createDescriptorSet(3));
    outs.push_back(storage(d, kTexels * 4, 4));
    backs.push_back(readback(d, kTexels * 4));
    sets[k]->setBuffer(0, inBuf.get(), kTexels, 4, false);
    sets[k]->setBuffer(1, outs[k].get(), kTexels, 4, true);
    sets[k]->set(2, image.get(), {}, true);
  }
  uint64_t last = 0;
  for (uint32_t k = 0; k < kLists; ++k) {
    CommandList* cl = d.begin();
    cl->bindLayout(kLayout);
    for (uint32_t n = 0; n < 50; ++n) {  // each dispatch writes an argument buffer of its own into the list's ring
      setLayoutState(*cl, cs.get(), sets[k]->baseIndex(), k + 1, 100 * k + n);
      cl->setBuffer(0, rootInBuf.get());
      cl->setBuffer(0, rootOut.get(), 0, true);
      cl->dispatch(kW / 8, kH / 8, 1);
    }
    cl->copyBuffer(backs[k].get(), 0, outs[k].get(), 0, kTexels * 4);
    last = d.submit(cl);  // not waited for
  }
  d.wait(last);
  bool ok = true;
  for (uint32_t k = 0; k < kLists; ++k) {
    const uint32_t* o = reinterpret_cast<const uint32_t*>(backs[k]->mapped());
    for (uint32_t i = 0; i < kTexels; ++i) ok = ok && o[i] == in[i] * (k + 1) + 100 * k + 49;
  }
  CHECK(ok);
}

// ---- a null entry reads zero ----------------------------------------------------------------------------------------------------------------

void nulls(Device& d) {
  auto cs = pipeline(d, "null", g_compute_null_cs, sizeof g_compute_null_cs);
  auto set = d.createDescriptorSet(4);
  auto out = storage(d, kTexels * 4, 4);
  auto back = readback(d, kTexels * 4);
  auto junk = upload(d, kTexels * 4, 0);
  std::memset(junk->mapped(), 0xAB, kTexels * 4);
  // A buffer of 0xAB words, a view of its first 4: a read at word 8 or more is past the view and gives 0 (D3D12's bounds rule; the converter's bounds check).
  std::vector<uint32_t> marked(64, 0xABABABABu);
  auto guarded = upload(d, marked.size() * 4, 4, marked.data());
  set->set(0, nullptr);
  set->setBuffer(1, nullptr, 2048, 4, false);  // 8 KiB: more than the 4 KiB of zeros a null buffer is, and the shader reads at word 1100 (4400 bytes)
  set->setBuffer(2, out.get(), kTexels, 4, true);
  set->setBuffer(3, guarded.get(), 4, 4, false);
  // Null writable entries (review of 4b4a5c97): the bindings shader writes a null RWStructuredBuffer and a null RWTexture2D first. The buffer's writes are dropped (a view of
  // 0 bytes); the texture's land in the null writable texture, which is resident. Clean under MTL_DEBUG_LAYER=1 and MTL_SHADER_VALIDATION=1, and the null reads below still
  // give 0 afterwards (a write that reached a read-only null would show there).
  auto bindingsCs = pipeline(d, "bindings (null writes)", g_compute_bindings_cs, sizeof g_compute_bindings_cs);
  auto writeSet = d.createDescriptorSet(3);
  writeSet->setBuffer(0, guarded.get(), 4, 4, false);
  writeSet->setBuffer(1, nullptr, kTexels, 4, true);
  writeSet->set(2, nullptr, {}, true);
  auto rootOut = storage(d, kTexels * 4, 0);
  run(d, [&](CommandList& cl) {
    setLayoutState(cl, bindingsCs.get(), writeSet->baseIndex(), 3, 1);
    cl.setBuffer(0, junk.get());
    cl.setBuffer(0, rootOut.get(), 0, true);
    cl.dispatch(kW / 8, kH / 8, 1);
  });
  run(d, [&](CommandList& cl) {
    cl.copyBuffer(out.get(), 0, junk.get(), 0, kTexels * 4);
    setLayoutState(cl, cs.get(), set->baseIndex(), 0, 0);
    cl.dispatch(kW / 8, kH / 8, 1);
    cl.copyBuffer(back.get(), 0, out.get(), 0, kTexels * 4);
  });
  const uint32_t* o = reinterpret_cast<const uint32_t*>(back->mapped());
  bool zero = true;
  for (uint32_t i = 0; i < kTexels; ++i) zero = zero && o[i] == 0;
  CHECK(zero);
  if (!zero) std::printf("  nulls: out[0] = %08x, out[%u] = %08x (all must be 0)\n", o[0], kTexels - 1, o[kTexels - 1]);
}

// ---- a set filled after the encoder opened (review B1) -----------------------------------------------------------------------------------------

// A set created and filled after the encoder opened, then used by the encoder's next dispatch. (Slice B1 declared what the live sets name to each encoder, and this set had to be
// declared to the open one; since slice B3 every resource is in the device's residency set from its creation, so the case holds trivially.) The first dispatch opens the encoder,
// the second uses a set that did not exist yet and reads a buffer and writes a buffer nothing else names. (Under MTL_DEBUG_LAYER=1 Metal's validation reports a resource that is
// not resident; the results alone can be right by luck on shared memory.)
void lateSets(Device& d) {
  auto cs = pipeline(d, "bindings", g_compute_bindings_cs, sizeof g_compute_bindings_cs);
  std::vector<uint32_t> in(kTexels), rootIn(kTexels);
  for (uint32_t i = 0; i < kTexels; ++i) in[i] = i * 7 + 2, rootIn[i] = i;
  auto rootInBuf = upload(d, rootIn.size() * 4, 0, rootIn.data());
  auto rootOut = storage(d, kTexels * 4, 0);
  TextureDesc td;
  td.fmt = Format::RGBA16F, td.w = kW, td.h = kH, td.usage = UseShaderWrite;
  auto image = d.createTexture(td);
  auto first = d.createDescriptorSet(3);
  {
    auto a = upload(d, in.size() * 4, 4, in.data());
    auto o = storage(d, kTexels * 4, 4);
    first->setBuffer(0, a.get(), kTexels, 4, false);
    first->setBuffer(1, o.get(), kTexels, 4, true);
    first->set(2, image.get(), {}, true);
    CommandList* cl = d.begin();
    cl->bindLayout(kLayout);
    setLayoutState(*cl, cs.get(), first->baseIndex(), 1, 0);
    cl->setBuffer(0, rootInBuf.get());
    cl->setBuffer(0, rootOut.get(), 0, true);
    cl->dispatch(kW / 8, kH / 8, 1);  // opens the encoder
    // Now the new set: a new input, a new output (read-only, then writable), and a new texture, none of them named by anything before.
    auto second = d.createDescriptorSet(3);
    auto in2 = upload(d, in.size() * 4, 4, in.data());
    auto out2 = storage(d, kTexels * 4, 4);
    auto back = readback(d, kTexels * 4);
    TextureDesc td2 = td;
    auto image2 = d.createTexture(td2);
    second->setBuffer(0, in2.get(), kTexels, 4, false);
    second->setBuffer(1, out2.get(), kTexels, 4, true);
    second->set(2, image2.get(), {}, true);
    const uint32_t words[3] = {second->baseIndex(), 3, 9};
    cl->setConstants(0, words, 3);
    cl->dispatch(kW / 8, kH / 8, 1);
    cl->copyBuffer(back.get(), 0, out2.get(), 0, kTexels * 4);
    d.wait(d.submit(cl));
    const uint32_t* r = reinterpret_cast<const uint32_t*>(back->mapped());
    bool ok = true;
    for (uint32_t i = 0; i < kTexels; ++i) ok = ok && r[i] == in[i] * 3 + 9;
    CHECK(ok);
  }
}

// ---- a view of one mip (DescriptorSet::set with View{mip}) -------------------------------------------------------------------------------------

void mipView(Device& d) {
  auto cs = pipeline(d, "mip", g_compute_mip_cs, sizeof g_compute_mip_cs);
  TextureDesc td;
  td.fmt = Format::R32F, td.w = kW, td.h = kH, td.mips = 2;
  auto tex = d.createTexture(td);
  SubresourceLayout chain[2];
  d.copyLayoutChain(Format::R32F, kW, kH, 2, 0, chain);
  const uint64_t total = chain[1].offset + chain[1].bytes;
  auto src = upload(d, total, 0);
  std::memset(src->mapped(), 0, total);
  for (uint32_t m = 0; m < 2; ++m) {
    const uint32_t w = kW >> m, h = kH >> m;
    for (uint32_t y = 0; y < h; ++y) {
      float* row = reinterpret_cast<float*>(src->mapped() + chain[m].offset + y * chain[m].rowPitch);
      for (uint32_t x = 0; x < w; ++x) row[x] = float(m == 0 ? 100 + y * kW + x : 1000 + y * w + x);
    }
  }
  auto set = d.createDescriptorSet(3);
  auto out = storage(d, 32 * 4, 4);
  auto back = readback(d, 32 * 4);
  set->set(0, tex.get(), View{0});
  set->set(1, tex.get(), View{1});
  set->setBuffer(2, out.get(), 32, 4, true);
  for (uint32_t m = 0; m < 2; ++m) {
    run(d, [&](CommandList& cl) {
      if (m == 0) {
        cl.copyBufferToTexture(tex.get(), 0, src.get(), chain[0], 0, 0);
        cl.copyBufferToTexture(tex.get(), 1, src.get(), chain[1], 0, 0);
      }
      setLayoutState(cl, cs.get(), set->baseIndex(), m, 0);  // the scale word picks the entry
      cl.dispatch(1, 1, 1);
      cl.copyBuffer(back.get(), 0, out.get(), 0, 32 * 4);
    });
    const uint32_t* o = reinterpret_cast<const uint32_t*>(back->mapped());
    bool ok = true;
    for (uint32_t y = 0; y < 4; ++y)
      for (uint32_t x = 0; x < 8; ++x) ok = ok && o[y * 8 + x] == bitsOf(float(m == 0 ? 100 + y * kW + x : 1000 + y * 8 + x));
    CHECK(ok);
    if (!ok) std::printf("  mip view %u read %08x at (0,0) (expected %08x)\n", m, o[0], bitsOf(float(m == 0 ? 100 : 1000)));
  }
}

// ---- a depth texture read through the heap (owed by slice A: its clear could not be read back without a shader) ---------------------------------------------

void depth(Device& d, Format fmt) {
  auto cs = pipeline(d, "depth", g_compute_depth_cs, sizeof g_compute_depth_cs);
  TextureDesc td;
  td.fmt = fmt, td.w = kW, td.h = kH, td.usage = UseDepthStencil;
  td.clear.depth = 0.25f;
  auto tex = d.createTexture(td);
  auto set = d.createDescriptorSet(2);
  auto out = storage(d, kTexels * 4, 4);
  auto back = readback(d, kTexels * 4);
  set->set(0, tex.get());
  set->setBuffer(1, out.get(), kTexels, 4, true);
  run(d, [&](CommandList& cl) {
    cl.clearDepthStencil(tex.get(), 0.25f, 0);
    cl.use(tex.get(), UseShaderRead);
    setLayoutState(cl, cs.get(), set->baseIndex(), 0, 0);
    cl.dispatch(kW / 8, kH / 8, 1);
    cl.copyBuffer(back.get(), 0, out.get(), 0, kTexels * 4);
  });
  const uint32_t* o = reinterpret_cast<const uint32_t*>(back->mapped());
  bool ok = true;
  for (uint32_t i = 0; i < kTexels; ++i) ok = ok && o[i] == bitsOf(0.25f); // exactly 0.25, not nearly
  CHECK(ok);
  if (!ok) std::printf("  depth format %d read %08x for 0.25 (%08x)\n", int(fmt), o[0], bitsOf(0.25f));
}

// ---- IEEE strictness: a * b + c as two roundings -------------------------------------------------------------------------------------------

// Returns false when the GPU fused (the result of fmaf), which parity with the CPU cannot allow.
bool madIsUnfused(Device& d) {
  auto cs = pipeline(d, "mad", g_compute_mad_cs, sizeof g_compute_mad_cs);
  constexpr uint32_t kFinite = 8, kSpecial = 8, kN = 24;
  float a[kN], b[kN], c[kN];
  // Vector 0: (1 + 2^-12)^2 = 1 + 2^-11 + 2^-24 is a tie that rounds to 1 + 2^-11; with c = -(1 + 2^-11) the two roundings give 0 and a fused multiply-add 2^-24. The others are
  // 24-bit mantissas of a generator, with c = -round(a * b): the unfused result is 0, the fused one the rounding error.
  a[0] = b[0] = 1.0f + std::ldexp(1.0f, -12), c[0] = -(1.0f + std::ldexp(1.0f, -11));
  uint32_t state = 12345;
  for (uint32_t i = 1; i < kFinite; ++i) {
    state = state * 1664525u + 1013904223u;
    a[i] = 1.0f + float(state >> 8) * std::ldexp(1.0f, -24);
    state = state * 1664525u + 1013904223u;
    b[i] = 1.0f + float(state >> 8) * std::ldexp(1.0f, -24);
    volatile float rounded = a[i] * b[i];
    c[i] = -rounded;
  }
  // Vectors 8 to 15: infinities and NaNs, which must come through as D3D12 gives them (the converter's default would assume them away; DisableNanInfOptimization keeps them).
  const float inf = INFINITY, nan = std::nanf("");
  float special[8][3] = {
      {inf, 0.0f, 1.0f},          // inf * 0: NaN
      {nan, 1.0f, 1.0f},          // a NaN input stays NaN
      {inf, 2.0f, -inf},          // inf - inf: NaN
      {inf, 1.0f, 1.0f},          // inf
      {-0.0f, 0.0f, -0.0f},       // -0 * 0 + -0: -0
      {1e30f, 1e30f, 0.0f},       // overflows to inf
      {1.0f, inf, -1.0f},         // inf
      {0.0f, nan, 0.0f},          // 0 * NaN: NaN
  };
  for (uint32_t k = 0; k < 8; ++k) a[kFinite + k] = special[k][0], b[kFinite + k] = special[k][1], c[kFinite + k] = special[k][2];
  // Vectors 16 to 23: denormals. Apple GPUs flush FP32 denormals (an operand that is one reads as zero, a denormal result is zero); the converter ignores `-denorm preserve` (debt D2049). The expected value on Metal is
  // the CPU's two roundings with each operand and each result flushed to a signed zero, so a converter that later preserves denormals, or a regression, shows here as a difference.
  const float tiny = std::ldexp(1.0f, -70), minNormal = std::ldexp(1.0f, -126);
  float denormals[8][3] = {
      {1.0e-40f, 256.0f, 0.0f},                       // a denormal operand (IEEE: 2.56e-38, a normal): 0
      {0.0f, 0.0f, 1.0e-40f},                         // a denormal addend: 0
      {tiny, tiny, 0.0f},                             // a denormal product (2^-140): 0
      {-tiny, tiny, -0.0f},                           // the same, negative, plus -0: -0 (the flushed result keeps its sign)
      {std::bit_cast<float>(0x007FFFFFu), 1.0f, 1.0f},  // the largest denormal times 1, plus 1: 1
      {std::ldexp(1.0f, -100), std::ldexp(1.0f, -30), minNormal},  // a denormal product (2^-130) added to the smallest normal: IEEE 1.0625 * 2^-126, flushed 2^-126
      {minNormal, 0.5f, 0.0f},                        // a denormal result of normal operands (2^-127): 0
      {1.0e-40f, 1.0e-40f, -0.0f},                    // 0 + -0: +0
  };
  for (uint32_t k = 0; k < kSpecial; ++k) a[16 + k] = denormals[k][0], b[16 + k] = denormals[k][1], c[16 + k] = denormals[k][2];
  const auto flush = [](float f) { return std::fpclassify(f) == FP_SUBNORMAL ? std::copysign(0.0f, f) : f; };
  uint32_t expected[kN], fused[kN];
  for (uint32_t i = 0; i < kN; ++i) {
    volatile float product = flush(flush(a[i]) * flush(b[i]));
    volatile float sum = flush(flush(product) + flush(c[i]));
    expected[i] = bitsOf(sum);
    fused[i] = bitsOf(std::fmaf(a[i], b[i], c[i]));
  }
  uint32_t different = 0;
  for (uint32_t i = 0; i < kFinite; ++i) different += expected[i] != fused[i];
  CHECK(different >= kFinite - 1);  // the inputs tell a fused result from an unfused one

  auto set = d.createDescriptorSet(4);
  auto ba = upload(d, sizeof a, 4, a), bb = upload(d, sizeof b, 4, b), bc = upload(d, sizeof c, 4, c);
  auto out = storage(d, kN * 4, 4);
  auto back = readback(d, kN * 4);
  set->setBuffer(0, ba.get(), kN, 4, false);
  set->setBuffer(1, bb.get(), kN, 4, false);
  set->setBuffer(2, bc.get(), kN, 4, false);
  set->setBuffer(3, out.get(), kN, 4, true);
  run(d, [&](CommandList& cl) {
    setLayoutState(cl, cs.get(), set->baseIndex(), 0, 0);
    cl.dispatch(kN / 8, 1, 1);
    cl.copyBuffer(back.get(), 0, out.get(), 0, kN * 4);
  });
  const uint32_t* o = reinterpret_cast<const uint32_t*>(back->mapped());
  auto isNan = [](uint32_t bits) { return (bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0; };
  uint32_t equal = 0, equalFused = 0;
  for (uint32_t i = 0; i < kN; ++i) {
    // A NaN is a NaN whatever its payload and sign (the CPUs differ on those); everything else is bit for bit.
    const bool same = o[i] == expected[i] || (isNan(o[i]) && isNan(expected[i]));
    if (!same) std::printf("  mad vector %u: a=%08x b=%08x c=%08x gave %08x, the CPU %08x\n", i, bitsOf(a[i]), bitsOf(b[i]), bitsOf(c[i]), o[i], expected[i]);
    equal += same, equalFused += o[i] == fused[i];
  }
  std::printf("  mad: %u of %u equal the CPU's two roundings (8 finite, 8 with inf and NaN, 8 denormal with the flush to zero), %u equal a fused multiply-add (vector 0: %08x, unfused %08x, fused %08x)\n", equal, kN,
              equalFused, o[0], expected[0], fused[0]);
  CHECK(equal == kN);
  return equal == kN;
}

// ---- refusals and misuse --------------------------------------------------------------------------------------------------------------------

void misuseAndRefusals(Device& d) {
  auto cs = pipeline(d, "bindings", g_compute_bindings_cs, sizeof g_compute_bindings_cs);
  // Pipelines.
  static const unsigned char junk[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
  CHECK(refusesWith(kLimitExceeded, [&] { (void)d.computePipeline(kLayout, ShaderRef{"junk", ShaderStage::Compute, junk, sizeof junk}); }));
  CHECK(refusesWith(kLimitExceeded, [&] { (void)d.computePipeline(kLayout, ShaderRef{"none", ShaderStage::Compute, nullptr, 0}); }));
  CHECK(refusesWith(kLimitExceeded, [&] { (void)d.computePipeline(kLayout, ShaderRef{"vs", ShaderStage::Vertex, g_compute_bindings_cs, sizeof g_compute_bindings_cs}); }));
  CHECK(refusesWith(kLimitExceeded, [&] { (void)d.computePipeline(makeLayout("gfx", true, {}), ShaderRef{"cs", ShaderStage::Compute, g_compute_bindings_cs, sizeof g_compute_bindings_cs}); }));
  CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(GraphicsDesc{}); }));           // no layout (graphics pipelines: rhi_metal_graphics_gpu)
  // Descriptor sets.
  auto set = d.createDescriptorSet(2);
  auto buf = storage(d, 64, 4);
  auto plain = upload(d, 64, 4);
  TextureDesc td;
  td.w = td.h = 4;
  auto readOnly = d.createTexture(td);
  CHECK(refusesWith(kLimitExceeded, [&] { set->setBuffer(2, buf.get(), 1, 4, false); }));            // past the set
  CHECK(refusesWith(kLimitExceeded, [&] { set->set(2, nullptr); }));
  CHECK(refusesWith(kLimitExceeded, [&] { set->setBuffer(0, buf.get(), 17, 4, false); }));           // 68 bytes of a 64-byte buffer
  CHECK(refusesWith(kLimitExceeded, [&] { set->setBuffer(0, plain.get(), 4, 4, true); }));           // writable without UseShaderWrite
  CHECK(refusesWith(kLimitExceeded, [&] { set->set(0, readOnly.get(), {}, true); }));
  CHECK(refusesWith(kLimitExceeded, [&] { set->set(0, readOnly.get(), View{3}); }));                 // no such mip
  CHECK(refusesWith(kUnsupportedAdapter, [&] { set->setAccel(0, nullptr); }));                       // the Mac has no ray tracing
  // Recording.
  CommandList* cl = d.begin();
  CHECK(refusesWith(kLimitExceeded, [&] { cl->dispatch(1, 1, 1); }));                                // no pipeline
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setConstants(0, &td, 1); }));                          // no layout
  cl->bindLayout(kLayout);
  const uint32_t words[4] = {0, 0, 0, 0};
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setConstants(0, words, 4); }));                        // 4 words of 3
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setConstants(1, words, 1); }));                        // no b1
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setBuffer(0, plain.get(), 0, true); }));               // writable needs UseShaderWrite
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setBuffer(3, plain.get()); }));                        // no t3
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setBuffer(0, plain.get(), 64); }));                    // offset at the end
  CHECK(refusesWith(kUnsupportedAdapter, [&] { cl->buildAccel(nullptr); }));                         // no ray tracing, for good
  CHECK(refusesWith(kUnsupportedAdapter, [&] { cl->accelBarrier(nullptr); }));
  CHECK(refusesWith(kUnsupportedAdapter, [&] { cl->compactAccel(nullptr, nullptr); }));
  CHECK(refusesWith(kUnsupportedAdapter, [&] { cl->queryCompactedSize(nullptr); }));
  d.wait(d.submit(cl)); // the list is still good after the refusals
  (void)cs;
}

}  // namespace

int main() {
  std::unique_ptr<Device> dev;
  try {
    dev = Device::create(builtBackend(), DeviceOptions{});
    // A build without DXC bakes one-byte blobs and one without the converter has no pipelines: both refuse with kUnsupportedAdapter, which skips.
    (void)pipeline(*dev, "bindings", g_compute_bindings_cs, sizeof g_compute_bindings_cs);
    (void)dev->createDescriptorSet(1);
  } catch (const Error& e) {
    if (e.code == kUnsupportedAdapter) {
      std::printf("skip: %s\n", e.what());
      return 77;
    }
    throw;
  }
  Device& d = *dev;
  const auto t0 = std::chrono::steady_clock::now();
  // Each section's wall time, so that the cost of a compiler flag (the bounds checks) can be read off the dispatch-heavy ones.
  auto timed = [&](const char* name, auto&& section) {
    const auto s0 = std::chrono::steady_clock::now();
    section();
    std::printf("  %-10s %7.2f ms\n", name, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count());
  };
  timed("heap", [&] { heapRuns(d); });
  timed("bindings", [&] { bindings(d); });
  timed("inFlight", [&] { inFlight(d); });
  timed("lateSets", [&] { lateSets(d); });
  timed("nulls", [&] { nulls(d); });
  timed("mipView", [&] { mipView(d); });
  timed("depth", [&] { depth(d, Format::D32F), depth(d, Format::D32S8); });
  bool unfused = false;
  timed("mad", [&] { unfused = madIsUnfused(d); });
  misuseAndRefusals(d);
  CHECK(!d.caps().rayQuery);
  d.flush();
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::printf("rhi_metal_compute_gpu: %s, %.1f ms, multiply-add %s\n", d.adapterName().c_str(), ms, unfused ? "unfused (IEEE)" : "FUSED");
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
