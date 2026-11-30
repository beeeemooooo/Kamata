#include "render/menu_trail/course_card_trail_pass.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "render/frontend/layer2d.h"
#include "render/menu_trail/menu_trail_layout.h"
#include "rhi/error.h"

#include "g_trail_tint_ps.h"
#include "g_trail_tint_vs.h"
#include "g_trail_triangle_ps.h"
#include "g_trail_triangle_vs.h"

namespace kamata::render {
namespace {

struct GpuTrailCorner {
  float position[4];   // x, y, depth, spare
  float colour[4];
};
static_assert(3 * sizeof(GpuTrailCorner) == TRAIL_FLOATS_PER_TRIANGLE * sizeof(float), "a triangle is three of the shader's corners");

struct Root {
  std::uint32_t heapBase, source, tint, first;
  float scale, width, height, pad;
};
constexpr rhi::Layout kLayout = rhi::makeLayout("course card trail", /*graphics*/ true, {rhi::constantsParam(0, sizeof(Root) / 4), rhi::bufferParam(0)});

constexpr std::uint32_t kBufferA = 0, kBufferB = 1;   // the pairs: entries 2 * buffer + picture of the set
constexpr std::uint32_t kGameHeight = static_cast<std::uint32_t>(kLayer2dHeight);
// The pictures' width on the game's scale for a layer `width` wide: whole, from 640 to the widest layer.
std::uint32_t widthOf(float width) { return static_cast<std::uint32_t>(std::clamp(std::round(width), kLayer2dWidth, kLayer2dMaxWidth)); }
constexpr float kTintDepth = static_cast<float>(kCourseCardTintZ) / TRAIL_Z_ONE;

rhi::GraphicsDesc pipeline(bool tint, bool depth) {
  rhi::GraphicsDesc d;
  d.layout = &kLayout;
  d.vs = tint ? rhi::ShaderRef{"trail-tint-vs", rhi::ShaderStage::Vertex, g_trail_tint_vs, sizeof g_trail_tint_vs} : rhi::ShaderRef{"trail-triangle-vs", rhi::ShaderStage::Vertex, g_trail_triangle_vs, sizeof g_trail_triangle_vs};
  d.ps = tint ? rhi::ShaderRef{"trail-tint-ps", rhi::ShaderStage::Pixel, g_trail_tint_ps, sizeof g_trail_tint_ps} : rhi::ShaderRef{"trail-triangle-ps", rhi::ShaderStage::Pixel, g_trail_triangle_ps, sizeof g_trail_triangle_ps};
  d.depthFormat = depth ? rhi::Format::D32F : rhi::Format::Unknown;
  d.depthStencil.depthTest = depth && !tint;
  d.depthStencil.depthWrite = depth && !tint;
  d.depthStencil.depthFunc = rhi::Compare::GreaterEqual;   // the GS's ZTST GEQUAL (TEST 0x5840C): a later corner at the same z wins
  d.raster.cull = rhi::CullMode::None;
  d.colorFormats[0] = rhi::Format::RGBA8Unorm;
  if (!tint) d.blend[0] = {true, rhi::BlendFactor::SrcAlpha, rhi::BlendFactor::InvSrcAlpha, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x7};   // the colour only
  return d;
}

void putCorner(GpuTrailCorner& out, const CourseCardTrailVertex& v) {
  out.position[0] = v.x;
  out.position[1] = v.y;
  out.position[2] = static_cast<float>(v.z) / TRAIL_Z_ONE;
  out.position[3] = 0.0f;
  out.colour[0] = static_cast<float>(v.colour & 0xFF) / 255.0f;
  out.colour[1] = static_cast<float>((v.colour >> 8) & 0xFF) / 255.0f;
  out.colour[2] = static_cast<float>((v.colour >> 16) & 0xFF) / 255.0f;
  out.colour[3] = static_cast<float>(v.colour >> 24) / static_cast<float>(TRAIL_ALPHA_ONE);
}

}  // namespace

struct CourseCardTrailPass::Impl {
  rhi::Device* device = nullptr;
  std::shared_ptr<rhi::Pipeline> tintFlat, tintDepth, triangleFlat, triangleDepth;
  std::vector<std::shared_ptr<rhi::Buffer>> buffers;
  std::uint32_t scale = 0, width = 0;   // the pictures' scale and width on the game's scale
  std::shared_ptr<rhi::Texture> pictures[TRAIL_BUFFERS];   // A0, A1, B0, B1
  std::shared_ptr<rhi::Texture> depth;
  std::shared_ptr<rhi::DescriptorSet> set;
  unsigned current = 0;     // the picture of each pair that holds the latest tick
  bool cleared = false;     // the current pictures have been cleared since they were made

