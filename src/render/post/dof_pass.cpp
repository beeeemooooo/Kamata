#include "render/post/dof_pass.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>

#include "render/post/dof_grid.h"
#include "render/post/fullscreen.h"
#include "render/post/post_layout.h"
#include "rhi/error.h"

#include "g_dof_blur_ps.h"
#include "g_dof_down_ps.h"
#include "g_dof_mask_ps.h"
#include "g_dof_up_ps.h"

namespace kamata::render {

namespace {

// dof.hlsl's cbuffer, field for field: the set's base, the two counts and a pad, the bands (a float4 each), the small picture's cell in render pixels and the kernel's step in its texels, and its size.
struct RootBlock {
  std::uint32_t heapBase, farCount, nearCount, pad;
  std::array<float, kDofBandsPerSide> farDepth, nearDepth, farAlpha, nearAlpha;
  float cellX, cellY, stepX, stepY;
  std::uint32_t smallWidth, smallHeight, unusedZ, unusedW;
};
static_assert(sizeof(RootBlock) == 28 * 4 && kDofBandsPerSide == 4, "the cbuffer of dof.hlsl is 28 words, its bands float4");
constexpr std::uint32_t kRootWords = sizeof(RootBlock) / 4;
constexpr rhi::Layout kDofLayout = rhi::makeLayout("dof", /*graphics*/ true, {rhi::constantsParam(0, kRootWords)});
constexpr std::uint32_t kMaxRoundTrips = 7;   // three bits of the shot's options

bool finite(float v) { return std::isfinite(v); }

}  // namespace

struct DofPass::Impl {
  SceneTargets targets;
  std::shared_ptr<rhi::Texture> grid, blurred;   // the picture on the original's grid, and that blurred (made for the zoom 1; a larger zoom uses their top-left texels)
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> mask, down, blur, up;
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
  desc.name = "dof grid";
  m.grid = device.createTexture(desc);
  desc.name = "dof blurred";
  m.blurred = device.createTexture(desc);
  m.set = device.createDescriptorSet(DOF_SLOT_COUNT, "dof");
  // (The colour is a shader resource of the down draw only: the mask and the up draws write it as the render target and read neither slot, which D3D12 allows.)
  m.set->set(DOF_SLOT_COLOUR, targets.colour.get());
  m.set->set(DOF_SLOT_DEPTH, targets.depth.get());
  m.set->set(DOF_SLOT_GRID, m.grid.get());
  m.set->set(DOF_SLOT_BLURRED, m.blurred.get());

  const auto make = [&](const void* code, std::size_t size, const char* name, const rhi::BlendDesc& blend) {
    rhi::GraphicsDesc pipe = fullscreenPipeline(kDofLayout, {name, rhi::ShaderStage::Pixel, code, size});
    pipe.colorFormats[0] = rhi::Format::RGBA16F;
    pipe.blend[0] = blend;
    return device.graphicsPipeline(pipe);
  };
  const rhi::BlendDesc alphaOnly{false, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x8};
  const rhi::BlendDesc plain{false, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0xF};
  // `(blur - picture) * mask + picture` is the colour blend `blur * DestAlpha + picture * (1 - DestAlpha)`; the alpha (the mask) is kept.
  const rhi::BlendDesc byMask{true, rhi::BlendFactor::DestAlpha, rhi::BlendFactor::InvDestAlpha, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x7};
  m.mask = make(g_dof_mask_ps, sizeof g_dof_mask_ps, "dof-mask-ps", alphaOnly);
  m.down = make(g_dof_down_ps, sizeof g_dof_down_ps, "dof-down-ps", plain);
  m.blur = make(g_dof_blur_ps, sizeof g_dof_blur_ps, "dof-blur-ps", plain);
  m.up = make(g_dof_up_ps, sizeof g_dof_up_ps, "dof-up-ps", byMask);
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
  const RootBlock root{m.set->baseIndex(), dof.farCount, dof.nearCount, 0, dof.farDepth, dof.nearDepth, dof.farAlpha, dof.nearAlpha, g.cellX, g.cellY, g.stepX, g.stepY, smallWidth, smallHeight, 0, 0};

  const auto draw = [&](rhi::Texture& target, rhi::Pipeline* pipeline, std::uint32_t w, std::uint32_t h) {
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
  cl.use(m.targets.colour.get(), rhi::UseRenderTarget);
  cl.use(m.targets.depth.get(), rhi::UseShaderRead);
  draw(*m.targets.colour, m.mask.get(), m.targets.width, m.targets.height);
  for (std::uint32_t trip = 0; trip < dof.roundTrips; ++trip) {
    cl.use(m.targets.colour.get(), rhi::UseShaderRead);
    cl.use(m.grid.get(), rhi::UseRenderTarget);
    draw(*m.grid, m.down.get(), smallWidth, smallHeight);
    cl.use(m.grid.get(), rhi::UseShaderRead);
    cl.use(m.blurred.get(), rhi::UseRenderTarget);
    draw(*m.blurred, m.blur.get(), smallWidth, smallHeight);
    cl.use(m.blurred.get(), rhi::UseShaderRead);
    cl.use(m.targets.colour.get(), rhi::UseRenderTarget);
    draw(*m.targets.colour, m.up.get(), m.targets.width, m.targets.height);
  }
  return core::done();
}

}  // namespace kamata::render
