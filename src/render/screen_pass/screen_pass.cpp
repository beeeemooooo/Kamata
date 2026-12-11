#include "render/screen_pass/screen_pass.h"

#include <algorithm>
#include <vector>

#include "render/pass_names.h"
#include "render/picture_resolve/picture_resolve.h"
#include "render/screen_pass/detail/screen_quads.h"
#include "render/screen_pass/screen_layout.h"
#include "render/targets/flat_pipeline.h"
#include "render/targets/picture_upload.h"
#include "rhi/error.h"

#include "g_screen_ps.h"
#include "g_screen_vs.h"

namespace kamata::render {
namespace {

struct DrawRoot {
  std::uint32_t heapBase, firstItem;
  float scale, pictureWidth, pictureHeight;
};
constexpr rhi::Layout kDrawLayout = rhi::makeLayout("screen", /*graphics*/ true, {rhi::constantsParam(0, sizeof(DrawRoot) / 4), rhi::bufferParam(0)});

constexpr float kPictureAlpha = 1.0f;   // the picture is cleared to black with this alpha, and made with it as its clear value
constexpr std::size_t kBlends = 4;

// The pipeline of one blend: the chip's ALPHA register as the output merger's factors. The picture's alpha channel is not read by anything: it takes the source's.
rhi::GraphicsDesc drawPipeline(ScreenBlend blend) {
  rhi::GraphicsDesc d = flatPipeline(kDrawLayout, {"screen-vs", rhi::ShaderStage::Vertex, g_screen_vs, sizeof g_screen_vs}, {"screen-ps", rhi::ShaderStage::Pixel, g_screen_ps, sizeof g_screen_ps});
  rhi::BlendFactor source = rhi::BlendFactor::SrcAlpha, under = rhi::BlendFactor::InvSrcAlpha;   // Over
  if (blend == ScreenBlend::Add) under = rhi::BlendFactor::One;
  if (blend == ScreenBlend::Multiply) source = rhi::BlendFactor::DestColor, under = rhi::BlendFactor::SrcAlpha;   // the shader splits the factor between its colour and its alpha
  rhi::BlendOp op = rhi::BlendOp::Add;
  if (blend == ScreenBlend::Subtract) under = rhi::BlendFactor::One, op = rhi::BlendOp::RevSubtract;   // Cd - Cs * As
  d.blend[0] = {true, source, under, rhi::BlendFactor::One, rhi::BlendFactor::Zero, op, rhi::BlendOp::Add, 0xF};
  return d;
}

}  // namespace

struct ScreenPass::Impl {
  rhi::Device* device = nullptr;
  std::vector<std::shared_ptr<rhi::Texture>> images;
  std::shared_ptr<rhi::Pipeline> pipelines[kBlends];   // by `ScreenBlend`
  std::unique_ptr<PictureResolve> resolve;
  std::vector<std::shared_ptr<rhi::Buffer>> buffers;
  // The picture, made for the output height it was last needed at, and the copy of it a primitive that reads the picture so far (`kDrawnScreenImage`) samples.
  std::uint32_t scale = 0;
  std::shared_ptr<rhi::Texture> picture, drawn;
  std::shared_ptr<rhi::DescriptorSet> set;