  rhi::Texture& picture(std::uint32_t buffer, unsigned which) { return *pictures[2 * buffer + which]; }

  // The pictures for `wanted` (made again when the scale changes; the earlier ones may still be read by a frame in flight: the device keeps them until the GPU is past this point).
  void ensure(std::uint32_t wanted, std::uint32_t wantedWidth) {
    if (scale == wanted && width == wantedWidth) return;
    for (auto& p : pictures) {
      if (p) device->retire(p);
    }
    if (depth) device->retire(depth);
    if (set) device->retire(set);
    rhi::TextureDesc d;
    d.fmt = rhi::Format::RGBA8Unorm;
    d.w = wantedWidth * wanted;
    d.h = kGameHeight * wanted;
    d.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
    const char* names[TRAIL_BUFFERS] = {"course card trail A0", "course card trail A1", "course card trail B0", "course card trail B1"};
    set = device->createDescriptorSet(TRAIL_SLOT_BUFFER + TRAIL_BUFFERS, "course card trail");
    for (std::uint32_t i = 0; i < TRAIL_BUFFERS; ++i) {
      d.name = names[i];
      pictures[i] = device->createTexture(d);
      set->set(TRAIL_SLOT_BUFFER + i, pictures[i].get());
    }
    rhi::TextureDesc z = d;
    z.fmt = rhi::Format::D32F;
    z.usage = rhi::UseDepthStencil;
    z.name = "course card trail depth";
    depth = device->createTexture(z);
    scale = wanted;
    width = wantedWidth;
    current = 0;
    cleared = false;
  }

  // The current pictures of both pairs to black (alpha 1), as `0x27DF70` clears the game's buffers.
  void clear(rhi::CommandList& cl) {
    for (const std::uint32_t buffer : {kBufferA, kBufferB}) {
      rhi::Texture& p = picture(buffer, current);
      cl.use(&p, rhi::UseRenderTarget);
      cl.beginPass({{{&p, rhi::PassDesc::Clear, {0.0f, 0.0f, 0.0f, 1.0f}}}});
      cl.endPass();
    }
    cleared = true;
  }

