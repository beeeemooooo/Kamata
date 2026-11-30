#include "host/live/device_support.h"

#include <cstdio>
#include <exception>
#include <vector>

#include "core/memory_failure.h"
#include "host/live/dll_search.h"
#include "host/live/dlss_launch.h"
#include "host/live/failure_report.h"
#include "host/race_command.h"
#include "rhi/error.h"

namespace kamata::host::live {

core::Outcome<std::unique_ptr<rhi::Device>> makeDevice(const RaceOptions& options) {
  using Result = core::Outcome<std::unique_ptr<rhi::Device>>;
  rhi::DeviceOptions deviceOptions;
  deviceOptions.adapter = options.adapter;
  deviceOptions.debug = options.debug;
  deviceOptions.gpuValidation = options.gpuValidation;
  deviceOptions.gpuCrashReport = options.gpuCrashReport;
  deviceOptions.debugCollect = options.debugReport;
  deviceOptions.shaderStencilRef = options.devStencilRef == StencilRefChoice::Off ? rhi::ShaderStencilRef::Off : options.devStencilRef == StencilRefChoice::On ? rhi::ShaderStencilRef::On : rhi::ShaderStencilRef::Auto;
  std::string dlssNote;
  deviceOptions.vendorFilesDirectory = dlssDirectoryFor(options, dlssNote);   // empty unless the run's anti-aliasing is DLAA and the files are there
  allowDllFolder(deviceOptions.vendorFilesDirectory);   // Streamline's own files load each other by name from there
  if (!dlssNote.empty()) std::printf("%s\n", dlssNote.c_str());
  try {
    return Result::success(rhi::Device::create(rhi::Backend::D3D12, deviceOptions));
  } catch (const rhi::Error& e) {
    return Result::failure(std::string("no graphics device: ") + e.what());
  }
}

std::string stencilReferenceReport(bool reported, bool used) {
  return std::string("stencil reference from the shader: ") + (used ? "yes" : reported ? "no (the driver said yes and refused the pipeline)" : "no");
}

FlushOnExit::~FlushOnExit() {
  device_.flushForTeardown();   // (a lost device: there is nothing left to wait for)
  if (!listDebugMessages_) return;
  try {   // `--debug-report`: everything the layer said in the run, one line each, and the counts
    std::size_t errors = 0, warnings = 0;
    const std::vector<rhi::DebugMessage> messages = device_.takeDebugMessages();
    for (const rhi::DebugMessage& message : messages) {
      (message.error ? errors : warnings) += 1;
      std::fprintf(stderr, "debug layer: %s\n", message.text.c_str());
    }
    std::fprintf(stderr, "debug layer: %zu error(s), %zu warning(s)\n", errors, warnings);
  } catch (const std::exception&) {
  }
}

int reportError(const std::string& message) {
  std::fprintf(stderr, "kamata: %s\n", message.c_str());
  return kRaceExitError;
}

namespace {

// The failure that ends the run: said in the log with what is known of it, and left in the failure slot for the program's end (`concludeFailure`), which tells the player.
int ended(const std::exception& e, const char* prefix, FailureSlot& failures) {
  FailureReport report = describeFailure(e);
  const int code = reportError(std::string(prefix) + report.message);
  if (!report.deviceReport.empty()) std::fprintf(stderr, "%s", report.deviceReport.c_str());
  failures.report = std::move(report);
  return code;
}

}  // namespace

int guarded(int (*run)(const RaceOptions&), const RaceOptions& options, FailureSlot& failures) {
  try {
    return run(options);
  } catch (const rhi::Error& e) {
    return ended(e, "the graphics device: ", failures);
  } catch (const core::DeviceLostError& e) {
    return ended(e, "the graphics device: ", failures);
  } catch (const std::exception& e) {
    return ended(e, "internal error: ", failures);
  }
}

}  // namespace kamata::host::live
