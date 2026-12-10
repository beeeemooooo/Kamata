// Graphics pipelines, passes and draws on the platform's backend (K13 phase 2, slice B2), through rhi/gpu.h only: vertex input, indexed and instanced draws, blending, depth,
// stencil, culling, several colour targets, viewport and scissor, the state a pass leaves for the next, a dispatch between two passes, a pass with depth alone, the depth bias, and a
// pixel shader that reads the heap. Each case draws into a small target and reads it back, comparing with values computed from the geometry (no stored images). The shaders are
// shaders/graphics_test.hlsl. Exits 77 (a skip) when no device can be made, or when this build baked no DXIL or has no shader converter (kUnsupportedAdapter).
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "g_gfx_cs_depth.h"
#include "g_gfx_cs_fill.h"
#include "g_gfx_cs_pack.h"
#include "g_gfx_ps_color.h"
#include "g_gfx_ps_const.h"
#include "g_gfx_ps_depth_only.h"
#include "g_gfx_ps_heap.h"
#include "g_gfx_ps_instance.h"
#include "g_gfx_ps_mrt.h"
#include "g_gfx_ps_read.h"
#include "g_gfx_ps_texel.h"
#include "g_gfx_vs_color.h"
#include "g_gfx_vs_instance.h"
#include "g_gfx_vs_vertex_id.h"
#include "rhi/gpu.h"
#include "rhi/metal/metal_test_hooks.h"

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

// b0: the heap base, a mode, two floats and a colour (8 words); t0: a root SRV of the pixel shader's.
constexpr Layout kGfx = makeLayout("graphics_test", true, {constantsParam(0, 8, StageAll), bufferParam(0, StagePixel)});
constexpr Layout kCs = makeLayout("graphics_test_cs", false, {constantsParam(0, 8, StageCompute)});

constexpr uint32_t kSize = 16; // the targets are 16 x 16 unless a case says otherwise

struct Vertex {
  float x, y, z;
  uint8_t c[4];
};
static_assert(sizeof(Vertex) == 16);

const VertexAttr kColorAttrs[] = {{"POSITION", 0, VertexFormat::Float3, 0, 0}, {"COLOR", 0, VertexFormat::Unorm8x4, 0, 12}};

#define SHADER(stage, blob) ShaderRef{#blob, ShaderStage::stage, blob, sizeof blob}

template <class F>
bool refusesWith(long code, F call) {
  try {
    call();
  } catch (const Error& e) {
    return e.code == code;
  }
  return false;
}

std::shared_ptr<Buffer> upload(Device& d, const void* data, uint64_t bytes, uint32_t stride = 0) {
  BufferDesc b;
  b.bytes = bytes, b.mem = Memory::Upload, b.stride = stride;
  return d.createBuffer(b, data, bytes);
}
std::shared_ptr<Buffer> storage(Device& d, uint64_t bytes, uint32_t stride) {
  BufferDesc b;
  b.bytes = bytes, b.stride = stride, b.usage = UseShaderWrite;
  return d.createBuffer(b);
}
std::shared_ptr<Buffer> readbackBuffer(Device& d, uint64_t bytes) {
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

std::shared_ptr<Texture> target(Device& d, Format fmt, uint32_t w = kSize, uint32_t h = kSize, uint32_t extra = 0) {
  TextureDesc t;
  t.fmt = fmt, t.w = w, t.h = h, t.usage = UseRenderTarget | extra;
  return d.createTexture(t);
}
std::shared_ptr<Texture> depthTarget(Device& d, Format fmt, uint32_t w = kSize, uint32_t h = kSize) {
  TextureDesc t;
  t.fmt = fmt, t.w = w, t.h = h, t.usage = UseDepthStencil;
  return d.createTexture(t);
}

// A texture's mip 0 as tight rows of texels (the footprint's padding dropped).
std::vector<uint8_t> readTexture(Device& d, Texture* t) {
  const TextureDesc& td = t->desc();
  const SubresourceLayout at = d.copyLayout(td.fmt, td.w, td.h, 0);
  auto back = readbackBuffer(d, at.bytes);
  run(d, [&](CommandList& cl) {
    cl.use(t, UseCopySrc);
    cl.copyTextureToBuffer(back.get(), at, t, 0);
  });
  const uint32_t texel = formatInfo(td.fmt).blockBytes;
  std::vector<uint8_t> out(size_t(td.w) * td.h * texel);
  for (uint32_t y = 0; y < td.h; ++y) std::memcpy(out.data() + size_t(y) * td.w * texel, back->mapped() + at.offset + size_t(y) * at.rowPitch, size_t(td.w) * texel);
  return out;
}

struct Image {
  uint32_t w = 0, h = 0;
  std::vector<uint8_t> px; // RGBA8
  const uint8_t* at(uint32_t x, uint32_t y) const { return &px[(size_t(y) * w + x) * 4]; }
};
Image readImage(Device& d, Texture* t) {
  Image im;
  im.w = t->width(), im.h = t->height(), im.px = readTexture(d, t);
  return im;
}

bool near(const uint8_t* got, int r, int g, int b, int a, int tol = 1) {
  return std::abs(got[0] - r) <= tol && std::abs(got[1] - g) <= tol && std::abs(got[2] - b) <= tol && std::abs(got[3] - a) <= tol;
}

// A triangle in clip space (x, y in -1..1, y up) and where the centre of pixel (px, py) of a w x h target lies against it: 1 inside, -1 outside, 0 within `margin` pixels of an edge
// (which a rasteriser's rules decide: such pixels are not checked).
struct P2 {
  float x, y;
};
int cover(const P2 tri[3], uint32_t px, uint32_t py, uint32_t w, uint32_t h, float margin = 0.75f) {
  P2 v[3];
  for (int i = 0; i < 3; ++i) v[i] = {(tri[i].x * 0.5f + 0.5f) * float(w), (0.5f - tri[i].y * 0.5f) * float(h)};
  const float cx = float(px) + 0.5f, cy = float(py) + 0.5f;
  float sign = 0.0f, nearest = 1e9f;
  bool allIn = true, allOut = true;
  float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
  sign = area < 0 ? -1.0f : 1.0f;
  for (int i = 0; i < 3; ++i) {
    const P2 a = v[i], b = v[(i + 1) % 3];
    const float len = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
    const float e = sign * ((b.x - a.x) * (cy - a.y) - (b.y - a.y) * (cx - a.x)) / len; // distance, positive inside
    nearest = std::min(nearest, std::fabs(e));
    allIn = allIn && e > 0, allOut = allOut && e < 0;
  }
  if (nearest < margin) return 0;
  return allIn ? 1 : -1;
}

// The pixels of `im` inside (outside) the triangle must all be `inside` (`outside`) within one step of 8 bits. Returns how many pixels were decided.
constexpr int kAny = -1000; // an Expect whose red is kAny is not checked
struct Expect {
  int r, g, b, a;
};
int checkTriangle(const Image& im, const P2 tri[3], Expect inside, Expect outside, int tol = 1) {
  int decided = 0;
  bool ok = true;
  for (uint32_t y = 0; y < im.h; ++y)
    for (uint32_t x = 0; x < im.w; ++x) {
      const int c = cover(tri, x, y, im.w, im.h);
      if (c == 0) continue;
      ++decided;
      const Expect& e = c > 0 ? inside : outside;
      if (e.r == kAny) continue;
      if (!near(im.at(x, y), e.r, e.g, e.b, e.a, tol)) {
        if (ok) std::printf("  pixel (%u, %u) is %d %d %d %d, wanted %d %d %d %d (%s the triangle)\n", x, y, im.at(x, y)[0], im.at(x, y)[1], im.at(x, y)[2], im.at(x, y)[3], e.r, e.g, e.b, e.a, c > 0 ? "inside" : "outside");
        ok = false;
      }
    }
  CHECK(ok);
  return decided;
}

GraphicsDesc colorDesc() {
  GraphicsDesc g;
  g.layout = &kGfx;
  g.vs = SHADER(Vertex, g_gfx_vs_color);
  g.ps = SHADER(Pixel, g_gfx_ps_color);
  g.attrs = kColorAttrs;
  g.attrCount = 2;
  g.depthFormat = Format::Unknown;
  g.depthStencil.depthTest = false;
  return g;
}

PassDesc clearPass(Texture* t, float r, float g, float b, float a) {
  PassDesc p;
  p.colors[0].texture = t, p.colors[0].load = PassDesc::Clear;
  p.colors[0].clear[0] = r, p.colors[0].clear[1] = g, p.colors[0].clear[2] = b, p.colors[0].clear[3] = a;
  return p;
}

void bindVertices(CommandList& cl, Buffer* vb, uint32_t vertices) {
  const VertexBinding vbind{vb, 0, vertices * uint32_t(sizeof(Vertex)), uint32_t(sizeof(Vertex))};
  cl.setVertexBuffers(0, &vbind, 1);
}

// ---- a triangle with a vertex colour ---------------------------------------------------------------------------------------------------------------------------------

void triangle(Device& d) {
  const Vertex v[3] = {{-0.75f, -0.75f, 0.5f, {255, 0, 0, 255}}, {0.0f, 0.75f, 0.5f, {0, 255, 0, 255}}, {0.75f, -0.5f, 0.5f, {0, 0, 255, 255}}};
  const P2 tri[3] = {{v[0].x, v[0].y}, {v[1].x, v[1].y}, {v[2].x, v[2].y}};
  auto vb = upload(d, v, sizeof v, sizeof(Vertex));
  auto pipe = d.graphicsPipeline(colorDesc());
  CHECK(pipe->graphics() && pipe->layout().paramCount == 2);
  auto rt = target(d, Format::RGBA8Unorm);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0.2f, 0.4f, 0.6f, 1.0f));
    bindVertices(cl, vb.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
  });
  const Image im = readImage(d, rt.get());
  if (std::getenv("KAMATA_DUMP")) for (uint32_t y = 0; y < im.h; ++y) { for (uint32_t x = 0; x < im.w; ++x) std::printf("%02x%02x%02x ", im.at(x, y)[0], im.at(x, y)[1], im.at(x, y)[2]); std::printf("\n"); }
  // Outside: the clear colour. Inside: the interpolated vertex colours, checked at the centroid (a third of each) and at the pixels nearest each corner (mostly that corner's).
  const int decided = checkTriangle(im, tri, Expect{kAny, 0, 0, 0}, Expect{51, 102, 153, 255}, 1);
  CHECK(decided > 150);
  // Every pixel inside is some mix of the three corners whose channels add to 255 (barycentric weights, alpha 255).
  bool mix = true;
  int insidePixels = 0;
  for (uint32_t y = 0; y < im.h; ++y)
    for (uint32_t x = 0; x < im.w; ++x)
      if (cover(tri, x, y, im.w, im.h) > 0) {
        const uint8_t* p = im.at(x, y);
        ++insidePixels;
        const bool good = std::abs(int(p[0]) + p[1] + p[2] - 255) <= 3 && p[3] == 255;
        if (!good && mix) std::printf("  pixel (%u, %u): %d %d %d %d\n", x, y, p[0], p[1], p[2], p[3]);
        mix = mix && good;
      }
  CHECK(mix && insidePixels > 20);
  // The centroid pixel (the centre of the triangle) is a third of each corner.
  const float cx = (tri[0].x + tri[1].x + tri[2].x) / 3.0f, cy = (tri[0].y + tri[1].y + tri[2].y) / 3.0f;
  const uint32_t px = uint32_t((cx * 0.5f + 0.5f) * kSize), py = uint32_t((0.5f - cy * 0.5f) * kSize);
  CHECK(near(im.at(px, py), 85, 85, 85, 255, 14));
}

