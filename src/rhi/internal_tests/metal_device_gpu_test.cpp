// The Metal device with no shader (K13 phase 2, slice A): buffers, textures, copies, clears, timestamps and fences through rhi/gpu.h only, on the platform's
// backend (builtBackend()). Exits 77 (a skip) when no device can be made (kUnsupportedAdapter).
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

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

std::shared_ptr<Buffer> upload(Device& d, uint64_t bytes, const void* init = nullptr) {
  BufferDesc b;
  b.bytes = bytes, b.mem = Memory::Upload;
  return d.createBuffer(b, init, init ? bytes : 0);
}
std::shared_ptr<Buffer> readback(Device& d, uint64_t bytes) {
  BufferDesc b;
  b.bytes = bytes, b.mem = Memory::Readback;
  return d.createBuffer(b);
}

// Runs `record` in one list and waits for it.
template <class F>
void run(Device& d, F record) {
  CommandList* cl = d.begin();
  record(*cl);
  d.wait(d.submit(cl));
}

// True when `call` throws rhi::Error with `code`.
template <class F>
bool refusesWith(long code, F call) {
  try {
    call();
  } catch (const Error& e) {
    return e.code == code;
  }
  return false;
}

void buffers(Device& d) {
  std::vector<uint8_t> data(1024);
  for (size_t i = 0; i < data.size(); ++i) data[i] = uint8_t(i * 7 + 3);
  // Upload -> Gpu -> Readback, and a Gpu buffer made with initial bytes (the staging path) -> Readback.
  auto up = upload(d, data.size(), data.data());
  BufferDesc gd;
  gd.bytes = data.size();
  auto gpu = d.createBuffer(gd);
  auto back = readback(d, data.size());
  CHECK(up->mapped() != nullptr && back->mapped() != nullptr && gpu->mapped() == nullptr);
  run(d, [&](CommandList& cl) {
    cl.copyBuffer(gpu.get(), 0, up.get(), 0, data.size());
    cl.copyBuffer(back.get(), 0, gpu.get(), 0, data.size());
  });
  CHECK(std::memcmp(back->mapped(), data.data(), data.size()) == 0);
  // A Gpu buffer has no CPU address: initial bytes are refused (Direct3D 12 ignores them silently; the Windows follow-up is in phase1.md).
  CHECK(refusesWith(kLimitExceeded, [&] { (void)d.createBuffer(gd, data.data(), data.size()); }));
  // An Upload buffer's initial bytes are the first of its contents, and a shorter init leaves the rest.
  auto half = upload(d, 64, data.data());
  CHECK(std::memcmp(half->mapped(), data.data(), 64) == 0);
}

// A buffer -> texture -> buffer round trip through copyLayout: the rows of the texel data must come back unchanged.
void roundTrip(Device& d, Format f, uint32_t w, uint32_t h) {
  const FormatInfo fi = formatInfo(f);
  const SubresourceLayout lay = d.copyLayout(f, w, h, 0);
  CHECK(lay.rowPitch % 256 == 0 && lay.offset % 512 == 0);
  const uint32_t rowBytes = ((w + fi.blockW - 1) / fi.blockW) * fi.blockBytes;
  CHECK(lay.bytes == uint64_t(lay.rows - 1) * lay.rowPitch + rowBytes);
  std::vector<uint8_t> src(lay.offset + lay.bytes, 0);
  for (uint32_t r = 0; r < lay.rows; ++r)
    for (uint32_t i = 0; i < rowBytes; ++i) src[lay.offset + uint64_t(r) * lay.rowPitch + i] = uint8_t(r * 31 + i * 5 + 1);
  auto up = upload(d, src.size(), src.data());
  auto back = readback(d, src.size());
  TextureDesc td;
  td.fmt = f, td.w = w, td.h = h;
  auto tex = d.createTexture(td);
  CHECK(tex->allocatedBytes() == d.textureBytes(td) && tex->allocatedBytes() > 0);
  run(d, [&](CommandList& cl) {
    cl.copyBufferToTexture(tex.get(), 0, up.get(), lay);
    cl.copyTextureToBuffer(back.get(), lay, tex.get(), 0);
  });
  bool same = true;
  for (uint32_t r = 0; r < lay.rows; ++r)
    same = same && std::memcmp(back->mapped() + lay.offset + uint64_t(r) * lay.rowPitch, src.data() + lay.offset + uint64_t(r) * lay.rowPitch, rowBytes) == 0;
  CHECK(same);
}