  // One buffer's tick: the tint from the current picture into the other one, then the triangles [first, first + count) over it.
  void tick(rhi::CommandList& cl, std::uint32_t buffer, std::uint32_t tint, std::uint32_t first, std::uint32_t count, rhi::Buffer& corners) {
    rhi::Texture& before = picture(buffer, current);
    rhi::Texture& after = picture(buffer, 1 - current);
    const bool tested = buffer == kBufferB;
    cl.use(&before, rhi::UseShaderRead);
    cl.use(&after, rhi::UseRenderTarget);
    rhi::PassDesc pass;
    pass.colors[0] = {&after, rhi::PassDesc::Keep, {0.0f, 0.0f, 0.0f, 1.0f}};   // the tint writes every pixel
    if (tested) {
      cl.use(depth.get(), rhi::UseDepthStencil);
      pass.depth = depth.get();
      pass.depthLoad = rhi::PassDesc::Clear;
      pass.clearDepth = kTintDepth;   // the tint's sprite leaves z 1 over the whole buffer
    }
    cl.beginPass(pass);
    cl.bindLayout(kLayout);
    cl.setViewport({0.0f, 0.0f, static_cast<float>(after.width()), static_cast<float>(after.height())});
    cl.setScissor({0, 0, static_cast<std::int32_t>(after.width()), static_cast<std::int32_t>(after.height())});
    cl.setBuffer(0, &corners);
    Root root{set->baseIndex(), TRAIL_SLOT_BUFFER + 2 * buffer + current, tint, first, static_cast<float>(scale), static_cast<float>(after.width()), static_cast<float>(after.height()), 0.0f};
    cl.setPipeline((tested ? tintDepth : tintFlat).get());
    cl.setConstants(0, &root, sizeof root / 4);
    cl.draw(3, 0);
    if (count > 0) {
      cl.setPipeline((tested ? triangleDepth : triangleFlat).get());
      cl.setConstants(0, &root, sizeof root / 4);
      cl.draw(3, 0, count);
    }
    cl.endPass();
  }
};

CourseCardTrailPass::CourseCardTrailPass(rhi::Device& device, std::uint32_t framesInFlight) : impl_(std::make_unique<Impl>()) {
  Impl& m = *impl_;
  m.device = &device;
  if (framesInFlight == 0) rhi::fail(rhi::kLimitExceeded, "course card trail pass: no frame in flight", __FILE__, __LINE__);
  m.tintFlat = device.graphicsPipeline(pipeline(true, false));
  m.tintDepth = device.graphicsPipeline(pipeline(true, true));
  m.triangleFlat = device.graphicsPipeline(pipeline(false, false));
  m.triangleDepth = device.graphicsPipeline(pipeline(false, true));
  for (std::uint32_t f = 0; f < framesInFlight; ++f) {
    rhi::BufferDesc d;
    d.bytes = 2 * std::uint64_t{kMaxCourseCardTrailTriangles} * 3 * sizeof(GpuTrailCorner);
    d.mem = rhi::Memory::Upload;
    d.usage = rhi::UseShaderRead;
    d.stride = sizeof(GpuTrailCorner);
    d.name = "course card trail triangles";
    m.buffers.push_back(device.createBuffer(d));
  }
}

CourseCardTrailPass::~CourseCardTrailPass() = default;

core::Status CourseCardTrailPass::advance(rhi::CommandList& cl, const CourseCardTrail& trail, std::uint32_t layerScale, std::uint32_t slot) {
  Impl& m = *impl_;
  if (!withinCapacity(trail)) return core::failed("course card trail pass: " + std::to_string(trail.a.triangles.size()) + " and " + std::to_string(trail.b.triangles.size()) + " triangles are more than the " + std::to_string(kMaxCourseCardTrailTriangles) + " a buffer takes");
  if (layerScale == 0) return core::failed("course card trail pass: a zero scale");
  m.ensure(layerScale, widthOf(trail.width));
  rhi::Buffer& corners = *m.buffers[slot % m.buffers.size()];
  auto* out = reinterpret_cast<GpuTrailCorner*>(corners.mapped());
  std::size_t at = 0;
  for (const CourseCardTrailBuffer* buffer : {&trail.a, &trail.b}) {
    for (const CourseCardTrailTriangle& t : buffer->triangles) {
      for (const CourseCardTrailVertex& v : t.corners) putCorner(out[at++], v);
    }
  }
  if (!m.cleared) m.clear(cl);
  cl.use(&corners, rhi::UseShaderRead);
  const auto countA = static_cast<std::uint32_t>(trail.a.triangles.size()), countB = static_cast<std::uint32_t>(trail.b.triangles.size());
  m.tick(cl, kBufferA, trail.a.tint, 0, countA, corners);
  m.tick(cl, kBufferB, trail.b.tint, countA, countB, corners);
  m.current = 1 - m.current;
  return core::done();
}

void CourseCardTrailPass::reset() { impl_->cleared = false; }

std::array<std::uint32_t, 2> CourseCardTrailPass::bind(rhi::CommandList& cl, std::uint32_t layerScale, float layerWidth) {
  Impl& m = *impl_;
  m.ensure(layerScale == 0 ? 1 : layerScale, widthOf(layerWidth));
  if (!m.cleared) m.clear(cl);
  std::array<std::uint32_t, 2> indices{};
  for (const std::uint32_t buffer : {kBufferA, kBufferB}) {
    cl.use(&m.picture(buffer, m.current), rhi::UseShaderRead);
    indices[buffer] = m.set->baseIndex() + TRAIL_SLOT_BUFFER + 2 * buffer + m.current;
  }
  return indices;
}

}  // namespace kamata::render
