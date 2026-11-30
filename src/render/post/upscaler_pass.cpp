#include "render/post/upscaler_pass.h"

#include <atomic>
#include <string>

#include "render/pass_names.h"
#include "render/post/camera_range.h"
#include "rhi/error.h"

namespace kamata::render {

namespace {

// What FSR 2 is told when the matrix is not a projection of the expected form (Fukami's values: only its disocclusion heuristics read them).
constexpr float kFallbackNear = 1.0f, kFallbackFar = 100000.0f, kFallbackFov = 1.0f;
constexpr float kInfiniteFar = 1.0e7f;   // a depth with no far plane, given to FSR 2 as a very distant one

}  // namespace

struct UpscalerPass::Impl {
  SceneTargets targets;
  rhi::TemporalUpscaler* upscaler = nullptr;
  std::uint32_t viewId = 0;
  std::shared_ptr<rhi::Texture> output;
  bool failed = false;
  bool everDrew = false;   // a real (picture) record succeeded
  std::string note;
  void dispatch(rhi::CommandList& cl, const rhi::UpscaleInputs& in, bool scoped);
};

// The keys of the views (unique over the process: a replaced pass never meets the key of the one it replaces, so its release cannot touch the new one's context).
std::uint32_t nextViewKey() {
  static std::atomic<std::uint32_t> next{1};
  return next.fetch_add(1);
}

UpscalerPass::UpscalerPass(rhi::Device& device, const SceneTargets& targets, rhi::TemporalUpscaler& upscaler) : impl_(std::make_unique<Impl>()) {
  if (const char* problem = sceneTargetsProblem(targets)) rhi::fail(rhi::kLimitExceeded, problem, __FILE__, __LINE__);
  Impl& m = *impl_;
  m.targets = targets;
  m.upscaler = &upscaler;
  m.viewId = nextViewKey();
  std::string why;
  if (!upscaler.prepare(targets.width, targets.height, m.viewId, why)) rhi::fail(rhi::kLimitExceeded, why.c_str(), __FILE__, __LINE__);
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA16F;
  desc.w = targets.width;
  desc.h = targets.height;
  desc.usage = rhi::UseShaderWrite | rhi::UseShaderRead | rhi::UseRenderTarget;   // render target: a pass that fails on its first record clears its output
  desc.name = "upscaler output";
  m.output = device.createTexture(desc);
}

UpscalerPass::~UpscalerPass() {
  impl_->upscaler->release(impl_->viewId);   // its context, if it made one, goes to the retire queue
}

bool UpscalerPass::failed() const { return impl_->failed; }

const std::string& UpscalerPass::failureNote() const { return impl_->note; }

std::shared_ptr<rhi::Texture> UpscalerPass::resolved(const TaaPlan&) const { return impl_->output; }

std::array<std::shared_ptr<rhi::Texture>, 2> UpscalerPass::pictures() const { return {impl_->output, impl_->output}; }

core::Status UpscalerPass::record(rhi::CommandList& cl, const TemporalFrame& frame) {
  Impl& m = *impl_;
  if (m.failed) return core::done();   // drawn nothing since the failure: the recorder is about to use the own TAA
  const TaaConstants& c = frame.plan.constants;
  if (c.width != m.targets.width || c.height != m.targets.height) {
    return core::failed("the plan was made for " + std::to_string(c.width) + "x" + std::to_string(c.height) + " and the resolve is for " + std::to_string(m.targets.width) + "x" +
                        std::to_string(m.targets.height));
  }
  rhi::UpscaleInputs in;
  in.colour = m.targets.colour.get();
  in.depth = m.targets.depth.get();
  in.motion = m.targets.motion.get();
  in.reactive = m.targets.reactive.get();
  in.output = m.output.get();
  in.jitterX = c.jitterX;   // pixels, +x right, +y down: the same sign convention as FSR 2's own (a surface that would sit at P unjittered was drawn at P + jitter)
  in.jitterY = c.jitterY;
  in.reset = c.historyValid == 0;
  // The vectors are texture units (a fraction of the size, previous minus current, +y down); FSR 2 multiplies the vector by this and divides by the size to get the UV step to
  // the last position, so the scale that turns them into what it expects is the size.
  in.motionScaleX = static_cast<float>(m.targets.width);
  in.motionScaleY = static_cast<float>(m.targets.height);
  const CameraRange range = cameraRangeOf(frame.unjitteredViewProjection);
  in.nearPlane = range.valid ? range.nearPlane : kFallbackNear;
  in.farPlane = range.valid ? (range.farIsInfinite ? kInfiniteFar : range.farPlane) : kFallbackFar;
  in.verticalFov = range.valid ? range.verticalFov : kFallbackFov;
  in.deltaSeconds = frame.deltaSeconds;
  in.exposure = frame.exposure.value_or(1.0f);
  m.dispatch(cl, in, true);
  return core::done();
}

// The vendor's resolve of `in` into the output; a failure is latched (the output is cleared when nothing was ever resolved into it), not thrown. `scoped`: inside the `anti_aliasing` GPU scope (the frame log's column).
void UpscalerPass::Impl::dispatch(rhi::CommandList& cl, const rhi::UpscaleInputs& in, bool scoped) {
  if (scoped) cl.beginScope(kAntiAliasingPassName);
  try {
    upscaler->record(cl, viewId, in);
  } catch (const rhi::Error& e) {
    if (scoped) cl.endScope();   // the scope closes whatever happened: a list with one open cannot be submitted (it would be abandoned)
    if (e.deviceLost) throw;
    failed = true;
    // This frame's picture is whatever the output holds: black when nothing was ever resolved into it (cleared here, so a failed first record shows black and not whatever memory held), else the last
    // resolved picture (left as it is). The recorder switches to the own TAA after this frame (frame_recorder.cpp, `fallBackToTaa`).
    if (!everDrew) {
      const float black[4] = {0.0f, 0.0f, 0.0f, 1.0f};
      cl.use(output.get(), rhi::UseRenderTarget);
      cl.clearColor(output.get(), black);
    }
    note = e.what();   // the upscaler names itself ("FSR 2: ...", "DLSS: ...")
    return;
  }
  if (scoped) cl.endScope();
  if (scoped) everDrew = true;   // only a real record: a warm-up resolves targets nothing has written, so a first real record that fails still clears the output to black
}

bool UpscalerPass::coldContext() const { return !impl_->failed && !impl_->upscaler->hasContext(impl_->viewId); }

// A first resolve of the pass's own targets, as a reset: it makes the vendor's context (the first evaluate costs 40 to 90 ms of CPU for DLSS, 12 to 19 ms for FSR 2) outside any picture the player sees. No jitter, a made-up camera.
void UpscalerPass::warm(rhi::CommandList& cl) {
  Impl& m = *impl_;
  if (m.failed || m.upscaler->hasContext(m.viewId)) return;   // a live context has nothing to make
  rhi::UpscaleInputs in;
  in.colour = m.targets.colour.get();
  in.depth = m.targets.depth.get();
  in.motion = m.targets.motion.get();
  in.reactive = m.targets.reactive.get();
  in.output = m.output.get();
  in.reset = true;
  in.warmUp = true;
  in.motionScaleX = static_cast<float>(m.targets.width);
  in.motionScaleY = static_cast<float>(m.targets.height);
  in.nearPlane = kFallbackNear;
  in.farPlane = kFallbackFar;
  in.verticalFov = kFallbackFov;
  in.deltaSeconds = 0.0f;
  m.dispatch(cl, in, false);
}

}  // namespace kamata::render