void chain(Device& d) {
  SubresourceLayout l[5];
  d.copyLayoutChain(Format::RGBA8Unorm, 16, 16, 5, 100, l);
  CHECK(l[0].offset == 512);
  for (int i = 0; i < 5; ++i) {
    CHECK(l[i].offset % 512 == 0 && l[i].rowPitch % 256 == 0);
    if (i) CHECK(l[i].offset >= l[i - 1].offset + l[i - 1].bytes);
  }
  CHECK(l[4].rows == 1);
}

uint32_t levelsOf(uint32_t w, uint32_t h) {
  uint32_t n = 1;
  for (uint32_t s = w > h ? w : h; s > 1; s >>= 1) ++n;
  return n;
}

// A whole mip chain through copyLayoutChain: every level uploaded, read back and compared row by row, the tail levels below one block included (a 2x2 and a 1x1
// BC mip have a 4x4 footprint). The data is a function of the level, the row and the byte.
void chainRoundTrip(Device& d, Format f, uint32_t w, uint32_t h) {
  const FormatInfo fi = formatInfo(f);
  const uint32_t levels = levelsOf(w, h);
  std::vector<SubresourceLayout> lay(levels);
  d.copyLayoutChain(f, w, h, levels, 0, lay.data());
  const uint64_t total = lay[levels - 1].offset + lay[levels - 1].bytes;
  auto rowBytesOf = [&](uint32_t level) {
    const uint32_t mw = w >> level ? w >> level : 1;
    return ((mw + fi.blockW - 1) / fi.blockW) * fi.blockBytes;
  };
  std::vector<uint8_t> src(total, 0);
  for (uint32_t l = 0; l < levels; ++l)
    for (uint32_t r = 0; r < lay[l].rows; ++r)
      for (uint32_t i = 0; i < rowBytesOf(l); ++i) src[lay[l].offset + uint64_t(r) * lay[l].rowPitch + i] = uint8_t(l * 53 + r * 17 + i * 3 + 1);
  auto up = upload(d, total, src.data());
  auto back = readback(d, total);
  TextureDesc td;
  td.fmt = f, td.w = w, td.h = h, td.mips = levels;
  auto tex = d.createTexture(td);
  run(d, [&](CommandList& cl) {
    for (uint32_t l = 0; l < levels; ++l) cl.copyBufferToTexture(tex.get(), l, up.get(), lay[l]);
    for (uint32_t l = 0; l < levels; ++l) cl.copyTextureToBuffer(back.get(), lay[l], tex.get(), l);
  });
  bool same = true;
  for (uint32_t l = 0; l < levels; ++l)
    for (uint32_t r = 0; r < lay[l].rows; ++r)
      same = same && std::memcmp(back->mapped() + lay[l].offset + uint64_t(r) * lay[l].rowPitch, src.data() + lay[l].offset + uint64_t(r) * lay[l].rowPitch,
                                 rowBytesOf(l)) == 0;
  CHECK(same);
}

