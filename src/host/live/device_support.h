#pragma once
// What the runs that have a device share (the windowed run and the deterministic one): making the device with a message that says no adapter could be used, waiting for the GPU on
// every way out, and the one-line error report.
#include <memory>
#include <string>

#include "core/outcome.h"
#include "host/live/failure_report.h"
#include "host/options.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

// The device the options name (`--adapter`, `--debug`), or a message starting "no graphics device:" (a different thing from the debug layer finding an error later, which the tests must
// not skip on).
core::Outcome<std::unique_ptr<rhi::Device>> makeDevice(const RaceOptions& options);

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