// ---- the two kinds of binding, and a dispatch between two passes ----------------------------------------------------------------------------------------------------------

// Graphics and compute each keep their own current layout and constants (gpu.h): constants set for the graphics layout survive a compute layout's binding and its own constants, and
// a dispatch between two passes reads what the first pass drew. The compute set also names the target, which the second pass draws into while the set is live.
void bothKinds(Device& d) {
  GraphicsDesc g = colorDesc();
  g.ps = SHADER(Pixel, g_gfx_ps_const);
  auto gfx = d.graphicsPipeline(g);
  auto cs = d.computePipeline(kCs, SHADER(Compute, g_gfx_cs_pack));
  auto rt = target(d, Format::RGBA8Unorm, 8, 8);
  auto out = storage(d, 64 * 4, 4);
  auto back = readbackBuffer(d, 64 * 4);
  auto pad = d.createDescriptorSet(3); // so that the set under test does not start at entry 0
  auto set = d.createDescriptorSet(2);
  set->set(0, rt.get());
  set->setBuffer(1, out.get(), 64, 4, true);
  const Vertex big[3] = {{-1, -1, 0.5f, {}}, {3, -1, 0.5f, {}}, {-1, 3, 0.5f, {}}};         // covers the target
  const Vertex left[3] = {{-1, -1, 0.5f, {}}, {0.0f, -1, 0.5f, {}}, {-1, 1.0f, 0.5f, {}}}; // the lower left half of the left half
  auto vbBig = upload(d, big, sizeof big, sizeof(Vertex)), vbLeft = upload(d, left, sizeof left, sizeof(Vertex));
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(gfx.get());
    const uint32_t words[8] = {100, 0, 0, 0, 0, 0, 0, 0};
    const float color[4] = {0.2f, 0.4f, 0.0f, 0.0f};
    cl.setConstants(0, words, 1, 0);
    cl.setConstants(0, color, 4, 4);
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 0));
    bindVertices(cl, vbBig.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
    // The compute kind: its own layout and its own constants (the base of the set), between the two passes.
    cl.use(rt.get(), UseShaderRead);
    cl.bindLayout(kCs);
    cl.setPipeline(cs.get());
    const uint32_t base = set->baseIndex();
    cl.setConstants(0, &base, 1, 0);
    cl.dispatch(1, 1, 1);
    // The graphics kind again: setPipeline binds the same layout, which keeps its constants (the colour, and the base 100 until this next write).
    cl.setPipeline(gfx.get());
    const uint32_t blue = 200;
    cl.setConstants(0, &blue, 1, 0);
    cl.use(rt.get(), UseRenderTarget);
    PassDesc keep;
    keep.colors[0].texture = rt.get();
    cl.beginPass(keep);
    bindVertices(cl, vbLeft.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
    cl.copyBuffer(back.get(), 0, out.get(), 0, 64 * 4);
  });
  // The dispatch read the first pass's pixels: red 51 (0.2), green 102 (0.4), blue 100, alpha 255, all 64.
  const uint32_t* o = reinterpret_cast<const uint32_t*>(back->mapped());
  bool ok = true;
  for (uint32_t i = 0; i < 64; ++i) ok = ok && o[i] == (51u | 102u << 8 | 100u << 16 | 255u << 24);
  CHECK(ok);
  if (!ok) std::printf("  dispatch read %08x for 51 102 100 255\n", o[0]);
  // The second pass kept the first one's pixels outside its triangle and drew blue 200 inside it, with the colour set before the compute layout was bound.
  const Image im = readImage(d, rt.get());
  const P2 tri[3] = {{-1, -1}, {0.0f, -1}, {-1, 1.0f}};
  CHECK(checkTriangle(im, tri, Expect{51, 102, 200, 255}, Expect{51, 102, 100, 255}) > 30);
}


// ---- helpers for the cases below -----------------------------------------------------------------------------------------------------------------------------

std::array<Vertex, 3> bigTriangle(float z, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return {Vertex{-1, -1, z, {r, g, b, a}}, Vertex{3, -1, z, {r, g, b, a}}, Vertex{-1, 3, z, {r, g, b, a}}}; // covers the whole target
}

// One pass over `rt` that clears it, draws `vb`'s three vertices with `pipe`, and ends.
void drawOnce(CommandList& cl, Pipeline* pipe, Texture* rt, Buffer* vb, float r, float g, float b, float a) {
  cl.bindLayout(kGfx);
  cl.setPipeline(pipe);
  cl.use(rt, UseRenderTarget);
  cl.beginPass(clearPass(rt, r, g, b, a));
  bindVertices(cl, vb, 3);
  cl.draw(3, 0);
  cl.endPass();
}

// The depth texture (8 x 8) as floats, read by a dispatch of the heap's depth view.
std::vector<float> readDepth(Device& d, Texture* depth) {
  auto cs = d.computePipeline(kCs, SHADER(Compute, g_gfx_cs_depth));
  auto set = d.createDescriptorSet(2);
  auto out = storage(d, 64 * 4, 4);
  auto back = readbackBuffer(d, 64 * 4);
  set->set(0, depth);
  set->setBuffer(1, out.get(), 64, 4, true);
  run(d, [&](CommandList& cl) {
    cl.use(depth, UseShaderRead);
    cl.bindLayout(kCs);
    cl.setPipeline(cs.get());
    const uint32_t base = set->baseIndex();
    cl.setConstants(0, &base, 1, 0);
    cl.dispatch(1, 1, 1);
    cl.copyBuffer(back.get(), 0, out.get(), 0, 64 * 4);
  });
  std::vector<float> v(64);
  std::memcpy(v.data(), back->mapped(), 64 * 4);
  return v;
}

// ---- indexed draws ---------------------------------------------------------------------------------------------------------------------------------------------

// firstIndex, baseVertex, and the offsets of the vertex and index buffers: vertices 0 to 2 are a decoy (red, elsewhere), 3 to 5 the triangle (green); the first three indices
// are degenerate, the next three 0, 1, 2.
void indexed(Device& d) {
  const Vertex pad[2] = {};
  Vertex v[8] = {};
  const P2 tri[3] = {{-0.75f, -0.75f}, {0.0f, 0.75f}, {0.75f, -0.5f}};
  for (int i = 0; i < 3; ++i) v[i] = Vertex{0.9f - 0.3f * float(i), -0.9f, 0.5f, {255, 0, 0, 255}};
  v[3] = Vertex{tri[0].x, tri[0].y, 0.5f, {0, 255, 0, 255}}, v[4] = Vertex{tri[1].x, tri[1].y, 0.5f, {0, 255, 0, 255}}, v[5] = Vertex{tri[2].x, tri[2].y, 0.5f, {0, 255, 0, 255}};
  std::vector<uint8_t> vbytes(sizeof pad + sizeof v);
  std::memcpy(vbytes.data() + sizeof pad, v, sizeof v);
  const uint32_t indices[1 + 6] = {0xDEADBEEFu, 0, 0, 0, 0, 1, 2}; // the first word is before the index buffer's offset
  auto vb = upload(d, vbytes.data(), vbytes.size(), sizeof(Vertex));
  auto ib = upload(d, indices, sizeof indices);
  auto pipe = d.graphicsPipeline(colorDesc());
  auto rt = target(d, Format::RGBA8Unorm);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    const VertexBinding vbind{vb.get(), sizeof pad, sizeof v, sizeof(Vertex)};
    cl.setVertexBuffers(0, &vbind, 1);
    cl.setIndexBuffer(ib.get(), 4, 6 * 4);
    cl.drawIndexed(3, 3, 3);
    cl.endPass();
  });
  const Image im = readImage(d, rt.get());
  CHECK(checkTriangle(im, tri, Expect{0, 255, 0, 255}, Expect{0, 0, 0, 255}) > 150);
  // A draw without indices from vertex 3 (firstVertex) fetches the same triangle.
  auto rt2 = target(d, Format::RGBA8Unorm);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(rt2.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt2.get(), 0, 0, 0, 1));
    const VertexBinding vbind{vb.get(), sizeof pad, sizeof v, sizeof(Vertex)};
    cl.setVertexBuffers(0, &vbind, 1);
    cl.draw(3, 3);
    cl.endPass();
  });
  CHECK(checkTriangle(readImage(d, rt2.get()), tri, Expect{0, 255, 0, 255}, Expect{0, 0, 0, 255}) > 150);
}

// ---- instancing ------------------------------------------------------------------------------------------------------------------------------------------------

// A per-instance attribute from its own buffer (advancing from firstInstance) and SV_InstanceID (from 0, gpu.h: it does not include firstInstance), over 3 and then 2 instances.
void instancing(Device& d) {
  constexpr uint32_t kW = 64;
  const float pos[3][3] = {{-0.15f, -0.15f, 0.5f}, {0.15f, -0.15f, 0.5f}, {0.0f, 0.15f, 0.5f}};
  float offsets[5][2];
  for (int k = 0; k < 5; ++k) offsets[k][0] = -0.6f + 0.3f * float(k), offsets[k][1] = 0.0f;
  auto vb = upload(d, pos, sizeof pos, 12);
  auto ob = upload(d, offsets, sizeof offsets, 8);
  GraphicsDesc g = colorDesc();
  g.vs = SHADER(Vertex, g_gfx_vs_instance);
  g.ps = SHADER(Pixel, g_gfx_ps_instance);
  static const VertexAttr attrs[] = {{"POSITION", 0, VertexFormat::Float3, 0, 0}, {"TEXCOORD", 1, VertexFormat::Float2, 1, 0, true}};
  g.attrs = attrs, g.attrCount = 2;
  auto pipe = d.graphicsPipeline(g);
  auto rt = target(d, Format::RGBA8Unorm, kW, kW);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    const VertexBinding vbinds[2] = {{vb.get(), 0, sizeof pos, 12}, {ob.get(), 0, sizeof offsets, 8}};
    cl.setVertexBuffers(0, vbinds, 2);
    cl.draw(3, 0, 3, 2);  // instances read offsets 2, 3, 4 and SV_InstanceID is 0, 1, 2
    cl.draw(3, 0, 2, 0);  // offsets 0 and 1, ids 0 and 1
    cl.endPass();
  });
  const Image im = readImage(d, rt.get());
  // The instance at column x (NDC) has red (SV_InstanceID + 1) / 4, checked at the pixel of its centre.
  auto centre = [&](float ndcX) { return im.at(uint32_t((ndcX * 0.5f + 0.5f) * float(kW)), kW / 2 - 1); };
  CHECK(near(centre(0.0f), 64, 0, 0, 255, 2));  // draw 1, instance 0 (offset 2)
  CHECK(near(centre(0.3f), 128, 0, 0, 255, 2)); // instance 1 (offset 3)
  CHECK(near(centre(0.6f), 191, 0, 0, 255, 2)); // instance 2 (offset 4)
  CHECK(near(centre(-0.6f), 64, 0, 0, 255, 2)); // draw 2, instance 0 (offset 0)
  CHECK(near(centre(-0.3f), 128, 0, 0, 255, 2)); // instance 1 (offset 1)
  CHECK(near(centre(0.9f), 0, 0, 0, 255, 0));    // nothing at offset 5
}