// copyTexture: a sub-box of a filled texture lands at (dstX, dstY) of another, the rest of it untouched (cleared to a colour first).
void copyTextureChecks(Device& d) {
  const uint32_t W = 8, H = 8;
  const SubresourceLayout lay = d.copyLayout(Format::RGBA8Unorm, W, H, 0);
  std::vector<uint8_t> src(lay.offset + lay.bytes, 0);
  for (uint32_t y = 0; y < H; ++y)
    for (uint32_t x = 0; x < W; ++x)
      for (uint32_t c = 0; c < 4; ++c) src[lay.offset + uint64_t(y) * lay.rowPitch + x * 4 + c] = uint8_t(y * 32 + x * 4 + c + 1);
  auto up = upload(d, src.size(), src.data());
  auto back = readback(d, src.size());
  TextureDesc td;
  td.fmt = Format::RGBA8Unorm, td.w = W, td.h = H, td.usage = UseRenderTarget;
  auto a = d.createTexture(td), b = d.createTexture(td);
  const float blue[4] = {0.0f, 0.0f, 1.0f, 1.0f};
  const Rect box{1, 2, 4, 5}; // 3x3 texels
  run(d, [&](CommandList& cl) {
    cl.copyBufferToTexture(a.get(), 0, up.get(), lay);
    cl.clearColor(b.get(), blue);
    cl.copyTexture(b.get(), 4, 3, a.get(), &box);
    cl.copyTextureToBuffer(back.get(), lay, b.get(), 0);
  });
  bool ok = true;
  for (uint32_t y = 0; y < H; ++y)
    for (uint32_t x = 0; x < W; ++x) {
      const uint8_t* p = back->mapped() + lay.offset + uint64_t(y) * lay.rowPitch + x * 4;
      const bool inside = x >= 4 && x < 7 && y >= 3 && y < 6;
      for (uint32_t c = 0; c < 4; ++c) {
        const uint32_t sx = x - 4 + 1, sy = y - 3 + 2;
        const uint8_t want = inside ? uint8_t(sy * 32 + sx * 4 + c + 1) : (c == 2 || c == 3 ? 255 : 0);
        ok = ok && p[c] == want;
      }
    }
  CHECK(ok);
  // The whole texture (no box), same size at (0, 0): b is now a.
  run(d, [&](CommandList& cl) {
    cl.copyTexture(b.get(), 0, 0, a.get());
    cl.copyTextureToBuffer(back.get(), lay, b.get(), 0);
  });
  bool same = true;
  for (uint32_t y = 0; y < H; ++y) same = same && std::memcmp(back->mapped() + lay.offset + uint64_t(y) * lay.rowPitch, src.data() + lay.offset + uint64_t(y) * lay.rowPitch, W * 4) == 0;
  CHECK(same);
  // A block format: a whole BC7 texture copied, then read back (on the whole-chain path above its bytes are known; here only that a copy of one runs and agrees).
  if (d.supports(Format::BC7, FormatSample)) {
    const SubresourceLayout bl = d.copyLayout(Format::BC7, 16, 8, 0);
    std::vector<uint8_t> bsrc(bl.offset + bl.bytes, 0);
    for (uint32_t r = 0; r < bl.rows; ++r)
      for (uint32_t i = 0; i < 64; ++i) bsrc[bl.offset + uint64_t(r) * bl.rowPitch + i] = uint8_t(r * 40 + i + 1);
    auto bup = upload(d, bsrc.size(), bsrc.data());
    auto bback = readback(d, bsrc.size());
    TextureDesc bd;
    bd.fmt = Format::BC7, bd.w = 16, bd.h = 8;
    auto s1 = d.createTexture(bd), s2 = d.createTexture(bd);
    run(d, [&](CommandList& cl) {
      cl.copyBufferToTexture(s1.get(), 0, bup.get(), bl);
      cl.copyTexture(s2.get(), 0, 0, s1.get());
      cl.copyTextureToBuffer(bback.get(), bl, s2.get(), 0);
    });
    bool bsame = true;
    for (uint32_t r = 0; r < bl.rows; ++r) bsame = bsame && std::memcmp(bback->mapped() + bl.offset + uint64_t(r) * bl.rowPitch, bsrc.data() + bl.offset + uint64_t(r) * bl.rowPitch, 64) == 0;
    CHECK(bsame);
  }
}