  // The picture for the output's height: made again when the output needs another whole multiple of the screen (the earlier picture and its set may still be read by a frame in flight: the device keeps
  // them until the GPU is past this point).
  void ensurePicture(std::uint32_t outputWidth, std::uint32_t outputHeight) {
    const std::uint32_t wanted = pictureScale(outputWidth, outputHeight);
    if (scale == wanted) return;
    if (picture) device->retire(picture);
    if (drawn) device->retire(drawn);
    if (set) device->retire(set);
    rhi::TextureDesc d = pictureDesc(wanted, "screen picture");
    d.clear.colour[3] = kPictureAlpha;
    d.usage |= rhi::UseCopySrc;
    picture = device->createTexture(d);
    d.usage = rhi::UseShaderRead | rhi::UseCopyDst;
    d.name = "screen picture so far";
    drawn = device->createTexture(d);
    set = device->createDescriptorSet(SCREEN_SLOT_IMAGE + static_cast<std::uint32_t>(std::max<std::size_t>(images.size(), 1)), "screen");
    set->set(SCREEN_SLOT_PICTURE, picture.get());
    set->set(SCREEN_SLOT_DRAWN, drawn.get());
    for (std::size_t i = 0; i < images.size(); ++i) set->set(SCREEN_SLOT_IMAGE + static_cast<std::uint32_t>(i), images[i].get());
    scale = wanted;
  }
};

ScreenPass::ScreenPass(rhi::Device& device, std::span<const PictureView> images, std::uint32_t framesInFlight) : ScreenPass(device, preparePictures(device, images, "screen image"), framesInFlight, /*wait=*/true) {}

ScreenPass::ScreenPass(rhi::Device& device, PreparedPictures&& images, std::uint32_t framesInFlight) : ScreenPass(device, std::move(images), framesInFlight, /*wait=*/false) {}

ScreenPass::ScreenPass(rhi::Device& device, PreparedPictures&& images, std::uint32_t framesInFlight, bool wait) : impl_(std::make_unique<Impl>()) {
  Impl& m = *impl_;
  m.device = &device;
  if (framesInFlight == 0) rhi::fail(rhi::kLimitExceeded, "screen pass: no frame in flight", __FILE__, __LINE__);
  for (const ScreenBlend blend : {ScreenBlend::Over, ScreenBlend::Add, ScreenBlend::Multiply, ScreenBlend::Subtract}) m.pipelines[static_cast<std::size_t>(blend)] = device.graphicsPipeline(drawPipeline(blend));
  m.resolve = std::make_unique<PictureResolve>(device);
  for (std::uint32_t f = 0; f < framesInFlight; ++f) {
    rhi::BufferDesc d;
    d.bytes = std::uint64_t{kMaxScreenQuads} * sizeof(GpuScreenQuad);
    d.mem = rhi::Memory::Upload;
    d.usage = rhi::UseShaderRead;
    d.stride = sizeof(GpuScreenQuad);
    d.name = "screen quads";
    m.buffers.push_back(device.createBuffer(d));
  }
  m.images = images.submit(wait);   // last: a throw above frees nothing a copy list writes (an unsubmitted set retires itself)
}

ScreenPass::~ScreenPass() = default;

void ScreenPass::releasePicture() {
  Impl& m = *impl_;
  if (m.picture) m.device->retire(m.picture);
  if (m.drawn) m.device->retire(m.drawn);
  if (m.set) m.device->retire(m.set);
  m.picture.reset();
  m.drawn.reset();
  m.set.reset();
  m.scale = 0;   // (the next record makes them: `ensurePicture`)
}

core::Status ScreenPass::record(rhi::CommandList& cl, const ScreenDraw& draw, rhi::Texture& output, std::uint32_t slot, const ScreenFill& fill) {
  Impl& m = *impl_;
  if (output.desc().fmt != rhi::Format::RGBA8Unorm) return core::failed("screen pass: the output is not RGBA8");
  const auto quads = buildScreenQuads(draw, static_cast<std::uint32_t>(m.images.size()));
  if (!quads.ok()) return core::failed("screen pass: " + quads.error);
  m.ensurePicture(output.width(), output.height());

  rhi::Buffer& buffer = *m.buffers[slot % m.buffers.size()];
  std::copy(quads.value.quads.begin(), quads.value.quads.end(), reinterpret_cast<GpuScreenQuad*>(buffer.mapped()));
  rhi::Texture& target = *m.picture;
  cl.beginScope(kScreenPassName);
  cl.use(&target, rhi::UseRenderTarget);
  cl.use(&buffer, rhi::UseShaderRead);
  const rhi::PassDesc clear{{{&target, rhi::PassDesc::Clear, {0.0f, 0.0f, 0.0f, kPictureAlpha}}}};   // a picture starts from black
  const rhi::PassDesc keep{{{&target, rhi::PassDesc::Keep, {}}}};
  cl.beginPass(clear);
  const auto row = [&](float line) { return static_cast<std::int32_t>(std::clamp(line * static_cast<float>(m.scale), 0.0f, static_cast<float>(target.height()))); };
  const auto setState = [&] {
    cl.bindLayout(kDrawLayout);
    cl.setViewport({0.0f, 0.0f, static_cast<float>(target.width()), static_cast<float>(target.height())});
    cl.setScissor({0, row(draw.clipTop), static_cast<std::int32_t>(target.width()), row(draw.clipBottom)});
    cl.setBuffer(0, &buffer);
  };
  setState();
  for (const ScreenRun& run : quads.value.runs) {
    if (run.readsDrawn) {   // the run's primitives all read the picture as it is now: it is copied out of the pass, and the pass goes on from it
      cl.endPass();
      cl.use(&target, rhi::UseCopySrc);
      cl.use(m.drawn.get(), rhi::UseCopyDst);
      cl.copyTexture(m.drawn.get(), 0, 0, &target);
      cl.use(m.drawn.get(), rhi::UseShaderRead);
      cl.use(&target, rhi::UseRenderTarget);
      cl.beginPass(keep);
      setState();
    }
    cl.setPipeline(m.pipelines[static_cast<std::size_t>(run.blend)].get());
    const DrawRoot root{m.set->baseIndex(), run.first, static_cast<float>(m.scale), static_cast<float>(target.width()), static_cast<float>(target.height())};
    cl.setConstants(0, &root, sizeof root / 4);
    cl.draw(6, 0, run.count);
  }
  cl.endPass();
  m.resolve->record(cl, target, m.set->baseIndex() + SCREEN_SLOT_PICTURE, output, fill);
  cl.endScope();
  return core::done();
}

}  // namespace kamata::render