// SV_VertexID, as Direct3D 12 defines it: it does not include StartVertexLocation or BaseVertexLocation (DXC's -fvk-support-nonzero-base-vertex exists to make Vulkan's VertexIndex
// match that: "SV_VertexID = gl_VertexIndex - gl_BaseVertex"; SV_InstanceID and firstInstance are the same, see gpu.h). So a draw from vertex 3 counts 0, 1, 2, and an indexed draw
// counts the index values it reads, whatever the base vertex. The shader has no vertex buffer and takes six corners from the id (red = the id / 8: ids 0 to 2 are the left triangle,
// 3 to 5 the right one). Metal Shader Converter gets there by subtracting Metal's [[base_vertex]] from [[vertex_id]] (the converted vertex function takes air.base_vertex), not
// from anything the draw parameters carry: three values of the start vertex in IRRuntimeDrawParams (3, 0 and 100) drew the same image. So the draws are the converter's own.
void vertexId(Device& d) {
  GraphicsDesc g = colorDesc();
  g.vs = SHADER(Vertex, g_gfx_vs_vertex_id);
  g.attrs = nullptr, g.attrCount = 0;
  auto pipe = d.graphicsPipeline(g);
  const uint32_t idx0[3] = {0, 1, 2}, idx3[3] = {3, 4, 5};
  auto ib0 = upload(d, idx0, sizeof idx0);
  auto ib3 = upload(d, idx3, sizeof idx3);
  const P2 left[3] = {{-0.9f, -0.9f}, {-0.1f, -0.9f}, {-0.5f, 0.9f}};
  const P2 right[3] = {{0.1f, -0.9f}, {0.9f, -0.9f}, {0.5f, 0.9f}};
  for (int mode = 0; mode < 4; ++mode) {
    auto rt = target(d, Format::RGBA8Unorm);
    run(d, [&](CommandList& cl) {
      cl.bindLayout(kGfx);
      cl.setPipeline(pipe.get());
      cl.use(rt.get(), UseRenderTarget);
      cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
      if (mode == 0) cl.draw(3, 0);
      if (mode == 1) cl.draw(3, 3);  // from vertex 3: the ids still count 0, 1, 2
      if (mode >= 2) {
        cl.setIndexBuffer((mode == 2 ? ib0 : ib3).get(), 0, sizeof idx0);
        cl.drawIndexed(3, 0, 3);  // base vertex 3: the ids are the index values, 0, 1, 2 or 3, 4, 5
      }
      cl.endPass();
    });
    const Image im = readImage(d, rt.get());
    const P2* drawn = mode == 3 ? right : left;
    const P2* other = mode == 3 ? left : right;
    const int decided = checkTriangle(im, drawn, Expect{kAny, 0, 0, 0}, Expect{0, 0, 0, 255});
    CHECK(decided > 100);
    bool inside = true, outside = true;
    const int lo = mode == 3 ? 88 : 0, hi = mode == 3 ? 165 : 70;  // red: ids 0 to 2 give 0 to 64, ids 3 to 5 give 96 to 159
    for (uint32_t y = 0; y < im.h; ++y)
      for (uint32_t x = 0; x < im.w; ++x) {
        if (cover(drawn, x, y, im.w, im.h) > 0) inside = inside && im.at(x, y)[0] >= lo && im.at(x, y)[0] <= hi && im.at(x, y)[1] == 0;
        if (cover(other, x, y, im.w, im.h) > 0) outside = outside && im.at(x, y)[0] == 0;
      }
    CHECK(inside);
    CHECK(outside);
  }
}

// ---- blending --------------------------------------------------------------------------------------------------------------------------------------------------

struct Rgba {
  double r, g, b, a;
};
int to8(double v) { return int(std::lround(std::clamp(v, 0.0, 1.0) * 255.0)); }

// One big triangle of colour `src` (bytes) over a target cleared to `dst`, blended as `b`; the result is checked against `want` (in 0..1) within two steps.
void blendCase(Device& d, const char* name, const BlendDesc& b, float factor, Rgba want) {
  const uint8_t src[4] = {255, 128, 0, 128};
  const std::array<Vertex, 3> v = bigTriangle(0.5f, src[0], src[1], src[2], src[3]);
  auto vb = upload(d, v.data(), sizeof v, sizeof(Vertex));
  GraphicsDesc g = colorDesc();
  g.blend[0] = b;
  auto pipe = d.graphicsPipeline(g);
  auto rt = target(d, Format::RGBA8Unorm);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0.2f, 0.4f, 0.6f, 0.8f));
    cl.setBlendFactor(factor);
    bindVertices(cl, vb.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
  });
  const Image im = readImage(d, rt.get());
  bool ok = true;
  for (uint32_t y = 0; y < im.h && ok; ++y)
    for (uint32_t x = 0; x < im.w && ok; ++x) ok = near(im.at(x, y), to8(want.r), to8(want.g), to8(want.b), to8(want.a), 2);
  CHECK(ok);
  if (!ok) std::printf("  blend '%s': pixel (0, 0) is %d %d %d %d, wanted %d %d %d %d\n", name, im.at(0, 0)[0], im.at(0, 0)[1], im.at(0, 0)[2], im.at(0, 0)[3], to8(want.r), to8(want.g), to8(want.b), to8(want.a));
}

void blending(Device& d) {
  const double sr = 1.0, sg = 128.0 / 255.0, sb = 0.0, sa = 128.0 / 255.0; // the source, as 0..1
  const double dr = 0.2, dg = 0.4, db = 0.6, da = 0.8;                     // what the target was cleared to
  BlendDesc alpha;
  alpha.enable = true, alpha.src = BlendFactor::SrcAlpha, alpha.dst = BlendFactor::InvSrcAlpha, alpha.srcAlpha = BlendFactor::One, alpha.dstAlpha = BlendFactor::InvSrcAlpha;
  blendCase(d, "alpha", alpha, 0, {sr * sa + dr * (1 - sa), sg * sa + dg * (1 - sa), sb * sa + db * (1 - sa), sa + da * (1 - sa)});
  BlendDesc add;
  add.enable = true, add.src = BlendFactor::One, add.dst = BlendFactor::One, add.srcAlpha = BlendFactor::One, add.dstAlpha = BlendFactor::One;
  blendCase(d, "additive", add, 0, {sr + dr, sg + dg, sb + db, sa + da});
  BlendDesc constant;
  constant.enable = true, constant.src = BlendFactor::Constant, constant.dst = BlendFactor::InvConstant, constant.srcAlpha = BlendFactor::Constant, constant.dstAlpha = BlendFactor::InvConstant;
  blendCase(d, "constant 0.25", constant, 0.25f, {0.25 * sr + 0.75 * dr, 0.25 * sg + 0.75 * dg, 0.25 * sb + 0.75 * db, 0.25 * sa + 0.75 * da});
  BlendDesc sub = add;
  sub.op = sub.opAlpha = BlendOp::Subtract;  // source - destination
  blendCase(d, "subtract", sub, 0, {sr - dr, sg - dg, sb - db, sa - da});
  BlendDesc rev = add;
  rev.op = rev.opAlpha = BlendOp::RevSubtract;  // destination - source
  blendCase(d, "reverse subtract", rev, 0, {dr - sr, dg - sg, db - sb, da - sa});
  BlendDesc mask;  // no blending: the colour goes through under the write mask (bit 0 is red): red and alpha only
  mask.writeMask = 1 | 8;
  blendCase(d, "write mask red+alpha", mask, 0, {sr, dg, db, sa});
  BlendDesc maskBlue;
  maskBlue.writeMask = 4;
  blendCase(d, "write mask blue", maskBlue, 0, {dr, dg, sb, da});
}

// ---- depth -----------------------------------------------------------------------------------------------------------------------------------------------------

// Reversed-Z: a pass cleared to 0 and a Greater test with depth writes keeps the nearest (greatest) of three planes whatever their order; a pipeline that does not write depth draws
// in front of it and leaves the depth alone.
void depthTest(Device& d) {
  auto v1 = bigTriangle(0.3f, 255, 0, 0, 255), v2 = bigTriangle(0.6f, 0, 255, 0, 255), v3 = bigTriangle(0.45f, 0, 0, 255, 255), v4 = bigTriangle(0.9f, 255, 255, 255, 255);
  auto b1 = upload(d, v1.data(), sizeof v1, 16), b2 = upload(d, v2.data(), sizeof v2, 16), b3 = upload(d, v3.data(), sizeof v3, 16), b4 = upload(d, v4.data(), sizeof v4, 16);
  GraphicsDesc g = colorDesc();
  g.depthFormat = Format::D32F;
  g.depthStencil.depthTest = true, g.depthStencil.depthWrite = true, g.depthStencil.depthFunc = Compare::Greater;
  auto write = d.graphicsPipeline(g);
  g.depthStencil.depthWrite = false;
  auto noWrite = d.graphicsPipeline(g);
  auto rt = target(d, Format::RGBA8Unorm, 8, 8);
  auto depth = depthTarget(d, Format::D32F, 8, 8);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.use(rt.get(), UseRenderTarget);
    cl.use(depth.get(), UseDepthStencil);
    PassDesc p = clearPass(rt.get(), 0, 0, 0, 1);
    p.depth = depth.get(), p.depthLoad = PassDesc::Clear, p.clearDepth = 0.0f;
    cl.beginPass(p);
    cl.setPipeline(write.get());
    bindVertices(cl, b1.get(), 3), cl.draw(3, 0);
    bindVertices(cl, b2.get(), 3), cl.draw(3, 0);
    bindVertices(cl, b3.get(), 3), cl.draw(3, 0);
    cl.endPass();
  });
  Image im = readImage(d, rt.get());
  bool ok = true;
  for (uint32_t y = 0; y < 8; ++y)
    for (uint32_t x = 0; x < 8; ++x) ok = ok && near(im.at(x, y), 0, 255, 0, 255);
  CHECK(ok); // the 0.6 plane wins, drawn second, and the 0.45 plane drawn after it fails
  std::vector<float> dp = readDepth(d, depth.get());
  ok = true;
  for (float z : dp) ok = ok && std::fabs(z - 0.6f) < 1e-6f;
  CHECK(ok);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(noWrite.get());
    PassDesc keep;
    keep.colors[0].texture = rt.get(), keep.depth = depth.get(); // Keep, Keep
    cl.use(rt.get(), UseRenderTarget);
    cl.use(depth.get(), UseDepthStencil);
    cl.beginPass(keep);
    bindVertices(cl, b4.get(), 3), cl.draw(3, 0);
    cl.endPass();
  });
  im = readImage(d, rt.get());
  ok = true;
  for (uint32_t y = 0; y < 8; ++y)
    for (uint32_t x = 0; x < 8; ++x) ok = ok && near(im.at(x, y), 255, 255, 255, 255);
  CHECK(ok); // 0.9 is in front of 0.6
  dp = readDepth(d, depth.get());
  ok = true;
  for (float z : dp) ok = ok && std::fabs(z - 0.6f) < 1e-6f;
  CHECK(ok); // and the depth stayed 0.6: no write
}

// ---- stencil ---------------------------------------------------------------------------------------------------------------------------------------------------

