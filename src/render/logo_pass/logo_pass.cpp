#include "render/logo_pass/logo_pass.h"

#include <algorithm>
#include <string>
#include <vector>

#include "render/frontend/screen_draw.h"
#include "render/logo_pass/plan/logo_field.h"
#include "render/logo_pass/detail/logo_glow_draw.h"
#include "render/logo_pass/detail/logo_model_draw.h"
#include "render/logo_pass/logo_layout.h"
#include "render/pass_names.h"
#include "render/picture_resolve/picture_resolve.h"
#include "render/targets/flat_pipeline.h"
#include "rhi/error.h"

#include "g_logo_ps.h"
#include "g_logo_vs.h"

namespace kamata::render {
namespace {

struct DrawRoot {
  std::uint32_t heapBase, firstItem;
  float scaleX, scaleY, pictureWidth, pictureHeight;
};
constexpr rhi::Layout kDrawLayout = rhi::makeLayout("logo", /*graphics*/ true, {rhi::constantsParam(0, sizeof(DrawRoot) / 4), rhi::bufferParam(0)});

// The field's primitives are drawn in the pass that holds the model's depth, and ignore it (the game's sprites are far nearer than the plate).
rhi::GraphicsDesc drawPipeline(Mix mix) {
  rhi::GraphicsDesc d = flatPipeline(kDrawLayout, {"logo-vs", rhi::ShaderStage::Vertex, g_logo_vs, sizeof g_logo_vs}, {"logo-ps", rhi::ShaderStage::Pixel, g_logo_ps, sizeof g_logo_ps});
  d.depthFormat = rhi::Format::D32F;
  d.blend[0] = {true, rhi::BlendFactor::SrcAlpha, mix == Mix::Over ? rhi::BlendFactor::InvSrcAlpha : rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0xF};
  return d;
}

}  // namespace

struct LogoPass::Impl {
  rhi::Device* device = nullptr;
  std::vector<std::shared_ptr<rhi::Texture>> images;
  std::shared_ptr<rhi::Pipeline> pipelines[2];   // by `Mix`
  std::unique_ptr<PictureResolve> resolve;
  std::vector<std::shared_ptr<rhi::Buffer>> buffers;
  // The model's draw, and a depth buffer for the picture's size (the depth of one field's model; cleared with it).
  std::unique_ptr<LogoModelDraw> model;
  std::unique_ptr<LogoGlowDraw> glow;
  std::shared_ptr<rhi::Texture> depth;
  // The pair: the picture the last field was drawn into and the one the next goes to, made for the output height they were last needed at.
  std::uint32_t scale = 0;
  std::shared_ptr<rhi::Texture> pictures[2];
  std::shared_ptr<rhi::DescriptorSet> set;
  unsigned current = 0;          // the picture the next field is drawn into
  bool havePrevious = false;     // the other picture holds a field

  // The pair for the output's height: made again when the output needs another whole multiple of the screen (the earlier pair and its set may still be read by a frame in flight: the device keeps them
  // until the GPU is past this point). The picture drawn next stays the same slot of the pair.
  void ensurePictures(std::uint32_t outputWidth, std::uint32_t outputHeight) {
    const std::uint32_t wanted = pictureScale(outputWidth, outputHeight);
    if (scale == wanted) return;
    for (auto& picture : pictures) {
      if (picture) device->retire(picture);
    }
    if (depth) device->retire(depth);
    if (set) device->retire(set);
    pictures[0] = device->createTexture(pictureDesc(wanted, "logo picture 0"));
    pictures[1] = device->createTexture(pictureDesc(wanted, "logo picture 1"));
    rhi::TextureDesc d = pictureDesc(wanted, "logo depth");
    d.fmt = rhi::Format::D32F;
    d.usage = rhi::UseDepthStencil;
    depth = device->createTexture(d);
    set = device->createDescriptorSet(LOGO_SLOT_IMAGE + static_cast<std::uint32_t>(std::max<std::size_t>(images.size(), 1)), "logo");
    set->set(LOGO_SLOT_PICTURE, pictures[0].get());
    set->set(LOGO_SLOT_PICTURE + 1, pictures[1].get());
    for (std::size_t i = 0; i < images.size(); ++i) set->set(LOGO_SLOT_IMAGE + static_cast<std::uint32_t>(i), images[i].get());
    scale = wanted;
    havePrevious = false;
  }

  // The field's primitives into the pass begun.
  void recordRuns(rhi::CommandList& cl, const LogoField& field, rhi::Buffer& buffer, const rhi::Texture& target) {
    cl.bindLayout(kDrawLayout);
    cl.setViewport({0.0f, 0.0f, static_cast<float>(target.width()), static_cast<float>(target.height())});
    cl.setScissor({0, 0, static_cast<std::int32_t>(target.width()), static_cast<std::int32_t>(target.height())});
    cl.setBuffer(0, &buffer);
    const float scaleX = static_cast<float>(scale), scaleY = static_cast<float>(scale * kLogoRowsPerLine);
    for (const Run& run : field.runs) {
      cl.setPipeline(pipelines[static_cast<std::size_t>(run.mix)].get());
      const DrawRoot root{set->baseIndex(), run.first, scaleX, scaleY, static_cast<float>(target.width()), static_cast<float>(target.height())};
      cl.setConstants(0, &root, sizeof root / 4);
      cl.draw(6, 0, run.count);
    }
  }

