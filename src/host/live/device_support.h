#pragma once
// What the runs that have a device share (the windowed run and the deterministic one): making the device with a message that says no adapter could be used, waiting for the GPU on
// every way out, and the one-line error report.
#include <memory>
#include <string>

#include "core/outcome.h"
#include "host/frame_builder.h"
#include "host/live/failure_report.h"
#include "host/options.h"
#include "render/execute/texture_encode_device.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

// The device the options name (`--adapter`, `--debug`), or a message starting "no graphics device:" (a different thing from the debug layer finding an error later, which the tests must
// not skip on).
core::Outcome<std::unique_ptr<rhi::Device>> makeDevice(const RaceOptions& options);

// A run's encoder of the scene textures on the GPU (render/execute/texture_encode_device.h: its device is made at a load's first texture and freed at the load's end), for a run that may compress
// (`compresses`: the switch, or a run played by hand whose settings menu can turn it on), on `adapter` (the frames' device's); null for a run that never compresses. Declared before everything that
// loads a scene with it, so it outlives those loads.
inline std::unique_ptr<render::DeviceTextureEncoder> textureEncoderFor(bool compresses, const std::string& adapter) { return compresses ? std::make_unique<render::DeviceTextureEncoder>(adapter) : nullptr; }

// What a scene's load on `device` needs for its texture compression (`FrameBuilder::compressTextures`): the device's BC7 support and the run's encoder (`textureEncoderFor`).
inline TextureCompressionLoad textureCompressionOn(const rhi::Device& device, render::TextureEncoder* encoder) { return {device.supports(rhi::Format::BC7, rhi::FormatSample), encoder}; }

// Whether the built backend has the vendors' upscalers (DLAA, FSR): the D3D12 one does, the Metal one does not (K13: MetalFX is a later update). The settings menu then offers no DLAA or FSR row, and an ini that names one means TAA.
bool vendorUpscalersBuilt();
// --vrr or the ini's vrr on a system without tearing presents: the display's own pacing with a note (the Mac), not a refusal (Windows).
bool vrrDegradesWithoutTearing();
// The same for a named backend, and the question the settings menu and the pacing ask with it (K13 review of PR #626): are the tearing rows (VRR On, Uncapped) and the pacing's variable refresh offered? A backend that does
// not degrade (Direct3D 12) offers them whether or not THIS swap chain was made with the tearing flag (it is only made with it when `--vrr` or uncapped asked: the menu must offer what a restart would give); one that
// degrades (Metal) offers them when the swap chain can tear, which it never can there. Inline, so that a test can name each backend.
inline bool vrrDegradesWithoutTearing(rhi::Backend backend) { return backend != rhi::Backend::D3D12; }
inline bool tearingRowsOffered(rhi::Backend backend, bool tearingAvailable) { return tearingAvailable || !vrrDegradesWithoutTearing(backend); }

// How many command lists a picture's scene pass is recorded in when `--scene-parts` does not say (K10 deck pacing wants `deckParts`: more lists, so the GPU starts while the CPU records). Metal wants one: its tile
// memory cannot carry a pass across command buffers, so every extra list stores and loads the scene's four targets (21 bytes a pixel, 175 MB at 3840 x 2160), and the GPU and CPU share one memory, so the overlap
// the parts buy on the Deck is not needed (K13 performance slice: 0.4 to 0.7 ms of scene time at 4K). The picture is the same whatever the parts. Inline, so that a test can name each backend.
inline unsigned defaultSceneParts(rhi::Backend backend, unsigned deckParts) { return backend == rhi::Backend::Metal ? 1u : deckParts; }

// Whether the rate ladder's way up is a probe (`PacingRequest::probeLadder`, render::RatePolicy::probing; render-present.md 5g, "the Mac's policy"): Metal, whose GPU clock governor lowers the clock at the lower level,
// so the costs measured there never predict the level above (K13 round 9: the owner's attract run stayed at 60 for 37,758 of 47,123 pictures). Direct3D 12: the cost rule, unchanged.
inline bool ladderProbesFor(rhi::Backend backend) { return backend == rhi::Backend::Metal; }

// `underWine`: the program runs under Wine or Proton (`host::live::runningUnderWine`), as `PacingRequest::underWine`.
// `backend`: the built backend (`rhi::builtBackend()`, named so as `defaultSceneParts` takes it; no default). Metal (K13 phase 3, measured 2026-12-08 on an M3 Pro at 3840x2160: frame latency 1 serialises the CPU and the GPU of a picture, the GPU idles between pictures and its governor
// lowers the clock, so the GPU time of a picture ran 8.4 to 11.9 ms against 7.9 ms at 2, with 1,450 pictures dropped against 307): it takes the Deck's answer, 2. Direct3D 12: unchanged.
inline FrameLatencyChoice frameLatencyFor(const FrameLatencyRequest& request, bool underWine, rhi::Backend backend) {
  if (request.setting == FrameLatencySetting::Auto) {
    if (backend == rhi::Backend::Metal) return FrameLatencyChoice{2, "frame latency 2 (auto: the Apple GPU's clock governor)"};
    return underWine ? FrameLatencyChoice{2, "frame latency 2 (auto: under Wine or Proton)"} : FrameLatencyChoice{1, "frame latency 1 (auto)"};
  }
  const std::uint32_t pictures = request.setting == FrameLatencySetting::Two ? 2 : 1;
  const char* source = request.source == FrameLatencySource::CommandLine ? "--frame-latency" : "kamata.ini";
  return {pictures, "frame latency " + std::to_string(pictures) + " (" + source + ")"};
}

// The words of the device line about the stencil reference written by the pixel shader (K10 draw steps): what the device reported (`rhi::Caps::shaderStencilRef`, as the developer's switch left it) and whether the
// scene is drawn with it (`FrameRecorder::stencilFromShader`).
std::string stencilReferenceReport(bool reported, bool used);

// Waits for the GPU when it goes out of scope, on every way out of the run (an error, an exception from the device's debug layer): the objects made after it are released after the GPU
// is done with them (the RHI's contract after a debug-layer error is to flush).
class FlushOnExit {
 public:
  // `listDebugMessages` (`--debug-report`): after the wait, every message the debug layer kept is printed, one line each, with the counts of errors and warnings.
  explicit FlushOnExit(rhi::Device& device, bool listDebugMessages = false) : device_(device), listDebugMessages_(listDebugMessages) {}
  ~FlushOnExit();
  FlushOnExit(const FlushOnExit&) = delete;
  FlushOnExit& operator=(const FlushOnExit&) = delete;

 private:
  rhi::Device& device_;
  bool listDebugMessages_;
};

// Prints "kamata: <message>" on stderr and returns the error exit code.
int reportError(const std::string& message);

// Runs `run` and reports an exception of the device or any other as an error exit code, its description left in `failures` (the one place a failure is classified: `describeFailure`).
int guarded(int (*run)(const RaceOptions&), const RaceOptions& options, FailureSlot& failures);

}  // namespace kamata::host::live
