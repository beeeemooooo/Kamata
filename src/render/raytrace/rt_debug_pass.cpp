#include "render/raytrace/rt_debug_pass.h"

#include <array>
#include <cmath>
#include <cstring>
#include <vector>

#include "render/raytrace/rt_layout.h"

#include "g_rt_debug_cs.h"

namespace kamata::render {

namespace {

constexpr rhi::Layout kLayout = rhi::makeLayout("rt-debug", /*graphics*/ false, {rhi::constantsParam(0, 20)});   // heap base, width, height, mode, the inverse's 16 floats

struct RootWords {
  std::uint32_t heapBase, width, height, mode;
  float inverse[16];
};
static_assert(sizeof(RootWords) == 20 * 4);

std::uint32_t modeOf(RtDebugView view) {
  switch (view) {
    case RtDebugView::Instance: return RT_VIEW_INSTANCE;
    case RtDebugView::Material: return RT_VIEW_MATERIAL;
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
  std::vector<std::shared_ptr<rhi::Texture>> pictures;   // one per frame unit (a view's picture is written by its own frame, which another view's frame may overlap on the GPU)
  unsigned last = 0;                                      // the unit of the last `record`
};

RtDebugPass::RtDebugPass(rhi::Device& device) : impl_(std::make_unique<Impl>(device)) {}
RtDebugPass::~RtDebugPass() = default;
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
  const core::Mat4 inverse = rtInverse(frame.unjitteredViewProjection);
  std::memcpy(words.inverse, &inverse.row[0].x, sizeof words.inverse);
  cl.beginScope(kRtDebugScopeName);
  cl.use(&scene.vertices(), rhi::UseVertex | rhi::UseNonPixelRead);   // (the structure's reads need none; a hit shader that reads the triangles does, and a draw has left the state it needs)
  cl.use(&scene.indices(), rhi::UseIndex | rhi::UseNonPixelRead);
  cl.use(picture.get(), rhi::UseShaderWrite);
  cl.bindLayout(kLayout);
  cl.setConstants(0, &words, 20);
  cl.setPipeline(m.pipeline.get());
  cl.dispatch((width + 7) / 8, (height + 7) / 8, 1);
  cl.endScope();   // (the reader's `use` of the picture is the barrier)
}

}  // namespace kamata::render