void stencilTest(Device& d) {
  const P2 tri[3] = {{-0.75f, -0.75f}, {0.0f, 0.75f}, {0.75f, -0.5f}};
  const Vertex region[3] = {{tri[0].x, tri[0].y, 0.5f, {}}, {tri[1].x, tri[1].y, 0.5f, {}}, {tri[2].x, tri[2].y, 0.5f, {}}};
  auto regionBuf = upload(d, region, sizeof region, 16);
  auto greenBuf = upload(d, bigTriangle(0.5f, 0, 255, 0, 255).data(), sizeof(Vertex) * 3, 16);
  auto magentaBuf = upload(d, bigTriangle(0.5f, 255, 0, 255, 255).data(), sizeof(Vertex) * 3, 16);
  auto redBuf = upload(d, bigTriangle(0.5f, 255, 0, 0, 255).data(), sizeof(Vertex) * 3, 16);
  GraphicsDesc g = colorDesc();
  g.depthFormat = Format::D32S8;
  g.depthStencil.depthTest = false;
  g.depthStencil.stencil = true;
  g.depthStencil.stencilFunc = Compare::Always, g.depthStencil.stencilPass = StencilOp::Replace;
  g.depthStencil.stencilWriteMask = 0xFF, g.depthStencil.stencilReadMask = 0xFF;
  g.blend[0].writeMask = 0; // the first draw only writes the stencil
  auto writeRef = d.graphicsPipeline(g);
  g.blend[0].writeMask = 0xF;
  g.depthStencil.stencilFunc = Compare::Equal, g.depthStencil.stencilPass = StencilOp::Keep, g.depthStencil.stencilWriteMask = 0;
  auto equalFull = d.graphicsPipeline(g);
  g.depthStencil.stencilReadMask = 0x0F;
  auto equalLow = d.graphicsPipeline(g);
  auto rt = target(d, Format::RGBA8Unorm);
  auto ds = depthTarget(d, Format::D32S8);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.use(rt.get(), UseRenderTarget);
    cl.use(ds.get(), UseDepthStencil);
    PassDesc p = clearPass(rt.get(), 0, 0, 0, 1);
    p.depth = ds.get(), p.depthLoad = PassDesc::Clear, p.clearDepth = 0.0f, p.clearStencil = 0;
    cl.beginPass(p);
    cl.setPipeline(writeRef.get());
    cl.setStencilRef(7);
    bindVertices(cl, regionBuf.get(), 3), cl.draw(3, 0);  // the stencil is 7 inside the triangle
    cl.setPipeline(equalFull.get());
    bindVertices(cl, redBuf.get(), 3);
    cl.setStencilRef(3), cl.draw(3, 0);  // Equal 3: nowhere
    bindVertices(cl, greenBuf.get(), 3);
    cl.setStencilRef(7), cl.draw(3, 0);  // Equal 7: inside the triangle
    cl.setPipeline(equalLow.get());
    bindVertices(cl, magentaBuf.get(), 3);
    cl.setStencilRef(0x17), cl.draw(3, 0);  // (0x17 & 0x0F) == (7 & 0x0F): inside the triangle again
    cl.endPass();
  });
  const Image im = readImage(d, rt.get());
  CHECK(checkTriangle(im, tri, Expect{255, 0, 255, 255}, Expect{0, 0, 0, 255}) > 150);
}

// ---- culling ---------------------------------------------------------------------------------------------------------------------------------------------------

void culling(Device& d) {
  // Clockwise as seen (y up): bottom left, top, bottom right. Direct3D 12 calls that front-facing unless FrontCounterClockwise.
  const Vertex cw[3] = {{-0.8f, -0.8f, 0.5f, {255, 255, 255, 255}}, {0.0f, 0.8f, 0.5f, {255, 255, 255, 255}}, {0.8f, -0.8f, 0.5f, {255, 255, 255, 255}}};
  const Vertex ccw[3] = {cw[0], cw[2], cw[1]};
  auto cwBuf = upload(d, cw, sizeof cw, 16), ccwBuf = upload(d, ccw, sizeof ccw, 16);
  struct Row {
    CullMode cull;
    bool frontCcw;
    bool cwDrawn, ccwDrawn;
  };
  const Row rows[] = {{CullMode::None, false, true, true},   {CullMode::Back, false, true, false}, {CullMode::Back, true, false, true},
                      {CullMode::Front, false, false, true}, {CullMode::Front, true, true, false}};
  for (const Row& row : rows) {
    GraphicsDesc g = colorDesc();
    g.raster.cull = row.cull, g.raster.frontCounterClockwise = row.frontCcw;
    auto pipe = d.graphicsPipeline(g);
    for (int winding = 0; winding < 2; ++winding) {
      auto rt = target(d, Format::RGBA8Unorm);
      run(d, [&](CommandList& cl) { drawOnce(cl, pipe.get(), rt.get(), winding ? ccwBuf.get() : cwBuf.get(), 0, 0, 0, 1); });
      const Image im = readImage(d, rt.get());
      const bool drawn = im.at(8, 8)[0] == 255;
      const bool want = winding ? row.ccwDrawn : row.cwDrawn;
      CHECK(drawn == want);
      if (drawn != want) std::printf("  cull %d frontCcw %d, %s triangle: %s, wanted %s\n", int(row.cull), int(row.frontCcw), winding ? "counter-clockwise" : "clockwise", drawn ? "drawn" : "culled", want ? "drawn" : "culled");
    }
  }
}

// ---- several colour targets --------------------------------------------------------------------------------------------------------------------------------------

void multipleTargets(Device& d) {
  auto vb = upload(d, bigTriangle(0.5f, 128, 64, 255, 255).data(), sizeof(Vertex) * 3, 16);
  GraphicsDesc g = colorDesc();
  g.ps = SHADER(Pixel, g_gfx_ps_mrt);
  g.colorFormats[0] = Format::RGBA8Unorm, g.colorFormats[1] = Format::R32F;
  auto pipe = d.graphicsPipeline(g);
  auto c0 = target(d, Format::RGBA8Unorm), c1 = target(d, Format::R32F);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(c0.get(), UseRenderTarget);
    cl.use(c1.get(), UseRenderTarget);
    PassDesc p = clearPass(c0.get(), 0, 0, 0, 0);
    p.colors[1].texture = c1.get(), p.colors[1].load = PassDesc::Clear;
    cl.beginPass(p);
    bindVertices(cl, vb.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
  });
  const Image im = readImage(d, c0.get());
  const std::vector<uint8_t> raw = readTexture(d, c1.get());
  bool ok = true;
  float f0 = 0;
  for (uint32_t i = 0; i < kSize * kSize; ++i) {
    float f;
    std::memcpy(&f, &raw[i * 4], 4);
    f0 = f;
    ok = ok && near(im.at(i % kSize, i / kSize), 128, 64, 255, 255) && std::fabs(f - (128.0f / 255.0f * 2.0f + 0.5f)) < 1e-4f;
  }
  CHECK(ok);
  if (!ok) std::printf("  mrt: target 1 holds %g, wanted %g\n", f0, 128.0f / 255.0f * 2.0f + 0.5f);
}

// ---- viewport and scissor ---------------------------------------------------------------------------------------------------------------------------------------

void viewportAndScissor(Device& d) {
  auto vb = upload(d, bigTriangle(0.5f, 255, 255, 255, 255).data(), sizeof(Vertex) * 3, 16);
  auto pipe = d.graphicsPipeline(colorDesc());
  auto rt = target(d, Format::RGBA8Unorm);
  auto count = [&](const Image& im, int x0, int y0, int x1, int y1) {  // white inside [x0, x1) x [y0, y1), black outside
    bool ok = true;
    for (int y = 0; y < int(im.h); ++y)
      for (int x = 0; x < int(im.w); ++x) {
        const bool inside = x >= x0 && x < x1 && y >= y0 && y < y1;
        ok = ok && near(im.at(uint32_t(x), uint32_t(y)), inside ? 255 : 0, inside ? 255 : 0, inside ? 255 : 0, 255);
      }
    return ok;
  };
  auto draw = [&](bool viewport, bool scissor, Rect sc) {
    run(d, [&](CommandList& cl) {
      cl.bindLayout(kGfx);
      cl.setPipeline(pipe.get());
      cl.use(rt.get(), UseRenderTarget);
      cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
      cl.setViewport(viewport ? Viewport{4, 4, 8, 8} : Viewport{0, 0, float(kSize), float(kSize)});
      cl.setScissor(scissor ? sc : Rect{0, 0, int32_t(kSize), int32_t(kSize)});
      bindVertices(cl, vb.get(), 3);
      cl.draw(3, 0);
      cl.endPass();
    });
    return readImage(d, rt.get());
  };
  CHECK(count(draw(true, false, {}), 4, 4, 12, 12));                     // a viewport of 8 x 8 at (4, 4)
  CHECK(count(draw(false, true, {2, 6, 10, 12}), 2, 6, 10, 12));         // a scissor
  CHECK(count(draw(true, true, {8, 0, 16, 8}), 8, 4, 12, 8));            // both: the intersection
  CHECK(count(draw(false, true, {-5, -5, 100, 100}), 0, 0, 16, 16));     // a scissor beyond the target covers it
  CHECK(count(draw(false, true, {20, 20, 30, 30}), 0, 0, 0, 0));         // a scissor outside it draws nothing
  // A scissor kept from a bigger pass is cut to the next one's size.
  auto big = target(d, Format::RGBA8Unorm, 32, 32);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(big.get(), UseRenderTarget);
    cl.beginPass(clearPass(big.get(), 0, 0, 0, 1));
    cl.setViewport(Viewport{0, 0, 32, 32});
    cl.setScissor(Rect{0, 0, 32, 32});
    cl.endPass();
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    bindVertices(cl, vb.get(), 3);  // the viewport and the scissor are the 32 x 32 pass's: gpu.h keeps them across passes
    cl.draw(3, 0);
    cl.endPass();
  });
  // The scissor is cut to the 16 x 16 pass; the viewport is what it was (32 x 32 over a 16 x 16 target), so the triangle fills the target either way.
  CHECK(count(readImage(d, rt.get()), 0, 0, 16, 16));
}

// ---- the state a pass leaves for the next ---------------------------------------------------------------------------------------------------------------------

std::shared_ptr<Buffer> vertexBuffer(Device& d, const Vertex (&v)[3]) { return upload(d, v, sizeof v, 16); }