  // The field into the picture being drawn, in the game's order (docs/behaviour/render-logo.md 2): cleared to black with alpha 0, the model's base list, the glow, the model's environment list, the rest.
  void recordField(rhi::CommandList& cl, const LogoField& field, rhi::Buffer& buffer, const LogoDraw& draw) {
    rhi::Texture& target = *pictures[current];
    cl.use(&target, rhi::UseRenderTarget);
    cl.use(depth.get(), rhi::UseDepthStencil);
    cl.use(&buffer, rhi::UseShaderRead);
    rhi::PassDesc pass;
    pass.colors[0] = {&target, rhi::PassDesc::Clear, {0.0f, 0.0f, 0.0f, 0.0f}};
    pass.depth = depth.get();
    pass.depthLoad = rhi::PassDesc::Clear;
    pass.clearDepth = 0.0f;   // reversed: the far plane
    cl.beginPass(pass);
    model->recordBase(cl, draw, set->baseIndex(), scale, target);
    if (draw.feedbackAlpha > 0) glow->record(cl, set->baseIndex(), LOGO_SLOT_PICTURE + (1 - current), scale, std::min<std::uint32_t>(draw.feedbackAlpha, 255), target);
    model->recordEnvironment(cl, draw, set->baseIndex(), scale, target);
    recordRuns(cl, field, buffer, target);
    cl.endPass();
  }

  // The picture `shown` (0 or 1) of the pair to the output, 4:3 and centred.
  void recordResolve(rhi::CommandList& cl, rhi::Texture& output, unsigned shown) { resolve->record(cl, *pictures[shown], set->baseIndex() + LOGO_SLOT_PICTURE + shown, output); }
};

LogoPass::LogoPass(rhi::Device& device, std::span<const PictureView> images, const LogoModel& model, std::uint32_t framesInFlight) : impl_(std::make_unique<Impl>()) {
  Impl& m = *impl_;
  m.device = &device;
  if (framesInFlight == 0) rhi::fail(rhi::kLimitExceeded, "logo pass: no frame in flight", __FILE__, __LINE__);
  m.images = uploadPictures(device, images, "logo image");
  m.model = std::make_unique<LogoModelDraw>(device, model, static_cast<std::uint32_t>(images.size()));
  m.glow = std::make_unique<LogoGlowDraw>(device);
  for (const Mix mix : {Mix::Over, Mix::Add}) m.pipelines[static_cast<std::size_t>(mix)] = device.graphicsPipeline(drawPipeline(mix));
  m.resolve = std::make_unique<PictureResolve>(device);
  for (std::uint32_t f = 0; f < framesInFlight; ++f) {
    rhi::BufferDesc d;
    d.bytes = std::uint64_t{kMaxLogoPrims} * sizeof(GpuPrim);
    d.mem = rhi::Memory::Upload;
    d.usage = rhi::UseShaderRead;
    d.stride = sizeof(GpuPrim);
    d.name = "logo prims";
    m.buffers.push_back(device.createBuffer(d));
  }
}

LogoPass::~LogoPass() = default;

void LogoPass::restart() { impl_->havePrevious = false; }

void LogoPass::releasePictures() {
  Impl& m = *impl_;
  for (auto& picture : m.pictures) {
    if (picture) m.device->retire(picture);
    picture.reset();
  }
  if (m.depth) m.device->retire(m.depth);
  if (m.set) m.device->retire(m.set);
  m.depth.reset();
  m.set.reset();
  m.scale = 0;   // (the next field makes the pair: `ensurePictures`)
  m.havePrevious = false;
}

bool LogoPass::holdsField() const { return impl_->havePrevious; }

core::Status LogoPass::record(rhi::CommandList& cl, const LogoDraw& draw, rhi::Texture& output, std::uint32_t slot) {
  Impl& m = *impl_;
  if (output.desc().fmt != rhi::Format::RGBA8Unorm) return core::failed("logo pass: the output is not RGBA8");
  const auto field = buildLogoField(draw, static_cast<std::uint32_t>(m.images.size()));
  if (!field.ok()) return core::failed("logo pass: " + field.error);
  m.ensurePictures(output.width(), output.height());

  rhi::Buffer& buffer = *m.buffers[slot % m.buffers.size()];
  std::copy(field.value.prims.begin(), field.value.prims.end(), reinterpret_cast<GpuPrim*>(buffer.mapped()));
  cl.beginScope(kLogoPassName);
  rhi::Texture& before = *m.pictures[1 - m.current];
  if (!m.havePrevious) {   // nothing before the first field: black (and the alpha the chip's cleared picture has)
    cl.use(&before, rhi::UseRenderTarget);
    cl.beginPass({{{&before, rhi::PassDesc::Clear, {0.0f, 0.0f, 0.0f, 0.0f}}}});
    cl.endPass();
  }
  cl.use(&before, rhi::UseShaderRead);
  m.recordField(cl, field.value, buffer, draw);
  m.recordResolve(cl, output, m.current);
  cl.endScope();
  m.current = 1 - m.current;   // the next field's feedback reads this one
  m.havePrevious = true;
  return core::done();
}

core::Status LogoPass::show(rhi::CommandList& cl, rhi::Texture& output) {
  Impl& m = *impl_;
  if (!m.havePrevious) return core::failed("logo pass: no field has been drawn to show");
  if (output.desc().fmt != rhi::Format::RGBA8Unorm) return core::failed("logo pass: the output is not RGBA8");
  // The pair stays as it was made, whatever the output's size now is (a resized window between two ticks): the resample takes the picture's own size, and the next field makes the pair again.
  cl.beginScope(kLogoPassName);
  m.recordResolve(cl, output, 1 - m.current);   // the field drawn last is the one the next field's feedback will read
  cl.endScope();
  return core::done();
}

}  // namespace kamata::render
