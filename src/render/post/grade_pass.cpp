#include "render/post/grade_pass.h"

#include <cmath>

#include "render/post/fullscreen.h"
#include "render/post/post_layout.h"
#include "rhi/error.h"

#include "g_grade_copy_ps.h"
#include "g_grade_ps.h"

namespace kamata::render {

namespace {

// grade.hlsl's cbuffer, field for field.
struct RootBlock {
  std::uint32_t heapBase, curveOn;
  float curveA, curveB;
  core::Vec4 mix0, mix1, mix2;
  float flashAdd, flashMix, pad0, pad1;
};
constexpr std::uint32_t kRootWords = sizeof(RootBlock) / 4;
static_assert(sizeof(RootBlock) == 20 * 4, "the cbuffer of grade.hlsl is 20 words");
constexpr rhi::Layout kGradeLayout = rhi::makeLayout("grade", /*graphics*/ true, {rhi::constantsParam(0, kRootWords)});

bool finite(const core::Vec4& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

}  // namespace

struct GradePass::Impl {
  SceneTargets targets;
  std::shared_ptr<rhi::Texture> scratch;
  std::shared_ptr<rhi::DescriptorSet> set;
  std::shared_ptr<rhi::Pipeline> grade, copy;
};

GradePass::GradePass(rhi::Device& device, const SceneTargets& targets) : impl_(std::make_unique<Impl>()) {
  if (const char* problem = sceneTargetsProblem(targets)) rhi::fail(rhi::kLimitExceeded, problem, __FILE__, __LINE__);
  Impl& m = *impl_;
  m.targets = targets;
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA16F;
  desc.w = targets.width;
  desc.h = targets.height;
  desc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  desc.name = "grade scratch";
  m.scratch = device.createTexture(desc);
  m.set = device.createDescriptorSet(GRADE_SLOT_SCRATCH + 1, "grade");
  m.set->set(GRADE_SLOT_COLOUR, targets.colour.get());
  m.set->set(GRADE_SLOT_SCRATCH, m.scratch.get());
  const auto make = [&](const void* code, std::size_t size, const char* name, std::uint8_t writeMask) {
    rhi::GraphicsDesc pipe = fullscreenPipeline(kGradeLayout, {name, rhi::ShaderStage::Pixel, code, size});
    pipe.colorFormats[0] = rhi::Format::RGBA16F;
    pipe.blend[0] = {false, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, writeMask};
    return device.graphicsPipeline(pipe);
  };
  m.grade = make(g_grade_ps, sizeof g_grade_ps, "grade-ps", 0xF);
  m.copy = make(g_grade_copy_ps, sizeof g_grade_copy_ps, "grade-copy-ps", 0x7);   // the colour only: the alpha (the depth of field's mask comes later) stays
}

GradePass::~GradePass() = default;

core::Status GradePass::record(rhi::CommandList& cl, const ColourGrade& grade) {
  Impl& m = *impl_;
  if (!grade.on) return core::done();
  if (!std::isfinite(grade.curveA) || !std::isfinite(grade.curveB) || !finite(grade.mix[0]) || !finite(grade.mix[1]) || !finite(grade.mix[2]) || !std::isfinite(grade.flashAdd) || !std::isfinite(grade.flashMix)) return core::failed("the colour grade has a number that is not finite");
  const RootBlock root{m.set->baseIndex(), grade.curve ? 1u : 0u, grade.curveA, grade.curveB, grade.mix[0], grade.mix[1], grade.mix[2], grade.flashAdd, grade.flashMix, 0.0f, 0.0f};
  const float width = static_cast<float>(m.targets.width), height = static_cast<float>(m.targets.height);
  const auto draw = [&](rhi::Texture& target, rhi::Pipeline* pipeline) {
    rhi::PassDesc pass;
    pass.colors[0] = {&target, rhi::PassDesc::Keep, {}};
    cl.beginPass(pass);
    cl.bindLayout(kGradeLayout);
    cl.setPipeline(pipeline);
    cl.setViewport({0.0f, 0.0f, width, height});
    cl.setScissor({0, 0, static_cast<std::int32_t>(m.targets.width), static_cast<std::int32_t>(m.targets.height)});
    cl.setConstants(0, &root, kRootWords);
    cl.draw(3, 0);
    cl.endPass();
  };
  cl.use(m.targets.colour.get(), rhi::UseShaderRead);
  cl.use(m.scratch.get(), rhi::UseRenderTarget);
  draw(*m.scratch, m.grade.get());
  cl.use(m.scratch.get(), rhi::UseShaderRead);
  cl.use(m.targets.colour.get(), rhi::UseRenderTarget);
  draw(*m.targets.colour, m.copy.get());
  return core::done();
}

}  // namespace kamata::render
