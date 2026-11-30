#include "render/post/anti_aliasing.h"

#include "render/post/upscaler_pass.h"
#include "render/post/taa_pass.h"

namespace kamata::render {

const std::string& AntiAliasingPass::failureNote() const {
  static const std::string none;
  return none;
}

std::unique_ptr<AntiAliasingPass> makeAntiAliasing(rhi::Device& device, const SceneTargets& targets, AntiAliasing mode, rhi::TemporalUpscaler* upscaler) {
  // FSR and DLAA are the same pass over different device upscalers; either is made only with its upscaler (the recorder's effective mode is Taa when the device could not make it).
  if ((mode == AntiAliasing::Fsr || mode == AntiAliasing::Dlaa) && upscaler) return std::make_unique<UpscalerPass>(device, targets, *upscaler);
  return std::make_unique<TaaPass>(device, targets);
}

}  // namespace kamata::render
