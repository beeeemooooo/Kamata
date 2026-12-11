#include "render/post/dof_pass.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>

#include "render/post/dof_fold_layout.h"
#include "render/post/dof_grid.h"
#include "render/post/fullscreen.h"
#include "rhi/error.h"

#include "g_dof_fold_band_ps.h"
#include "g_dof_fold_blur_ps.h"
#include "g_dof_fold_down_ps.h"
#include "g_dof_fold_ps.h"
#include "g_dof_fold_up_ps.h"

namespace kamata::render {

namespace {

// dof_fold.hlsl's cbuffer, field for field: the set's base, the two counts, the trip, the bands (a float4 each), the small picture's cell in render pixels and the kernel's step in its texels, its size,
// and two slots (dof_fold.hlsl's names are `gTrip`, `gSmall.z` and `gSmall.w`).
struct RootBlock {
  std::uint32_t heapBase, farCount, nearCount;
  std::uint32_t trip;   // fold_ps: the trip whose mean is worked out (1 on); fold_band_ps and fold_up_ps: the number of trips
  std::array<float, kDofBandsPerSide> farDepth, nearDepth, farAlpha, nearAlpha;
  float cellX, cellY, stepX, stepY;
  std::uint32_t smallWidth, smallHeight;
  std::uint32_t reads;  // the slot the draw reads (fold_blur_ps: the grid it blurs; fold_ps: the trip before's mean)
  std::uint32_t band;   // fold_band_ps's band (1 to 8)
};
static_assert(sizeof(RootBlock) == 28 * 4 && kDofBandsPerSide == 4, "the cbuffer of dof_fold.hlsl is 28 words, its bands float4");
constexpr std::uint32_t kRootWords = sizeof(RootBlock) / 4;
constexpr rhi::Layout kDofLayout = rhi::makeLayout("dof", /*graphics*/ true, {rhi::constantsParam(0, kRootWords)});
constexpr std::uint32_t kMaxRoundTrips = 7;   // three bits of the shot's options
static_assert(kMaxRoundTrips == DOF_FOLD_MOST_TRIPS && DOF_FOLD_SLOT_BLURRED + DOF_FOLD_MOST_TRIPS == DOF_FOLD_SLOT_BAND && 2 * kDofBandsPerSide == DOF_FOLD_BANDS && DOF_FOLD_SLOT_BAND + DOF_FOLD_BANDS == DOF_FOLD_SLOT_COUNT,
              "dof_fold_layout.h has a blurred grid for each round trip and a sum for each band");

bool finite(float v) { return std::isfinite(v); }

}  // namespace

// The round trips folded onto the grid (dof_fold.hlsl, depth-of-field.md 4.1): the picture read once and written once whatever the trips. `grid` is the first trip's mean (its alpha the cell's one mask), `means` the
// later trips' in turn, `trips[i]` trip i's blurred grid, `bands` the trips' sum for the pixels of each band.
struct DofPass::Impl {
  SceneTargets targets;
  std::shared_ptr<rhi::Texture> grid;   // made for the zoom 1, as the other grid pictures (a larger zoom uses their top-left texels)
  std::shared_ptr<rhi::DescriptorSet> set;
  std::array<std::shared_ptr<rhi::Texture>, 2> means;
  std::array<std::shared_ptr<rhi::Texture>, kMaxRoundTrips> trips;
  std::array<std::shared_ptr<rhi::Texture>, 2 * kDofBandsPerSide> bands;
  std::shared_ptr<rhi::Pipeline> down, blur, fold, band, up;
};

DofPass::DofPass(rhi::Device& device, const SceneTargets& targets) : impl_(std::make_unique<Impl>()) {
  if (const char* problem = sceneTargetsProblem(targets)) rhi::fail(rhi::kLimitExceeded, problem, __FILE__, __LINE__);
  Impl& m = *impl_;
  m.targets = targets;
  // The grid pictures are made for the zoom 1, the largest grid the record can ask for (a larger zoom has larger cells, fewer texels: dof_grid.h).
  const DofGrid largest = dofGridOf(targets.width, targets.height, 1.0f);
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA16F;
  desc.w = largest.width;
  desc.h = largest.height;
  desc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  const auto texture = [&](const char* name) {
    desc.name = name;
    return device.createTexture(desc);
  };
  m.set = device.createDescriptorSet(DOF_FOLD_SLOT_COUNT, "dof");
  m.set->set(DOF_FOLD_SLOT_COLOUR, targets.colour.get());
  m.set->set(DOF_FOLD_SLOT_DEPTH, targets.depth.get());
  m.grid = texture("dof grid");
  m.set->set(DOF_FOLD_SLOT_DOWN, m.grid.get());
  for (std::size_t i = 0; i < m.means.size(); ++i) {
    m.means[i] = texture("dof mean");
    m.set->set(DOF_FOLD_SLOT_MEAN + static_cast<std::uint32_t>(i), m.means[i].get());
  }
  for (std::size_t i = 0; i < m.trips.size(); ++i) {
    m.trips[i] = texture(i == 0 ? "dof blurred" : "dof blurred trip");
    m.set->set(DOF_FOLD_SLOT_BLURRED + static_cast<std::uint32_t>(i), m.trips[i].get());
  }
  for (std::size_t i = 0; i < m.bands.size(); ++i) {
    m.bands[i] = texture("dof band sum");
    m.set->set(DOF_FOLD_SLOT_BAND + static_cast<std::uint32_t>(i), m.bands[i].get());
  }

  const auto make = [&](const void* code, std::size_t size, const char* name, const rhi::BlendDesc& blend) {
    rhi::GraphicsDesc pipe = fullscreenPipeline(kDofLayout, {name, rhi::ShaderStage::Pixel, code, size});
    pipe.colorFormats[0] = rhi::Format::RGBA16F;
    pipe.blend[0] = blend;
    return device.graphicsPipeline(pipe);
  };
  const rhi::BlendDesc plain{false, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0xF};
  m.down = make(g_dof_fold_down_ps, sizeof g_dof_fold_down_ps, "dof-fold-down-ps", plain);
  m.blur = make(g_dof_fold_blur_ps, sizeof g_dof_fold_blur_ps, "dof-fold-blur-ps", plain);
  m.fold = make(g_dof_fold_ps, sizeof g_dof_fold_ps, "dof-fold-ps", plain);
  m.band = make(g_dof_fold_band_ps, sizeof g_dof_fold_band_ps, "dof-fold-band-ps", plain);
  // P_N = S + P0 (1 - m)^N: the draw's colour plus the picture times the draw's alpha; that alpha written.
  const rhi::BlendDesc plusKept{true, rhi::BlendFactor::One, rhi::BlendFactor::SrcAlpha, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0xF};
  m.up = make(g_dof_fold_up_ps, sizeof g_dof_fold_up_ps, "dof-fold-up-ps", plusKept);
}

DofPass::~DofPass() = default;

core::Status DofPass::record(rhi::CommandList& cl, const DepthOfField& dof) {
  Impl& m = *impl_;
  if (dof.roundTrips == 0) return core::done();
  if (dof.roundTrips > kMaxRoundTrips) return core::failed("the depth of field has " + std::to_string(dof.roundTrips) + " round trips, over the " + std::to_string(kMaxRoundTrips) + " the original makes");
  if (dof.farCount > kDofBandsPerSide || dof.nearCount > kDofBandsPerSide) return core::failed("the depth of field has more than " + std::to_string(kDofBandsPerSide) + " bands on a side");
  for (std::size_t i = 0; i < kDofBandsPerSide; ++i) {
    if (!finite(dof.farDepth[i]) || !finite(dof.nearDepth[i]) || !finite(dof.farAlpha[i]) || !finite(dof.nearAlpha[i])) return core::failed("the depth of field has a depth or an alpha that is not a number");
  }
  if (!(dof.scale >= 1.0f && dof.scale <= 4.0f)) return core::failed("the depth of field's scale is outside 1 to 4 (the screen fill's zoom)");
  const DofGrid g = dofGridOf(m.targets.width, m.targets.height, dof.scale);   // the original's pixel, enlarged with a filled picture
  if (g.width > m.grid->width() || g.height > m.grid->height()) return core::failed("the depth of field's grid is larger than the one made for the zoom 1");   // cannot happen: a zoom of 1 or more
  const std::uint32_t smallWidth = g.width, smallHeight = g.height;
  RootBlock root{m.set->baseIndex(), dof.farCount, dof.nearCount, 0, dof.farDepth, dof.nearDepth, dof.farAlpha, dof.nearAlpha, g.cellX, g.cellY, g.stepX, g.stepY, smallWidth, smallHeight, 0, 0};

  const auto draw = [&](rhi::Texture& target, rhi::Pipeline* pipeline, std::uint32_t w, std::uint32_t h, std::uint32_t trip, std::uint32_t reads, std::uint32_t band = 0) {
    root.trip = trip;
    root.reads = reads;
    root.band = band;
    rhi::PassDesc pass;
    pass.colors[0] = {&target, rhi::PassDesc::Keep, {}};
    cl.beginPass(pass);
    cl.bindLayout(kDofLayout);
    cl.setPipeline(pipeline);
    cl.setViewport({0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h)});
    cl.setScissor({0, 0, static_cast<std::int32_t>(w), static_cast<std::int32_t>(h)});
    cl.setConstants(0, &root, kRootWords);
    cl.draw(3, 0);
    cl.endPass();
  };
  cl.use(m.targets.colour.get(), rhi::UseShaderRead);
  cl.use(m.targets.depth.get(), rhi::UseShaderRead);
  cl.use(m.grid.get(), rhi::UseRenderTarget);
  draw(*m.grid, m.down.get(), smallWidth, smallHeight, 0, 0);
  cl.use(m.grid.get(), rhi::UseShaderRead);
  for (std::uint32_t trip = 0; trip < dof.roundTrips; ++trip) {
    std::uint32_t mean = DOF_FOLD_SLOT_DOWN;   // the slot of this trip's mean
    if (trip > 0) {
      rhi::Texture& into = *m.means[(trip - 1) & 1];
      cl.use(&into, rhi::UseRenderTarget);
      draw(into, m.fold.get(), smallWidth, smallHeight, trip, trip == 1 ? DOF_FOLD_SLOT_DOWN : DOF_FOLD_SLOT_MEAN + ((trip - 2) & 1));
      cl.use(&into, rhi::UseShaderRead);
      mean = DOF_FOLD_SLOT_MEAN + ((trip - 1) & 1);
    }
    cl.use(m.trips[trip].get(), rhi::UseRenderTarget);
    draw(*m.trips[trip], m.blur.get(), smallWidth, smallHeight, trip, mean);
    cl.use(m.trips[trip].get(), rhi::UseShaderRead);
  }
  for (std::uint32_t band = 1; band <= 2 * kDofBandsPerSide; ++band) {
    if (band <= kDofBandsPerSide ? band > dof.farCount : band - kDofBandsPerSide > dof.nearCount) continue;   // (a band the record does not have: no pixel reads its sum)
    rhi::Texture& into = *m.bands[band - 1];
    cl.use(&into, rhi::UseRenderTarget);
    draw(into, m.band.get(), smallWidth, smallHeight, dof.roundTrips, 0, band);
    cl.use(&into, rhi::UseShaderRead);
  }
  cl.use(m.targets.colour.get(), rhi::UseRenderTarget);
  draw(*m.targets.colour, m.up.get(), m.targets.width, m.targets.height, dof.roundTrips, 0);
  return core::done();
}

}  // namespace kamata::render
