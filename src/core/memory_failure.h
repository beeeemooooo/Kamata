#pragma once
// The failures that cross the loads as exceptions that carry their kind (the memory running out; the device lost, below). The memory running out: a race or scene that could not be loaded for want of memory is given up with the game still running (a dialog, back to the menus), where any other
// load failure ends the run. The places that catch a refusal (the loader thread's `std::bad_alloc`, the video memory's refused allocation at the RHI's boundary) throw or turn it into this, and the load's
// `core::Outcome` carries it as `ErrorKind::OutOfMemory`.
#include <stdexcept>
#include <string>
#include <utility>

namespace kamata::core {

struct OutOfMemoryError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// The graphics device being lost (a driver crash, a reset, a timeout), as the host's layers above the RHI see it: not a failure of one load but the end of the run, which no loader or wait turns into text. The RHI's
// boundary (`live::RecorderSceneGpu`) turns the `rhi::Error` that says so into this; `live::describeFailure` reads both the same way.
struct DeviceLostError : std::runtime_error {
  DeviceLostError(const std::string& what, std::string report) : std::runtime_error(what), lossReport(std::move(report)) {}
  std::string lossReport;   // what the RHI could say of the loss while the device existed; empty when it said nothing
};

}  // namespace kamata::core
