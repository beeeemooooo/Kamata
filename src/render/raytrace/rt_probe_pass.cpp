#include "render/raytrace/rt_probe_pass.h"

#include <cstring>

#include "render/frontend/rt_lighting_values.h"
#include "render/pass_names.h"
#include "render/raytrace/rt_layout.h"

#include "g_rt_probe_cs.h"

namespace kamata::render {

namespace {

constexpr int kRootWords = 4 + 4 + 4 + 4 + 4 + 4 + 4 + 4;
constexpr rhi::Layout kLayout = rhi::makeLayout("rt-probe", /*graphics*/ false, {rhi::constantsParam(0, kRootWords)});

struct RootWords {
  std::uint32_t ids[4];
  float skyAndLift[4];
  float groundAndBias[4];
  float gridOriginAndCell[4];
  std::uint32_t gridDim[4];
  float params[4];
  float tunnel[4];
  float fill[4];
};
static_assert(sizeof(RootWords) == kRootWords * 4);
static_assert(kRtProbeLamps == 4, "the probe record holds four lamp indices (rt_probe_layout.hlsli)");
static_assert(kRtProbeRays <= 64, "a probe is one group of 64 lanes, a ray a lane");

}  // namespace

struct RtProbePass::Impl {
  explicit Impl(rhi::Device& d) : device(d) {
    const rhi::ShaderRef cs{"rt-probe-cs", rhi::ShaderStage::Compute, g_rt_probe_cs, sizeof g_rt_probe_cs};
    pipeline = d.computePipeline(kLayout, cs);
  }
  rhi::Device& device;
  std::shared_ptr<rhi::Pipeline> pipeline;
};

RtProbePass::RtProbePass(rhi::Device& device) : impl_(std::make_unique<Impl>(device)) {}
RtProbePass::~RtProbePass() {
  if (impl_ && impl_->pipeline) impl_->device.retireForTeardown(std::move(impl_->pipeline));
}

void RtProbePass::record(rhi::CommandList& cl, RayTraceScene& scene, unsigned unit, std::uint32_t transformsDescriptor, rhi::Buffer& lightStream, std::uint32_t count, const RtProbeParams& p) {
  if (count == 0) return;
  RootWords words{};
  words.ids[0] = scene.set(unit).baseIndex();
  words.ids[1] = transformsDescriptor;
  words.ids[2] = count;
  words.ids[3] = p.rays;
  for (int k = 0; k < 3; ++k) {
    words.skyAndLift[k] = p.sky[k];
    words.groundAndBias[k] = p.ground[k];
    words.gridOriginAndCell[k] = p.gridOrigin[k];
    words.gridDim[k] = p.gridDim[k];
  }
  words.skyAndLift[3] = kRtProbeLift;
  words.groundAndBias[3] = kRtHemisphereHorizonBias;
  words.gridOriginAndCell[3] = p.gridCell;
  words.gridDim[3] = p.lamps;
  words.params[0] = kRtBakeRayLength;
  words.params[1] = kRtProbeStrength;
  words.params[2] = kRtLampRange;
  words.tunnel[0] = kRtTunnelProbeLow;
  words.tunnel[1] = kRtTunnelProbeHigh;
  words.tunnel[2] = kRtTunnelProbeGain;
  for (int k = 0; k < 3; ++k) words.fill[k] = p.fill[k];
  cl.beginScope(kRtProbePassName);
  cl.use(&lightStream, rhi::UseVertex | rhi::UseShaderRead);
  cl.use(&scene.vertices(), rhi::UseVertex | rhi::UseNonPixelRead);
  cl.use(&scene.indices(), rhi::UseIndex | rhi::UseNonPixelRead);
  cl.use(&scene.probes(unit), rhi::UseShaderWrite);
  cl.bindLayout(kLayout);
  cl.setConstants(0, &words, kRootWords);
  cl.setPipeline(impl_->pipeline.get());
  cl.dispatch(count, 1, 1);   // (a group of 64 lanes a probe)
  cl.storageBarrier(&scene.probes(unit));
  cl.use(&scene.probes(unit), rhi::UseShaderRead);
  cl.endScope();
}

}  // namespace kamata::render