//  1. Blend factor, viewport, scissor and vertex buffer: set in the first pass, and the second draws with none of them set again. Blend: Constant * source + destination.
void persistBlendViewport(Device& d) {
  const Vertex fill[3] = {{-1, -1, 0.5f, {200, 100, 0, 255}}, {3, -1, 0.5f, {200, 100, 0, 255}}, {-1, 3, 0.5f, {200, 100, 0, 255}}};
  auto fillBuf = vertexBuffer(d, fill);
  GraphicsDesc g = colorDesc();
  g.blend[0].enable = true, g.blend[0].src = BlendFactor::Constant, g.blend[0].dst = BlendFactor::One, g.blend[0].srcAlpha = BlendFactor::Zero, g.blend[0].dstAlpha = BlendFactor::One;
  auto pipe = d.graphicsPipeline(g);
  auto rt = target(d, Format::RGBA8Unorm);
  const VertexBinding vbind{fillBuf.get(), 0, 48, 16};
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    cl.setBlendFactor(0.5f);
    cl.setViewport(Viewport{0, 0, 8, 16});
    cl.setScissor(Rect{0, 0, 16, 8});
    cl.setVertexBuffers(0, &vbind, 1);
    cl.draw(3, 0);
    cl.endPass();
    PassDesc keep;
    keep.colors[0].texture = rt.get();
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(keep);
    cl.draw(3, 0);  // nothing set again
    cl.endPass();
  });
  const Image im = readImage(d, rt.get());
  bool ok = true;
  for (uint32_t y = 0; y < 16; ++y)
    for (uint32_t x = 0; x < 16; ++x) {
      const bool inside = x < 8 && y < 8;  // the viewport's left half, the scissor's top half
      ok = ok && (inside ? near(im.at(x, y), 200, 100, 0, 255, 2) : near(im.at(x, y), 0, 0, 0, 255));
    }
  CHECK(ok);
  if (!ok) std::printf("  persistence 1: pixel (0, 0) is %d %d %d %d, (12, 12) is %d %d %d %d\n", im.at(0, 0)[0], im.at(0, 0)[1], im.at(0, 0)[2], im.at(0, 0)[3], im.at(12, 12)[0], im.at(12, 12)[1], im.at(12, 12)[2], im.at(12, 12)[3]);
}

//  2. Cull: the pipeline culls the back face, the counter-clockwise triangle never draws, in the first pass or the second (which sets nothing).
void persistCull(Device& d) {
  const Vertex ccw[3] = {{-0.8f, -0.8f, 0.5f, {255, 255, 255, 255}}, {0.8f, -0.8f, 0.5f, {255, 255, 255, 255}}, {0.0f, 0.8f, 0.5f, {255, 255, 255, 255}}};
  auto ccwBuf = vertexBuffer(d, ccw);
  GraphicsDesc g = colorDesc();
  g.raster.cull = CullMode::Back;
  auto pipe = d.graphicsPipeline(g);
  auto rt = target(d, Format::RGBA8Unorm);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    bindVertices(cl, ccwBuf.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
    PassDesc keep;
    keep.colors[0].texture = rt.get();
    cl.beginPass(keep);
    cl.draw(3, 0);
    cl.endPass();
  });
  CHECK(readImage(d, rt.get()).at(8, 8)[0] == 0);
}

//  3. Stencil reference: written as 9 by one pipeline, then tested Equal by another in the same pass; the next pass draws with the reference and the pipeline it left.
void persistStencil(Device& d) {
  const P2 tri[3] = {{-0.75f, -0.75f}, {0.0f, 0.75f}, {0.75f, -0.5f}};
  const Vertex region[3] = {{tri[0].x, tri[0].y, 0.5f, {0, 255, 0, 255}}, {tri[1].x, tri[1].y, 0.5f, {0, 255, 0, 255}}, {tri[2].x, tri[2].y, 0.5f, {0, 255, 0, 255}}};
  auto regionBuf = vertexBuffer(d, region);
  auto greenBuf = upload(d, bigTriangle(0.5f, 0, 255, 0, 255).data(), sizeof(Vertex) * 3, 16);
  GraphicsDesc g = colorDesc();
  g.depthFormat = Format::D32S8;
  g.depthStencil.depthTest = false, g.depthStencil.stencil = true, g.depthStencil.stencilFunc = Compare::Always, g.depthStencil.stencilPass = StencilOp::Replace;
  g.depthStencil.stencilWriteMask = 0xFF;
  g.blend[0].writeMask = 0;
  auto writer = d.graphicsPipeline(g);
  g.blend[0].writeMask = 0xF;
  g.depthStencil.stencilFunc = Compare::Equal, g.depthStencil.stencilPass = StencilOp::Keep, g.depthStencil.stencilWriteMask = 0;
  auto tester = d.graphicsPipeline(g);
  auto rt = target(d, Format::RGBA8Unorm);
  auto ds = depthTarget(d, Format::D32S8);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.use(rt.get(), UseRenderTarget);
    cl.use(ds.get(), UseDepthStencil);
    PassDesc p = clearPass(rt.get(), 0, 0, 0, 1);
    p.depth = ds.get(), p.depthLoad = PassDesc::Clear;
    cl.beginPass(p);
    cl.setPipeline(writer.get());
    cl.setStencilRef(9);
    bindVertices(cl, regionBuf.get(), 3), cl.draw(3, 0);
    cl.setPipeline(tester.get());
    bindVertices(cl, greenBuf.get(), 3);
    cl.endPass();
    PassDesc keep;
    keep.colors[0].texture = rt.get(), keep.depth = ds.get();
    cl.beginPass(keep);
    cl.draw(3, 0);  // the reference is still 9 and the pipeline the Equal one
    cl.endPass();
  });
  CHECK(checkTriangle(readImage(d, rt.get()), tri, Expect{0, 255, 0, 255}, Expect{0, 0, 0, 255}) > 150);
}

//  4. Depth bias: a plane of depth 0.5 is written; the next pass draws the same plane with a pipeline whose Greater test passes only with the bias (set before the pass ended).
void persistDepthBias(Device& d) {
  const Vertex plane[3] = {{-1, -1, 0.5f, {0, 0, 255, 255}}, {3, -1, 0.5f, {0, 0, 255, 255}}, {-1, 3, 0.5f, {0, 0, 255, 255}}};
  const Vertex same[3] = {{-1, -1, 0.5f, {0, 255, 0, 255}}, {3, -1, 0.5f, {0, 255, 0, 255}}, {-1, 3, 0.5f, {0, 255, 0, 255}}};
  auto planeBuf = vertexBuffer(d, plane), sameBuf = vertexBuffer(d, same);
  GraphicsDesc g = colorDesc();
  g.depthFormat = Format::D32F;
  g.depthStencil.depthTest = true, g.depthStencil.depthWrite = true, g.depthStencil.depthFunc = Compare::Always;
  auto first = d.graphicsPipeline(g);
  g.depthStencil.depthFunc = Compare::Greater, g.depthStencil.depthWrite = false;
  g.raster.depthBias = 1000;
  auto biased = d.graphicsPipeline(g);
  g.raster.depthBias = 0;
  auto unbiased = d.graphicsPipeline(g);
  auto rt = target(d, Format::RGBA8Unorm, 8, 8);
  auto depth = depthTarget(d, Format::D32F, 8, 8);
  for (int withBias = 0; withBias < 2; ++withBias) {
    run(d, [&](CommandList& cl) {
      cl.bindLayout(kGfx);
      cl.use(rt.get(), UseRenderTarget);
      cl.use(depth.get(), UseDepthStencil);
      PassDesc p = clearPass(rt.get(), 0, 0, 0, 1);
      p.depth = depth.get(), p.depthLoad = PassDesc::Clear, p.clearDepth = 0;
      cl.beginPass(p);
      cl.setPipeline(first.get());
      bindVertices(cl, planeBuf.get(), 3), cl.draw(3, 0);
      cl.setPipeline(withBias ? biased.get() : unbiased.get());
      bindVertices(cl, sameBuf.get(), 3);
      cl.endPass();
      PassDesc keep;
      keep.colors[0].texture = rt.get(), keep.depth = depth.get();
      cl.beginPass(keep);
      cl.draw(3, 0);
      cl.endPass();
    });
    const Image im = readImage(d, rt.get());
    CHECK(im.at(4, 4)[1] == (withBias ? 255 : 0) && im.at(4, 4)[2] == (withBias ? 0 : 255));
  }
}

void persistence(Device& d) {
  persistBlendViewport(d);
  persistCull(d);
  persistStencil(d);
  persistDepthBias(d);
}

// A pass that something interrupts (a copy, a scope) continues with what it drew; a draw after the interruption has all the state again.
void interruptedPass(Device& d) {
  const Vertex left[3] = {{-0.9f, -0.9f, 0.5f, {255, 0, 0, 255}}, {-0.1f, -0.9f, 0.5f, {255, 0, 0, 255}}, {-0.5f, 0.9f, 0.5f, {255, 0, 0, 255}}};
  const Vertex right[3] = {{0.1f, -0.9f, 0.5f, {0, 0, 255, 255}}, {0.9f, -0.9f, 0.5f, {0, 0, 255, 255}}, {0.5f, 0.9f, 0.5f, {0, 0, 255, 255}}};
  auto lb = upload(d, left, sizeof left, 16), rb = upload(d, right, sizeof right, 16);
  auto pipe = d.graphicsPipeline(colorDesc());
  auto rt = target(d, Format::RGBA8Unorm);
  auto src = upload(d, left, sizeof left), dst = readbackBuffer(d, sizeof left);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    bindVertices(cl, lb.get(), 3);
    cl.draw(3, 0);
    cl.copyBuffer(dst.get(), 0, src.get(), 0, sizeof left);  // ends the encoder
    cl.beginScope("inside a pass");
    bindVertices(cl, rb.get(), 3);
    cl.draw(3, 0);
    cl.endScope();
    cl.endPass();
  });
  const Image im = readImage(d, rt.get());
  const P2 l[3] = {{-0.9f, -0.9f}, {-0.1f, -0.9f}, {-0.5f, 0.9f}}, r[3] = {{0.1f, -0.9f}, {0.9f, -0.9f}, {0.5f, 0.9f}};
  CHECK(checkTriangle(im, l, Expect{255, 0, 0, 255}, Expect{kAny, 0, 0, 0}) > 100);
  CHECK(checkTriangle(im, r, Expect{0, 0, 255, 255}, Expect{kAny, 0, 0, 0}) > 100);
  CHECK(near(im.at(8, 2), 0, 0, 0, 255)); // the clear was not done again, and nothing else drew
  CHECK(std::memcmp(dst->mapped(), left, sizeof left) == 0);
}

// ---- a pass with depth alone ------------------------------------------------------------------------------------------------------------------------------------