void clears(Device& d) {
  TextureDesc td;
  td.fmt = Format::RGBA8Unorm, td.w = 8, td.h = 8, td.usage = UseRenderTarget;
  auto tex = d.createTexture(td);
  const SubresourceLayout lay = d.copyLayout(Format::RGBA8Unorm, 8, 8, 0);
  auto back = readback(d, lay.offset + lay.bytes);
  const float rgba[4] = {0.0f, 1.0f, 0.5f, 1.0f};
  run(d, [&](CommandList& cl) {
    cl.clearColor(tex.get(), rgba);
    cl.copyTextureToBuffer(back.get(), lay, tex.get(), 0);
  });
  bool ok = true;
  for (uint32_t y = 0; y < 8; ++y)
    for (uint32_t x = 0; x < 8; ++x) {
      const uint8_t* p = back->mapped() + lay.offset + uint64_t(y) * lay.rowPitch + x * 4;
      ok = ok && p[0] == 0 && p[1] == 255 && (p[2] == 127 || p[2] == 128) && p[3] == 255;
    }
  CHECK(ok);
  // Depth: it cannot be read back here. copyTextureToBuffer refuses a depth texture (no copy layout, as on Direct3D 12: the renderer reads depth through a shader
  // view) and a depth read needs a shader, which this slice has none of. So the clear to 0.25 is recorded and run, a copyTexture carries it to a second depth
  // texture (the same format, run under MTL_DEBUG_LAYER=1 by the gate so Metal validates the clear and the copy), and the refusals are checked. The value itself
  // is read back by the first slice that has a shader.
  for (Format f : {Format::D32F, Format::D32S8}) {
    TextureDesc dd;
    dd.fmt = f, dd.w = 8, dd.h = 8, dd.usage = UseDepthStencil;
    auto depth = d.createTexture(dd), depth2 = d.createTexture(dd);
    run(d, [&](CommandList& cl) {
      cl.clearDepthStencil(depth.get(), 0.25f, 3);
      cl.copyTexture(depth2.get(), 0, 0, depth.get());
    });
    CHECK(refusesWith(kLimitExceeded, [&] { run(d, [&](CommandList& cl) { cl.copyTextureToBuffer(back.get(), lay, depth.get(), 0); }); }));
    d.flush();
  }
  // Refusals: a colour clear of a depth texture and the reverse; the list is still usable after (the next call submits it).
  TextureDesc dd;
  dd.fmt = Format::D32F, dd.w = 4, dd.h = 4, dd.usage = UseDepthStencil;
  auto depth = d.createTexture(dd);
  CommandList* cl = d.begin();
  CHECK(refusesWith(kLimitExceeded, [&] { cl->clearColor(depth.get(), rgba); }));
  CHECK(refusesWith(kLimitExceeded, [&] { cl->clearDepthStencil(tex.get(), 1.0f, 0); }));
  d.wait(d.submit(cl));
}

void timestamps(Device& d) {
  if (d.caps().timestampFrequency == 0) {
    std::printf("timestamps: not supported on this GPU, skipped\n");
    return;
  }
  auto set = d.createTimestamps(4);
  auto up = upload(d, 4096);
  BufferDesc gd;
  gd.bytes = 4096;
  auto gpu = d.createBuffer(gd);
  run(d, [&](CommandList& cl) {
    cl.timestamp(set.get(), 0);
    cl.copyBuffer(gpu.get(), 0, up.get(), 0, 4096);
    cl.timestamp(set.get(), 1);
    cl.copyBuffer(up.get(), 0, gpu.get(), 0, 4096);
    cl.timestamp(set.get(), 2);
    cl.resolveTimestamps(set.get(), 0, 3);
  });
  uint64_t t[3] = {};
  d.readTimestamps(*set, 0, 3, t);
  CHECK(t[0] != 0 && t[0] <= t[1] && t[1] <= t[2]);
  CHECK(t[2] - t[0] < d.caps().timestampFrequency); // under a second
}

