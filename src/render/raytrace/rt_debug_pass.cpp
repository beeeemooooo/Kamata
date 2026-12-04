#include "render/raytrace/rt_debug_pass.h"

#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "render/raytrace/rt_layout.h"

#include "g_rt_debug_cs.h"

namespace kamata::render {

namespace {

constexpr rhi::Layout kLayout = rhi::makeLayout("rt-debug", /*graphics*/ false, {rhi::constantsParam(0, 22)});   // heap base, width, height, mode, the inverse's 16 floats, the palette's heap index and size

struct RootWords {
  std::uint32_t heapBase, width, height, mode;
  float inverse[16];
  std::uint32_t paletteBase, paletteCount;
};
static_assert(sizeof(RootWords) == 22 * 4);

std::uint32_t modeOf(RtDebugView view) {
  switch (view) {
    case RtDebugView::Instance: return RT_VIEW_INSTANCE;
    case RtDebugView::Material: return RT_VIEW_MATERIAL;
    case RtDebugView::Classes: return RT_VIEW_CLASS;
    case RtDebugView::Distance:
    case RtDebugView::None: break;
  }
  return RT_VIEW_DISTANCE;
}

}  // namespace

struct RtDebugPass::Impl {
  explicit Impl(rhi::Device& d) : device(d) {
    const rhi::ShaderRef cs{"rt-debug-cs", rhi::ShaderStage::Compute, g_rt_debug_cs, sizeof g_rt_debug_cs};
    pipeline = d.computePipeline(kLayout, cs);
  }
  rhi::Device& device;
  std::shared_ptr<rhi::Pipeline> pipeline;
  std::shared_ptr<rhi::Buffer> palette;                   // the Classes view's colours per material (made by `setMaterialPalette`, never otherwise)
  std::shared_ptr<rhi::DescriptorSet> paletteSet;
  std::uint32_t paletteCount = 0;
  std::vector<std::shared_ptr<rhi::Texture>> pictures;   // one per frame unit (a view's picture is written by its own frame, which another view's frame may overlap on the GPU)
  unsigned last = 0;                                      // the unit of the last `record`
};

RtDebugPass::RtDebugPass(rhi::Device& device) : impl_(std::make_unique<Impl>(device)) {}
RtDebugPass::~RtDebugPass() = default;
void RtDebugPass::setMaterialPalette(std::vector<std::uint32_t> palette) {
  Impl& m = *impl_;
  if (m.palette) m.device.retire(std::move(m.palette), m.device.mark());
  if (m.paletteSet) m.device.retire(std::move(m.paletteSet), m.device.mark());
  m.paletteCount = static_cast<std::uint32_t>(palette.size());
  if (palette.empty()) return;
  rhi::BufferDesc d;
  d.bytes = std::uint64_t{m.paletteCount} * 4;
  d.mem = rhi::Memory::Upload;
  d.stride = 4;
  d.name = "rt debug material palette";
  m.palette = m.device.createBuffer(d);
  std::memcpy(m.palette->mapped(), palette.data(), d.bytes);
  m.paletteSet = m.device.createDescriptorSet(1, "rt debug palette");
  m.paletteSet->setBuffer(0, m.palette.get(), m.paletteCount, 4);
}

std::shared_ptr<rhi::Texture> RtDebugPass::picture() const { return impl_->last < impl_->pictures.size() ? impl_->pictures[impl_->last] : nullptr; }

core::Mat4 rtInverse(const core::Mat4& m) {
  double a[4][8] = {};
  const float* in = &m.row[0].x;
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) a[r][c] = static_cast<double>(in[r * 4 + c]);
    a[r][4 + r] = 1.0;
  }
  for (int col = 0; col < 4; ++col) {   // Gauss-Jordan with partial pivoting
    int pivot = col;
    for (int r = col + 1; r < 4; ++r) {
      if (std::fabs(a[r][col]) > std::fabs(a[pivot][col])) pivot = r;
    }
    if (std::fabs(a[pivot][col]) < 1e-300) return core::Mat4{};
    if (pivot != col) {
      for (int c = 0; c < 8; ++c) std::swap(a[pivot][c], a[col][c]);
    }
    const double scale = 1.0 / a[col][col];
    for (int c = 0; c < 8; ++c) a[col][c] *= scale;
    for (int r = 0; r < 4; ++r) {
      if (r == col) continue;
      const double factor = a[r][col];
      for (int c = 0; c < 8; ++c) a[r][c] -= factor * a[col][c];
    }
  }
  core::Mat4 out;
  float* o = &out.row[0].x;
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) o[r * 4 + c] = static_cast<float>(a[r][4 + c]);
  }
  return out;
}

void RtDebugPass::record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, const FrameConstants& frame, RtDebugView view, std::uint32_t width, std::uint32_t height) {
  Impl& m = *impl_;
  if (m.pictures.size() < scene.units()) m.pictures.resize(scene.units());
  std::shared_ptr<rhi::Texture>& picture = m.pictures[unit];
  if (!picture || picture->desc().w != width || picture->desc().h != height) {
    rhi::TextureDesc d;
    d.fmt = rhi::Format::RGBA8Unorm;
    d.w = width;
    d.h = height;
    d.usage = rhi::UseShaderWrite | rhi::UseCopySrc;
    d.name = "rt debug";
    if (picture) m.device.retire(std::move(picture), m.device.mark());   // (the GPU may still write the old picture: it is freed after the lists submitted so far)
    picture = m.device.createTexture(d);
  }
  m.last = unit;
  rhi::DescriptorSet& set = scene.set(unit);
  set.set(RT_SLOT_DEBUG, picture.get(), {}, true);
  RootWords words{};
  words.heapBase = set.baseIndex();
  words.width = width;
  words.height = height;
  words.mode = modeOf(view);
  words.paletteBase = m.paletteSet ? m.paletteSet->baseIndex() : 0;
  words.paletteCount = view == RtDebugView::Classes ? m.paletteCount : 0;
  const core::Mat4 inverse = rtInverse(frame.unjitteredViewProjection);
  std::memcpy(words.inverse, &inverse.row[0].x, sizeof words.inverse);
  cl.beginScope(kRtDebugScopeName);
  cl.use(&scene.vertices(), rhi::UseVertex | rhi::UseNonPixelRead);   // (the structure's reads need none; a hit shader that reads the triangles does, and a draw has left the state it needs)
  cl.use(&scene.indices(), rhi::UseIndex | rhi::UseNonPixelRead);
  cl.use(picture.get(), rhi::UseShaderWrite);
  cl.bindLayout(kLayout);
  cl.setConstants(0, &words, 22);
  cl.setPipeline(m.pipeline.get());
  cl.dispatch((width + 7) / 8, (height + 7) / 8, 1);
  cl.endScope();   // (the reader's `use` of the picture is the barrier)
}

}  // namespace kamata::render