void depthOnly(Device& d) {
  const P2 tri[3] = {{-0.75f, -0.75f}, {0.0f, 0.75f}, {0.75f, -0.5f}};
  const Vertex v[3] = {{tri[0].x, tri[0].y, 0.5f, {}}, {tri[1].x, tri[1].y, 0.5f, {}}, {tri[2].x, tri[2].y, 0.5f, {}}};
  auto vb = upload(d, v, sizeof v, 16);
  GraphicsDesc g = colorDesc();
  g.ps = SHADER(Pixel, g_gfx_ps_depth_only);
  g.colorFormats[0] = Format::Unknown;  // the pixel shader's output is dropped
  g.depthFormat = Format::D32F;
  g.depthStencil.depthTest = true, g.depthStencil.depthWrite = true, g.depthStencil.depthFunc = Compare::Greater;
  auto pipe = d.graphicsPipeline(g);
  auto depth = depthTarget(d, Format::D32F, 8, 8);
  run(d, [&](CommandList& cl) {
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    cl.use(depth.get(), UseDepthStencil);
    PassDesc p;
    p.depth = depth.get(), p.depthLoad = PassDesc::Clear, p.clearDepth = 0.0f;
    cl.beginPass(p);
    bindVertices(cl, vb.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
  });
  const std::vector<float> dp = readDepth(d, depth.get());
  bool ok = true;
  int decided = 0;
  for (uint32_t y = 0; y < 8; ++y)
    for (uint32_t x = 0; x < 8; ++x) {
      const int c = cover(tri, x, y, 8, 8);
      if (c == 0) continue;
      ++decided;
      ok = ok && std::fabs(dp[y * 8 + x] - (c > 0 ? 0.5f : 0.0f)) < 1e-6f;
    }
  CHECK(ok && decided > 30);
}

// ---- the depth bias --------------------------------------------------------------------------------------------------------------------------------------------

// D3D12 (a D32F target): bias = DepthBias * 2^(exponent(max z of the primitive) - 23) + SlopeScaledDepthBias * max(|dz/dx|, |dz/dy|). Planes of depth 0.3 (exponent -2) and 0.7
// (exponent -1), and a tilted one, are drawn with Always and depth writes onto a cleared target; the depth read back, less the unbiased plane's, is the bias Metal applied.
void depthBias(Device& d) {
  auto measure = [&](const Vertex (&v)[3], int32_t bias, float slope) {
    auto vb = upload(d, v, sizeof v, 16);
    GraphicsDesc g = colorDesc();
    g.depthFormat = Format::D32F;
    g.depthStencil.depthTest = true, g.depthStencil.depthWrite = true, g.depthStencil.depthFunc = Compare::Always;
    g.raster.depthBias = bias, g.raster.slopeScaledDepthBias = slope;
    auto pipe = d.graphicsPipeline(g);
    auto rt = target(d, Format::RGBA8Unorm, 8, 8);
    auto depth = depthTarget(d, Format::D32F, 8, 8);
    run(d, [&](CommandList& cl) {
      cl.bindLayout(kGfx);
      cl.setPipeline(pipe.get());
      cl.use(rt.get(), UseRenderTarget);
      cl.use(depth.get(), UseDepthStencil);
      PassDesc p = clearPass(rt.get(), 0, 0, 0, 1);
      p.depth = depth.get(), p.depthLoad = PassDesc::Clear, p.clearDepth = 0.0f;
      cl.beginPass(p);
      bindVertices(cl, vb.get(), 3);
      cl.draw(3, 0);
      cl.endPass();
    });
    return readDepth(d, depth.get());
  };
  auto flat = [](float z) { return std::array<Vertex, 3>{Vertex{-1, -1, z, {}}, Vertex{3, -1, z, {}}, Vertex{-1, 3, z, {}}}; };
  // The unit of one step of bias for a primitive whose greatest z is `maxZ`.
  auto unit = [](float maxZ) { return std::ldexp(1.0f, std::ilogb(maxZ) - 23); };
  double worstFlat = 0.0;
  for (float z : {0.3f, 0.7f}) {
    const auto v = flat(z);
    const Vertex vv[3] = {v[0], v[1], v[2]};
    const std::vector<float> base = measure(vv, 0, 0.0f);
    for (int32_t bias : {1, 16, 1000, 100000}) {
      const std::vector<float> got = measure(vv, bias, 0.0f);
      const double applied = double(got[27]) - double(base[27]), want = double(bias) * unit(z);
      worstFlat = std::max(worstFlat, std::fabs(applied - want) / want);
      std::printf("  bias %7d at z %.1f: applied %.6e, Direct3D 12 %.6e (ratio %.4f)\n", bias, z, applied, want, applied / want);
    }
  }
  CHECK(worstFlat < 0.05);
  // Slope: z = 0.3 + 0.1 * (x + 1) over the target (vertices 0.3, 0.7, 0.3; the greatest z of the primitive is 0.7), 0.025 a pixel across the 8 pixels.
  const Vertex tilt[3] = {{-1, -1, 0.3f, {}}, {3, -1, 0.7f, {}}, {-1, 3, 0.3f, {}}};
  const std::vector<float> base = measure(tilt, 0, 0.0f);
  double worstSlope = 0.0;
  for (float slope : {1.0f, 4.0f}) {
    const std::vector<float> got = measure(tilt, 0, slope);
    const double applied = double(got[27]) - double(base[27]), want = double(slope) * 0.025;
    worstSlope = std::max(worstSlope, std::fabs(applied - want) / want);
    std::printf("  slope %.0f: applied %.6e, Direct3D 12 %.6e (ratio %.4f)\n", slope, applied, want, applied / want);
  }
  CHECK(worstSlope < 0.1);
  const std::vector<float> both = measure(tilt, 1000, 1.0f);
  const double appliedBoth = double(both[27]) - double(base[27]), wantBoth = 1000.0 * unit(0.7f) + 0.025;
  std::printf("  bias 1000 + slope 1: applied %.6e, Direct3D 12 %.6e (ratio %.4f)\n", appliedBoth, wantBoth, appliedBoth / wantBoth);
  CHECK(std::fabs(appliedBoth - wantBoth) / wantBoth < 0.1);
}

// ---- a pixel shader that reads the heap -----------------------------------------------------------------------------------------------------------------------

void heapInPixelShader(Device& d) {
  // A 4 x 4 texture: texel (i, j) = (i * 60, j * 60, 100, 255); a tint buffer (255, 128, 255, 255); the root buffer's first word is a float added to blue.
  const SubresourceLayout at = d.copyLayout(Format::RGBA8Unorm, 4, 4, 0);
  std::vector<uint8_t> texels(at.bytes, 0);
  for (uint32_t j = 0; j < 4; ++j)
    for (uint32_t i = 0; i < 4; ++i) {
      uint8_t* t = &texels[at.offset + j * at.rowPitch + i * 4];
      t[0] = uint8_t(i * 60), t[1] = uint8_t(j * 60), t[2] = 100, t[3] = 255;
    }
  auto staging = upload(d, texels.data(), texels.size());
  TextureDesc td;
  td.fmt = Format::RGBA8Unorm, td.w = td.h = 4;
  auto tex = d.createTexture(td);
  const uint32_t tint[4] = {255, 128, 255, 255};
  auto tintBuf = upload(d, tint, sizeof tint, 4);
  const float add = 0.2f;
  auto root = upload(d, &add, sizeof add);
  auto pad = d.createDescriptorSet(7);
  auto set = d.createDescriptorSet(2);
  set->set(0, tex.get());
  set->setBuffer(1, tintBuf.get(), 4, 4);
  GraphicsDesc g = colorDesc();
  g.ps = SHADER(Pixel, g_gfx_ps_heap);
  auto pipe = d.graphicsPipeline(g);
  auto vb = upload(d, bigTriangle(0.5f, 0, 0, 0, 255).data(), sizeof(Vertex) * 3, 16);
  auto rt = target(d, Format::RGBA8Unorm, 8, 8);
  run(d, [&](CommandList& cl) {
    cl.use(tex.get(), UseCopyDst);
    cl.copyBufferToTexture(tex.get(), 0, staging.get(), at);
    cl.use(tex.get(), UseShaderRead);
    cl.bindLayout(kGfx);
    cl.setPipeline(pipe.get());
    const uint32_t base = set->baseIndex();
    cl.setConstants(0, &base, 1, 0);
    cl.setBuffer(0, root.get());
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    bindVertices(cl, vb.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
  });
  const Image im = readImage(d, rt.get());
  bool ok = true;
  for (uint32_t y = 0; y < 8; ++y)
    for (uint32_t x = 0; x < 8; ++x) {
      const uint32_t i = x / 2, j = y / 2;  // point sampling a 4 x 4 texture over 8 x 8 pixels
      ok = ok && near(im.at(x, y), to8(double(i * 60) / 255.0), to8(double(j * 60) / 255.0 * 128.0 / 255.0), to8(100.0 / 255.0 + 0.2), 255, 2);
    }
  CHECK(ok);
  if (!ok) std::printf("  heap: pixel (5, 3) is %d %d %d %d\n", im.at(5, 3)[0], im.at(5, 3)[1], im.at(5, 3)[2], im.at(5, 3)[3]);
}

// ---- what a pass costs when the heap is full (D2046) ---------------------------------------------------------------------------------------------------------------

// Live descriptor entries (half textures, half buffers, a quarter of the buffers writable), `entries` of them, kept alive for the scope.
struct LiveHeap {
  std::vector<std::shared_ptr<Object>> keep;
  std::vector<std::shared_ptr<DescriptorSet>> sets;
  LiveHeap(Device& d, uint32_t entries) {
    for (uint32_t base = 0; base < entries; base += 1000) {
      auto set = d.createDescriptorSet(1000);
      for (uint32_t i = 0; i < 1000; ++i) {
        if (i % 2 == 0) {
          TextureDesc td;
          td.w = td.h = 4;
          auto t = d.createTexture(td);
          set->set(i, t.get());
          keep.push_back(t);
        } else {
          const bool writable = i % 8 == 1;
          BufferDesc bd;
          bd.bytes = 256, bd.stride = 4, bd.usage = writable ? UseShaderWrite : 0;
          auto b = d.createBuffer(bd);
          set->setBuffer(i, b.get(), 64, 4, writable);
          keep.push_back(b);
        }
      }
      sets.push_back(set);
    }
  }
};

// The measurement of D2046 (a measurement, not a correctness case: it runs only with KAMATA_MEASURE_HEAP=1, and reads the GPU times through the test hooks; the fills of
// 1000, 4000 and 16000 entries take a while, which is what it measures). With `entries` live entries (the table above): 200 passes of one tiny draw each, and a frame of 30 passes
// alternating render and compute (a small draw, a one-group dispatch that reads the target and writes a buffer through the heap). Each is printed with three times: the recording
// (CPU, a pass's share), the GPU time of the command buffer (GPUEndTime - GPUStartTime through metal_test_hooks.h) and the wall time of the wait after the submit.
// Also printed: the first submit after the heap was filled, and after it was released: the residency set's commit runs on that thread (metal_residency.h), and the fill and the
// release themselves (an add or a remove under a lock each). Printed, not checked (D2046, closed by slice B3: the numbers are in docs/status/k13/phase1.md). The best of three.
void heapFill(Device& d) {
  metal::keepLastCommandBufferForTest(d);
  auto vb = upload(d, bigTriangle(0.5f, 255, 255, 255, 255).data(), sizeof(Vertex) * 3, 16);
  auto pipe = d.graphicsPipeline(colorDesc());
  auto cs = d.computePipeline(kCs, SHADER(Compute, g_gfx_cs_pack));
  auto rt = target(d, Format::RGBA8Unorm, 8, 8);
  auto out = storage(d, 64 * 4, 4);
  auto set = d.createDescriptorSet(2);
  set->set(0, rt.get());
  set->setBuffer(1, out.get(), 64, 4, true);
  struct Times {
    double recordUs = 1e9, gpuMs = 1e9, wallMs = 1e9;
  };
  auto measure = [&](int passes, bool alternate) {
    Times best;
    for (int rep = 0; rep < 3; ++rep) {
      const auto t0 = std::chrono::steady_clock::now();
      CommandList* cl = d.begin();
      cl->use(rt.get(), UseRenderTarget);
      for (int i = 0; i < passes; ++i) {
        if (alternate && i % 2 == 1) {
          cl->use(rt.get(), UseShaderRead);
          cl->bindLayout(kCs);
          cl->setPipeline(cs.get());
          const uint32_t base = set->baseIndex();
          cl->setConstants(0, &base, 1, 0);
          cl->dispatch(1, 1, 1);
          cl->use(rt.get(), UseRenderTarget);
          continue;
        }
        cl->bindLayout(kGfx);
        cl->setPipeline(pipe.get());
        bindVertices(*cl, vb.get(), 3);
        cl->beginPass(clearPass(rt.get(), 0, 0, 0, 1));
        cl->draw(3, 0);
        cl->endPass();
      }
      const auto t1 = std::chrono::steady_clock::now();
      d.wait(d.submit(cl));
      const auto t2 = std::chrono::steady_clock::now();
      best.recordUs = std::min(best.recordUs, std::chrono::duration<double, std::micro>(t1 - t0).count() / passes);
      best.wallMs = std::min(best.wallMs, std::chrono::duration<double, std::milli>(t2 - t1).count());
      best.gpuMs = std::min(best.gpuMs, metal::lastGpuMsForTest(d));
    }
    return best;
  };
  // One tiny pass submitted: how long the submit call takes (it commits the residency set first).
  auto firstSubmitMs = [&] {
    CommandList* cl = d.begin();
    cl->use(rt.get(), UseRenderTarget);
    cl->beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    cl->endPass();
    const auto t0 = std::chrono::steady_clock::now();
    const uint64_t f = d.submit(cl);
    const auto t1 = std::chrono::steady_clock::now();
    d.wait(f);
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
  };
  auto report = [&](uint32_t entries) {
    const Times passes = measure(200, false), frame = measure(30, true);
    std::printf("  heap fill: %5u live entries: 200 passes: record %.1f us a pass, GPU %.2f ms, wall %.2f ms; frame of 30 (render, compute alternating): record %.0f us, GPU %.3f ms, wall %.2f ms\n", entries, passes.recordUs, passes.gpuMs, passes.wallMs, frame.recordUs * 30, frame.gpuMs, frame.wallMs);
  };
  const auto since = [](std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); };
  firstSubmitMs(); // the first submit of a device commits the creation's members
  report(0);
  for (uint32_t entries : {1000u, 4000u, 16000u}) {
    auto t = std::chrono::steady_clock::now();
    auto live = std::make_unique<LiveHeap>(d, entries);
    const double fillMs = since(t);
    const double addSubmitMs = firstSubmitMs(); // the commit of every addition since the last submit
    report(entries);
    t = std::chrono::steady_clock::now();
    live.reset();
    const double releaseMs = since(t);
    const double removeSubmitMs = firstSubmitMs(); // the commit of every removal since the last submit
    std::printf("  heap fill: %5u live entries: fill %.1f ms, first submit after the fill %.3f ms; release %.1f ms, first submit after the release %.3f ms\n", entries, fillMs, addSubmitMs, releaseMs, removeSubmitMs);
  }
}

// D2047: a mass release is committed a bounded number of removals at a time, not all in the first submit. 5000 buffers are made and committed, released, and the submits that follow take them out: the first
// submit leaves most of them queued (so its commit is short), and a few more drain the queue. Fails on the old scheme (every removal applied by the first submit: nothing pending).
void removalsSpread(Device& d) {
  const auto submitTiny = [&] {
    auto rt = target(d, Format::RGBA8Unorm, 8, 8);
    CommandList* cl = d.begin();
    cl->use(rt.get(), UseRenderTarget);
    cl->beginPass(clearPass(rt.get(), 0, 0, 0, 1));
    cl->endPass();
    d.wait(d.submit(cl));
  };
  submitTiny();
  const size_t before = metal::pendingResidencyRemovalsForTest(d);
  {
    std::vector<std::shared_ptr<Buffer>> many;
    for (int i = 0; i < 12000; ++i) many.push_back(storage(d, 64, 4));   // (12000: the guard below (above 1100) then holds for the dozen tries a commit of 1000 each leaves)
    submitTiny(); // the additions are committed at once
    CHECK(metal::pendingResidencyRemovalsForTest(d) <= before + 1);
  }
  const size_t queued = metal::pendingResidencyRemovalsForTest(d);
  CHECK(queued >= 5000 - 1);
  submitTiny(); // the target of this call is made and freed too: a handful of removals more
  const size_t afterFirst = metal::pendingResidencyRemovalsForTest(d);
  CHECK(afterFirst > 2000);  // at most about a thousand were taken out by the submit and as many by its wait
  CHECK(afterFirst < queued);
  for (int i = 0; i < 8 && metal::pendingResidencyRemovalsForTest(d) > 8; ++i) submitTiny();
  CHECK(metal::pendingResidencyRemovalsForTest(d) <= 8);
}

// ---- order without declarations (slice B3) ---------------------------------------------------------------------------------------------------------------------------

// What a shader reaches only through the descriptor heap is named by no encoder, so Metal's hazard tracker has no edge between a writer and a reader of it: the device's fence chain
// (metal_impl.h, "Order") is what orders them. Each case below has a slow producer and a consumer that meet only in the heap. They are valid RHI programs: the caller declares each
// resource's use before the encoder that needs it (gpu.h), as it must on Direct3D 12, whose state tracker is driven by use() alone and does not look at what the heap names. On Metal
// use() records nothing, so a correct caller still needs the chain, and each case fails without it (checked by disabling it locally: the Log of WORKER_STATUS.md of slice B3).

uint32_t spin(uint32_t seed) {  // cs_fill's value at index 0
  for (uint32_t i = 0; i < 500000; ++i) seed = seed * 1664525u + 1013904223u;
  return seed;
}

// A producer (cs_fill into a buffer through one descriptor set) and a consumer (ps_read of the same buffer through another set, into an 8 x 8 target).
struct Chain {
  std::shared_ptr<Pipeline> fill, read;
  std::shared_ptr<Buffer> buffer;
  std::shared_ptr<DescriptorSet> pad, writeSet, readSet;
  std::shared_ptr<Texture> rt;
  std::shared_ptr<Buffer> vb;
  explicit Chain(Device& d) {
    fill = d.computePipeline(kCs, SHADER(Compute, g_gfx_cs_fill));
    GraphicsDesc g = colorDesc();
    g.ps = SHADER(Pixel, g_gfx_ps_read);
    read = d.graphicsPipeline(g);
    buffer = storage(d, 64 * 4, 4);
    pad = d.createDescriptorSet(5);
    writeSet = d.createDescriptorSet(1);
    readSet = d.createDescriptorSet(1);
    writeSet->setBuffer(0, buffer.get(), 64, 4, true);
    readSet->setBuffer(0, buffer.get(), 64, 4, false);
    rt = target(d, Format::RGBA8Unorm, 8, 8);
    vb = upload(d, bigTriangle(0.5f, 0, 0, 0, 255).data(), sizeof(Vertex) * 3, 16);
  }
  void produce(CommandList& cl, uint32_t seed) const {
    cl.use(buffer.get(), UseShaderWrite);
    cl.bindLayout(kCs);
    cl.setPipeline(fill.get());
    const uint32_t words[2] = {writeSet->baseIndex(), seed};
    cl.setConstants(0, words, 2, 0);
    cl.dispatch(1, 1, 1);
  }
  void consume(CommandList& cl) const {
    cl.use(buffer.get(), UseShaderRead);
    cl.bindLayout(kGfx);
    cl.setPipeline(read.get());
    const uint32_t base = readSet->baseIndex();
    cl.setConstants(0, &base, 1, 0);
    cl.use(rt.get(), UseRenderTarget);
    cl.beginPass(clearPass(rt.get(), 0, 0, 0, 0));
    bindVertices(cl, vb.get(), 3);
    cl.draw(3, 0);
    cl.endPass();
  }
  // Every pixel of the target is the bytes of the producer's value for `seed`.
  bool consumed(Device& d, uint32_t seed) const {
    const uint32_t v = spin(seed);
    const Image im = readImage(d, rt.get());
    bool ok = true;
    for (uint32_t y = 0; y < 8; ++y)
      for (uint32_t x = 0; x < 8; ++x) ok = ok && near(im.at(x, y), int(v & 255), int((v >> 8) & 255), int((v >> 16) & 255), int(v >> 24), 0);
    if (!ok) std::printf("  order: pixel (0, 0) is %d %d %d %d, wanted the bytes of %08x\n", im.at(0, 0)[0], im.at(0, 0)[1], im.at(0, 0)[2], im.at(0, 0)[3], v);
    return ok;
  }
};

// A dispatch writes a buffer reached through one set; the next encoder, a pass in the same list, reads it through another.
void orderInOneList(Device& d) {
  Chain c(d);
  for (uint32_t seed : {1u, 2u, 3u, 4u, 5u}) {
    run(d, [&](CommandList& cl) {
      c.produce(cl, seed);
      c.consume(cl);
    });
    CHECK(c.consumed(d, seed));
  }
}

// The same across two lists submitted one after the other, with no wait between.
void orderAcrossLists(Device& d) {
  Chain c(d);
  for (uint32_t seed : {11u, 12u, 13u, 14u, 15u}) {
    CommandList* first = d.begin();
    c.produce(*first, seed);
    const uint64_t a = d.submit(first);
    CommandList* second = d.begin();
    c.consume(*second);
    d.wait(std::max(a, d.submit(second)));
    CHECK(c.consumed(d, seed));
  }
}

// D2047 and the review of b934b458: a wait() whose value has passed commits no residency removals (the submit thread calls it several times a picture), and a wait() that has to block applies a
// batch. The blocking one is a real fence: a slow producer (500000 iterations) submitted and waited for at once. Fails on the old wait() (which drained before its early return: the first check).
void waitDrainsOnlyWhenBlocking(Device& d) {
  Chain c(d);
  {
    std::vector<std::shared_ptr<Buffer>> many;
    for (int i = 0; i < 12000; ++i) many.push_back(storage(d, 64, 4));   // (12000: the guard below, above 1100, then holds for the tries, a commit applying 1000 each)
    CommandList* cl = d.begin();
    c.produce(*cl, 31);
    d.wait(d.submit(cl)); // the additions are committed
  }
  const size_t queued = metal::pendingResidencyRemovalsForTest(d);
  CHECK(queued >= 10000);
  const uint64_t done = d.mark();
  d.wait(done); // the mark has passed from here on
  const size_t afterMark = metal::pendingResidencyRemovalsForTest(d);
  for (int i = 0; i < 20; ++i) d.wait(done); // a value that has passed: nothing is applied
  CHECK(metal::pendingResidencyRemovalsForTest(d) == afterMark);
  // A blocking wait: the pending count right after the submit (which applied its own batch) against the count after the wait. The wait may find the work finished, so a few tries.
  bool drained = false;
  for (int i = 0; i < 8 && !drained && metal::pendingResidencyRemovalsForTest(d) > 1100; ++i) {
    CommandList* cl = d.begin();
    c.produce(*cl, 40 + i);
    const uint64_t f = d.submit(cl);
    const size_t afterSubmit = metal::pendingResidencyRemovalsForTest(d);
    d.wait(f);
    drained = metal::pendingResidencyRemovalsForTest(d) < afterSubmit;
  }
  CHECK(drained);
}

// A Metal-only check of the chain, outside gpu.h's rule on recording order (lists that use the same resource are recorded one after the other: Direct3D 12 works out its transitions in
// recording order, and this case records the consumer first, so it is not a program for that device). Two lists recorded on two threads, the consumer's first, then submitted in order:
// the chain follows the order of the submits, not the order of the recording. It tests recording order against commit order, not concurrent recording.
void orderAcrossThreads(Device& d) {
  Chain c(d);
  for (uint32_t seed : {21u, 22u, 23u, 24u, 25u}) {
    CommandList* first = d.begin();
    CommandList* second = d.begin();
    std::thread consumer([&] { c.consume(*second); });
    consumer.join();  // the consumer is recorded (so its fence operations are encoded) before the producer's thread starts
    std::thread producer([&] { c.produce(*first, seed); });
    producer.join();
    const uint64_t a = d.submit(first);
    d.wait(std::max(a, d.submit(second)));
    CHECK(c.consumed(d, seed));
  }
}

// A texture drawn in one pass (many full-target draws, so that it takes a while) and sampled through the heap in the next, declared UseShaderRead between them: the second pass reads every texel.
void orderTexture(Device& d) {
  constexpr uint32_t kBig = 256;
  GraphicsDesc g = colorDesc();
  g.ps = SHADER(Pixel, g_gfx_ps_texel);
  auto sample = d.graphicsPipeline(g);
  auto draw = d.graphicsPipeline(colorDesc());
  auto drawn = target(d, Format::RGBA8Unorm, kBig, kBig);
  auto copy = target(d, Format::RGBA8Unorm, kBig, kBig);
  auto pad = d.createDescriptorSet(3);
  auto set = d.createDescriptorSet(1);
  set->set(0, drawn.get());
  auto vb = upload(d, bigTriangle(0.5f, 200, 100, 50, 255).data(), sizeof(Vertex) * 3, 16);
  run(d, [&](CommandList& cl) {
    cl.use(drawn.get(), UseRenderTarget);
    cl.bindLayout(kGfx);
    cl.setPipeline(draw.get());
    cl.beginPass(clearPass(drawn.get(), 0, 0, 0, 0));
    bindVertices(cl, vb.get(), 3);
    for (int i = 0; i < 200; ++i) cl.draw(3, 0);
    cl.endPass();
    cl.use(drawn.get(), UseShaderRead);
    cl.use(copy.get(), UseRenderTarget);
    cl.setPipeline(sample.get());
    const uint32_t base = set->baseIndex();
    cl.setConstants(0, &base, 1, 0);
    cl.beginPass(clearPass(copy.get(), 0, 0, 0, 0));
    cl.draw(3, 0);
    cl.endPass();
  });
  const Image im = readImage(d, copy.get());
  bool ok = true;
  for (uint32_t y = 0; y < kBig; ++y)
    for (uint32_t x = 0; x < kBig; ++x) ok = ok && near(im.at(x, y), 200, 100, 50, 255, 0);
  CHECK(ok);
  if (!ok) std::printf("  order: texel (0, 0) is %d %d %d %d\n", im.at(0, 0)[0], im.at(0, 0)[1], im.at(0, 0)[2], im.at(0, 0)[3]);
}

// ---- refusals and misuse -------------------------------------------------------------------------------------------------------------------------------------

// The probes the first-frame measurement reads (metal_test_hooks.h): a render pass, a dispatch and a clear each open one encoder; a descriptor set's entries are live until it is dropped.
void probes(Device& d) {
  const uint32_t entries0 = metal::heapEntriesInUseForTest(d);
  {
    auto set = d.createDescriptorSet(7);
    CHECK(metal::heapEntriesInUseForTest(d) == entries0 + 7);
    auto set2 = d.createDescriptorSet(5);
    CHECK(metal::heapEntriesInUseForTest(d) == entries0 + 12);
  }
  CHECK(metal::heapEntriesInUseForTest(d) == entries0);
  auto rt = target(d, Format::RGBA8Unorm, 8, 8);
  const uint64_t before = metal::encodersOpenedForTest(d);
  CommandList* cl = d.begin();
  cl->use(rt.get(), UseRenderTarget);
  cl->beginPass(clearPass(rt.get(), 0, 0, 0, 1));
  cl->endPass();
  cl->beginPass(clearPass(rt.get(), 1, 1, 1, 1));
  cl->endPass();
  d.wait(d.submit(cl));
  CHECK(metal::encodersOpenedForTest(d) == before + 2);
}

void misuseAndRefusals(Device& d) {
  auto pipe = d.graphicsPipeline(colorDesc());
  auto cs = d.computePipeline(kCs, SHADER(Compute, g_gfx_cs_pack));
  // Pipelines.
  {
    GraphicsDesc g = colorDesc();
    g.layout = nullptr;
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    g.layout = &kCs;  // a compute layout
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    g.depthStencil.stencil = true;  // no stencil plane in Unknown or D32F
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    g.depthFormat = Format::RGBA8Unorm;
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    g.colorFormats[0] = Format::D32F;
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    g.colorFormats[0] = Format::Unknown, g.colorFormats[1] = Format::RGBA8Unorm;  // a gap
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    static const VertexAttr onlyPosition[] = {{"POSITION", 0, VertexFormat::Float3, 0, 0}};  // the shader also reads COLOR0
    g.attrs = onlyPosition, g.attrCount = 1;
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    static const VertexAttr farSlot[] = {{"POSITION", 0, VertexFormat::Float3, 0, 0}, {"COLOR", 0, VertexFormat::Unorm8x4, 9, 12}};
    g.attrs = farSlot;
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    static const VertexAttr mixed[] = {{"POSITION", 0, VertexFormat::Float3, 0, 0}, {"COLOR", 0, VertexFormat::Unorm8x4, 0, 12, true}};
    g.attrs = mixed;
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    g.ps = SHADER(Pixel, g_gfx_vs_color);  // a vertex shader's DXIL as a pixel shader
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
    g = colorDesc();
    g.vs = SHADER(Compute, g_gfx_cs_pack);
    CHECK(refusesWith(kLimitExceeded, [&] { (void)d.graphicsPipeline(g); }));
  }
  // Recording.
  auto vb = upload(d, bigTriangle(0.5f, 0, 0, 0, 0).data(), sizeof(Vertex) * 3, 16);
  auto rt = target(d, Format::RGBA8Unorm);
  auto small = target(d, Format::RGBA8Unorm, 8, 8);
  auto notTarget = d.createTexture(TextureDesc{});
  CommandList* cl = d.begin();
  cl->bindLayout(kGfx);
  CHECK(refusesWith(kLimitExceeded, [&] { cl->draw(3, 0); }));  // no pass
  CHECK(refusesWith(kLimitExceeded, [&] { cl->beginPass(PassDesc{}); }));  // no attachment
  PassDesc bad = clearPass(notTarget.get(), 0, 0, 0, 0);
  CHECK(refusesWith(kLimitExceeded, [&] { cl->beginPass(bad); }));  // not a render target
  PassDesc sizes = clearPass(rt.get(), 0, 0, 0, 0);
  sizes.colors[1].texture = small.get();
  CHECK(refusesWith(kLimitExceeded, [&] { cl->beginPass(sizes); }));  // sizes differ
  cl->beginPass(clearPass(rt.get(), 0, 0, 0, 0));
  CHECK(refusesWith(kLimitExceeded, [&] { cl->draw(3, 0); }));  // no pipeline
  cl->setPipeline(pipe.get());
  CHECK(refusesWith(kLimitExceeded, [&] { cl->draw(3, 0); }));  // no vertex buffer for a slot the layout reads
  const VertexBinding tooBig{vb.get(), 16, 48, 16};
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setVertexBuffers(0, &tooBig, 1); }));  // 16 + 48 past 48
  const VertexBinding ok{vb.get(), 0, 48, 16};
  const VertexBinding oddStride{vb.get(), 0, 48, 6};
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setVertexBuffers(0, &oddStride, 1); }));  // a stride that is not a multiple of 4
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setVertexBuffers(8, &ok, 1); }));  // slot 8 of 0 to 7
  cl->setVertexBuffers(0, &ok, 1);
  CHECK(refusesWith(kLimitExceeded, [&] { cl->drawIndexed(3, 0, 0); }));  // no index buffer
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setIndexBuffer(vb.get(), 2, 16); }));  // not a multiple of 4
  CHECK(refusesWith(kLimitExceeded, [&] { cl->setIndexBuffer(vb.get(), 0, 49); }));  // past the buffer
  cl->setIndexBuffer(vb.get(), 0, 48);
  CHECK(refusesWith(kLimitExceeded, [&] { cl->drawIndexed(13, 0, 0); }));  // 52 bytes of indices of 48
  cl->endPass();
  // A pipeline whose formats are not the pass's.
  GraphicsDesc g = colorDesc();
  g.colorFormats[0] = Format::RGBA16F;
  auto other = d.graphicsPipeline(g);
  cl->setPipeline(other.get());
  cl->beginPass(clearPass(rt.get(), 0, 0, 0, 0));
  CHECK(refusesWith(kLimitExceeded, [&] { cl->draw(3, 0); }));
  cl->endPass();
  // The indirect paths still refuse (the next slice), and the list is still good.
  CHECK(refusesWith(kUnsupportedAdapter, [&] { (void)d.indirectSignature(kGfx, 0, 1); }));
  CHECK(refusesWith(kUnsupportedAdapter, [&] { cl->executeIndirect(nullptr, 1, nullptr, 0); }));
  d.wait(d.submit(cl));
  (void)cs;
}

}  // namespace