void fences(Device& d) {
  const uint64_t m = d.mark();
  CHECK(d.completed() <= m);
  d.wait(m);
  CHECK(d.completed() >= m);
  CHECK(d.wait(m) == 0.0);
  CommandList* cl = d.begin();
  const uint64_t v = d.submit(cl);
  CHECK(v > m);
  d.flush();
  CHECK(d.completed() >= v);
  // A retired object is released once the GPU is past its fence.
  auto b = upload(d, 64);
  std::weak_ptr<Object> weak = b;
  d.retire(std::move(b));
  d.flush();
  d.submit(d.begin()); // begin() collects what the GPU is past
  CHECK(weak.expired());
}

// Scopes: nested and balanced ones run; a submit with one open throws and the device still works; the depth limit throws.
void scopes(Device& d) {
  run(d, [&](CommandList& cl) {
    cl.beginScope("outer");
    cl.beginScope("inner");
    cl.endScope();
    cl.endScope();
  });
  {
    CommandList* cl = d.begin();
    cl->beginScope("open");
    CHECK(refusesWith(kLimitExceeded, [&] { d.submit(cl); }));
  }
  run(d, [&](CommandList& cl) { cl.beginScope("after"), cl.endScope(); }); // the device and its lists still work
  {
    CommandList* cl = d.begin();
    CHECK(refusesWith(kLimitExceeded, [&] { cl->endScope(); })); // none is open
    for (uint32_t i = 0; i < kMaxScopeDepth; ++i) cl->beginScope("deep");
    CHECK(refusesWith(kLimitExceeded, [&] { cl->beginScope("too deep"); }));
    for (uint32_t i = 0; i < kMaxScopeDepth; ++i) cl->endScope();
    d.wait(d.submit(cl));
  }
  {
    CommandList* cl = d.begin(); // kMaxScopesPerList in one list, then one more
    for (uint32_t i = 0; i < kMaxScopesPerList; ++i) cl->beginScope("n"), cl->endScope();
    CHECK(refusesWith(kLimitExceeded, [&] { cl->beginScope("one more"); }));
    d.wait(d.submit(cl));
  }
}

// Misuse is rhi::Error (kLimitExceeded), never a Metal assertion; the list stays usable.
void misuse(Device& d) {
  auto small = upload(d, 64), other = upload(d, 64);
  BufferDesc gd;
  gd.bytes = 64;
  auto gpu = d.createBuffer(gd);
  TextureDesc td;
  td.fmt = Format::RGBA8Unorm, td.w = 8, td.h = 8;
  auto tex = d.createTexture(td);
  TextureDesc bd;
  bd.fmt = Format::BC7, bd.w = 16, bd.h = 16;
  auto bc = d.createTexture(bd);
  const SubresourceLayout lay = d.copyLayout(Format::RGBA8Unorm, 8, 8, 0);
  auto big = upload(d, lay.offset + lay.bytes);
  CommandList* cl = d.begin();
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBuffer(gpu.get(), 0, small.get(), 32, 64); })); // past the source
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBuffer(gpu.get(), 1, small.get(), 0, 64); }));  // past the destination
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBufferToTexture(tex.get(), 1, big.get(), lay); }));  // no mip 1
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBufferToTexture(tex.get(), 0, small.get(), lay); })); // the footprint is past the buffer
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBufferToTexture(tex.get(), 0, big.get(), lay, 8, 0); })); // the origin is outside
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBufferToTexture(tex.get(), 0, big.get(), lay, 4, 0); })); // 8 wide at x = 4: past the mip, not clamped
  SubresourceLayout wide = lay;
  wide.width = 16;
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBufferToTexture(tex.get(), 0, big.get(), wide); })); // a footprint larger than the mip
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyTextureToBuffer(big.get(), wide, tex.get(), 0); }));
  if (d.supports(Format::BC7, FormatSample)) {
    const SubresourceLayout bl = d.copyLayout(Format::BC7, 16, 16, 0);
    auto bbig = upload(d, bl.offset + bl.bytes);
    CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBufferToTexture(bc.get(), 0, bbig.get(), bl, 2, 0); })); // not on a block
    CHECK(refusesWith(kLimitExceeded, [&] { cl->copyBufferToTexture(bc.get(), 0, bbig.get(), bl, 0, 6); }));
    const Rect odd{1, 0, 5, 4};
    CHECK(refusesWith(kLimitExceeded, [&] { cl->copyTexture(bc.get(), 0, 0, bc.get(), &odd); }));
  }
  const Rect outside{0, 0, 9, 8};
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyTexture(tex.get(), 0, 0, tex.get(), &outside); }));
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyTexture(tex.get(), 1, 0, tex.get()); })); // 8 wide at x = 1
  CHECK(refusesWith(kLimitExceeded, [&] { cl->copyTexture(bc.get(), 0, 0, tex.get()); }));  // the formats differ
  d.wait(d.submit(cl));
}

