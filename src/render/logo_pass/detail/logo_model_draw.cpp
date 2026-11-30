#include "render/logo_pass/detail/logo_model_draw.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "render/logo_pass/logo_layout.h"
#include "render/logo_pass/plan/logo_glow.h"
#include "rhi/error.h"

#include "g_logo_model_base_ps.h"
#include "g_logo_model_environment_ps.h"
#include "g_logo_model_vs.h"

namespace kamata::render {
namespace {

// logo_model.hlsl's root constants.
struct ModelRoot {
  std::uint32_t heapBase, firstVertex, image, padding;
  float sine, cosine, translateY, translateZ;
  float scaleX, scaleY, pictureWidth, pictureHeight;
  float focal, yScale, cameraZ;
  std::uint32_t ambientWeight;
};
static_assert(sizeof(ModelRoot) == LOGO_MODEL_ROOT_WORDS * sizeof(std::uint32_t), "the shader's root constants");
static_assert(sizeof(LogoModelVertex) == LOGO_MODEL_VERTEX_BYTES, "the shader's vertex");
static_assert(LOGO_FIELD_CENTRE_X == kLogoWidth / 2 && LOGO_FIELD_CENTRE_Y == kLogoHeight / 2, "the projection counts from the middle of the field");

constexpr rhi::Layout kModelLayout = rhi::makeLayout("logo-model", /*graphics*/ true, {rhi::constantsParam(0, sizeof(ModelRoot) / 4), rhi::bufferParam(0)});

// Both lists test the plate's depth (reversed: nearer is greater) in the picture's own depth buffer. The base one lays black over the plate (ALPHA 0x44 at alpha 0x80: the colour is replaced and the alpha
// channel is 0x80) and writes the depth; the environment one adds the sphere's picture at the ambient colour (ALPHA 0x68: `Cs + Cd`, the fixed alpha 0x80 is one) and writes the texel's alpha, with no depth write.
rhi::GraphicsDesc modelPipeline(bool base) {   // the base list or the environment list
  rhi::GraphicsDesc d;
  d.layout = &kModelLayout;
  d.vs = {"logo-model-vs", rhi::ShaderStage::Vertex, g_logo_model_vs, sizeof g_logo_model_vs};
  d.ps = base ? rhi::ShaderRef{"logo-model-base-ps", rhi::ShaderStage::Pixel, g_logo_model_base_ps, sizeof g_logo_model_base_ps}
              : rhi::ShaderRef{"logo-model-environment-ps", rhi::ShaderStage::Pixel, g_logo_model_environment_ps, sizeof g_logo_model_environment_ps};
  d.depthFormat = rhi::Format::D32F;
  d.depthStencil.depthTest = true;
  d.depthStencil.depthWrite = base;
  d.depthStencil.depthFunc = rhi::Compare::GreaterEqual;
  d.raster.cull = rhi::CullMode::None;   // the depth decides: a thin plate with bevels, seen from either side as it turns
  d.colorFormats[0] = rhi::Format::RGBA8Unorm;
  if (!base) d.blend[0] = {true, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0xF};
  return d;
}

}  // namespace

LogoModelDraw::LogoModelDraw(rhi::Device& device, const LogoModel& model, std::uint32_t imageCount) : parts_(model.parts), scene_(model.scene), environmentImage_(model.environmentImage) {
  if (!ambientWeight(model.scene.ambient, ambientWeight_)) rhi::fail(rhi::kLimitExceeded, "logo pass: the model's ambient colour is not a whole weight over 0x80", __FILE__, __LINE__);
  if (model.environmentImage >= imageCount) rhi::fail(rhi::kLimitExceeded, "logo pass: the model's sphere picture is not one of the images", __FILE__, __LINE__);
  for (const LogoModelPart& part : model.parts) {
    if (part.first + part.count > model.vertices.size() || part.environmentCount > part.count) rhi::fail(rhi::kLimitExceeded, "logo pass: a part of the model lies outside its vertices", __FILE__, __LINE__);
  }
  rhi::BufferDesc d;
  d.bytes = std::max<std::uint64_t>(std::uint64_t{model.vertices.size()} * sizeof(LogoModelVertex), sizeof(LogoModelVertex));
  d.mem = rhi::Memory::Upload;
  d.usage = rhi::UseShaderRead;
  d.stride = sizeof(LogoModelVertex);
  d.name = "logo model";
  vertices_ = device.createBuffer(d);
  std::copy(model.vertices.begin(), model.vertices.end(), reinterpret_cast<LogoModelVertex*>(vertices_->mapped()));
  base_ = device.graphicsPipeline(modelPipeline(true));
  environment_ = device.graphicsPipeline(modelPipeline(false));
}

void LogoModelDraw::record(rhi::CommandList& cl, const LogoDraw& draw, std::uint32_t heapBase, std::uint32_t scale, const rhi::Texture& target, List list) {
  const bool base = list == List::Base;
  cl.bindLayout(kModelLayout);
  cl.setViewport({0.0f, 0.0f, static_cast<float>(target.width()), static_cast<float>(target.height())});
  cl.setScissor({0, 0, static_cast<std::int32_t>(target.width()), static_cast<std::int32_t>(target.height())});
  cl.setBuffer(0, vertices_.get());
  ModelRoot root{};
  root.heapBase = heapBase, root.image = LOGO_SLOT_IMAGE + environmentImage_;
  root.scaleX = static_cast<float>(scale), root.scaleY = static_cast<float>(scale * kLogoRowsPerLine);
  root.pictureWidth = static_cast<float>(target.width()), root.pictureHeight = static_cast<float>(target.height());
  root.focal = scene_.focal, root.yScale = scene_.yScale, root.cameraZ = scene_.cameraZ, root.ambientWeight = ambientWeight_;
  cl.setPipeline((base ? base_ : environment_).get());
  for (std::size_t i = 0; i < kLogoParts; ++i) {
    if (!draw.parts[i].draw) continue;
    // The pose's sine and cosine are the host's (ours): the game's routine `0x2CA7C0` builds the matrix, and the picture is compared by measurement.
    root.sine = std::sin(draw.parts[i].rotationX), root.cosine = std::cos(draw.parts[i].rotationX);
    root.translateY = draw.parts[i].translationY, root.translateZ = draw.parts[i].translationZ;
    root.firstVertex = parts_[i].first;
    cl.setConstants(0, &root, sizeof root / 4);
    cl.draw(base ? parts_[i].count : parts_[i].environmentCount, 0);
  }
}

void LogoModelDraw::recordBase(rhi::CommandList& cl, const LogoDraw& draw, std::uint32_t heapBase, std::uint32_t scale, const rhi::Texture& target) { record(cl, draw, heapBase, scale, target, List::Base); }

void LogoModelDraw::recordEnvironment(rhi::CommandList& cl, const LogoDraw& draw, std::uint32_t heapBase, std::uint32_t scale, const rhi::Texture& target) { record(cl, draw, heapBase, scale, target, List::Environment); }

}  // namespace kamata::render