int main() {
  std::unique_ptr<Device> dev;
  try {
    dev = Device::create(builtBackend(), DeviceOptions{});
    // A build without DXC bakes one-byte blobs and one without the converter has no pipelines: both refuse with kUnsupportedAdapter, which skips.
    (void)dev->graphicsPipeline(colorDesc());
  } catch (const Error& e) {
    if (e.code == kUnsupportedAdapter) {
      std::printf("skip: %s\n", e.what());
      return 77;
    }
    throw;
  }
  Device& d = *dev;
  const auto t0 = std::chrono::steady_clock::now();
  auto timed = [&](const char* name, auto&& section) {
    const auto s0 = std::chrono::steady_clock::now();
    section();
    std::printf("  %-10s %7.2f ms\n", name, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - s0).count());
  };
  timed("triangle", [&] { triangle(d); });
  timed("bothKinds", [&] { bothKinds(d); });
  timed("indexed", [&] { indexed(d); });
  timed("instancing", [&] { instancing(d); });
  timed("vertexId", [&] { vertexId(d); });
  timed("blending", [&] { blending(d); });
  timed("depth", [&] { depthTest(d); });
  timed("stencil", [&] { stencilTest(d); });
  timed("culling", [&] { culling(d); });
  timed("mrt", [&] { multipleTargets(d); });
  timed("viewport", [&] { viewportAndScissor(d); });
  timed("persist", [&] { persistence(d); });
  timed("interrupt", [&] { interruptedPass(d); });
  timed("depthOnly", [&] { depthOnly(d); });
  timed("depthBias", [&] { depthBias(d); });
  timed("heap", [&] { heapInPixelShader(d); });
  timed("orderOne", [&] { orderInOneList(d); });
  timed("orderLists", [&] { orderAcrossLists(d); });
  timed("orderThread", [&] { orderAcrossThreads(d); });
  timed("orderTex", [&] { orderTexture(d); });
  timed("probes", [&] { probes(d); });
  timed("removalsSpread", [&] { removalsSpread(d); });
  timed("waitDrainsOnlyWhenBlocking", [&] { waitDrainsOnlyWhenBlocking(d); });
  if (std::getenv("KAMATA_MEASURE_HEAP") != nullptr) timed("heapFill", [&] { heapFill(d); });
  misuseAndRefusals(d);
  d.flush();
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::printf("rhi_metal_graphics_gpu: %s, %.1f ms\n", d.adapterName().c_str(), ms);
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