template <class F>
bool refuses(F call) {
  try {
    call();
  } catch (const Error& e) {
    return e.code == kUnsupportedAdapter;
  }
  return false;
}

void refusals(Device& d) {
  // The Mac has no ray tracing, for good: every acceleration-structure call refuses with the code a GPU test skips for. (Descriptor sets and compute pipelines are
  // rhi_metal_compute_gpu's, graphics pipelines rhi_metal_graphics_gpu's.)
  CHECK(refusesWith(kUnsupportedAdapter, [&] { (void)d.createBlas(BlasDesc{}); }));
  CHECK(refusesWith(kUnsupportedAdapter, [&] { (void)d.createTlas(TlasDesc{}); }));
  CHECK(refuses([&] { (void)d.indirectSignature(Layout{}, 0, 1); }));
  std::string why;
  CHECK(d.upscaler(UpscalerKind::Fsr, why) == nullptr && !why.empty());
  CHECK(!d.caps().rayQuery);
}

}  // namespace

int main() {
  std::unique_ptr<Device> dev;
  try {
    dev = Device::create(builtBackend(), DeviceOptions{});
  } catch (const Error& e) {
    if (e.code == kUnsupportedAdapter) {
      std::printf("skip: %s\n", e.what());
      return 77;
    }
    throw;
  }
  Device& d = *dev;
  CHECK(d.backend() == builtBackend());
  CHECK(!d.adapterName().empty() && d.adapterName() != "?");
  CHECK(d.memoryInfo().valid && d.memoryInfo().localBudget > 0);
  CHECK(d.supports(Format::RGBA8Unorm, FormatSample | FormatRenderTarget | FormatTypedUavStore | FormatBlend));
  CHECK(d.supports(Format::D32S8, FormatSample) && !d.supports(Format::D32F, FormatRenderTarget));
  const auto t0 = std::chrono::steady_clock::now();
  buffers(d);
  roundTrip(d, Format::RGBA8Unorm, 13, 9);
  roundTrip(d, Format::R8Unorm, 20, 5);
  if (d.supports(Format::BC7, FormatSample)) roundTrip(d, Format::BC7, 16, 16);
  if (d.supports(Format::BC1, FormatSample)) roundTrip(d, Format::BC1, 32, 8);
  chain(d);
  chainRoundTrip(d, Format::RGBA8Unorm, 13, 9);
  if (d.supports(Format::BC7, FormatSample)) chainRoundTrip(d, Format::BC7, 16, 16);
  if (d.supports(Format::BC7, FormatSample)) chainRoundTrip(d, Format::BC7, 13, 9);
  if (d.supports(Format::BC1, FormatSample)) chainRoundTrip(d, Format::BC1, 20, 12);
  copyTextureChecks(d);
  clears(d);
  scopes(d);
  misuse(d);
  timestamps(d);
  fences(d);
  refusals(d);
  d.flush();
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::printf("rhi_metal_device_gpu: %s, %.1f ms of GPU work, %llu ticks a second\n", d.adapterName().c_str(), ms,
              static_cast<unsigned long long>(d.caps().timestampFrequency));
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
