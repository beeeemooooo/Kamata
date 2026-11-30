#include "host/live/failure_report.h"

#include <new>

#include "core/memory_failure.h"
#include "rhi/error.h"

namespace kamata::host::live {

namespace {

// The first lines of a block of text: the reason of a loss and the command list that stopped, not every line of the breadcrumbs.
std::string firstLines(const std::string& text, std::size_t lines) {
  std::size_t end = 0;
  for (std::size_t seen = 0; seen < lines && end != std::string::npos; ++seen) end = text.find('\n', end == 0 ? 0 : end + 1);
  return end == std::string::npos ? text : text.substr(0, end);
}

}  // namespace

FailureReport describeFailure(const std::exception& e) {
  FailureReport report;
  report.message = e.what();
  if (const auto* error = dynamic_cast<const rhi::Error*>(&e)) {
    if (error->deviceLost) {
      report.kind = FailureKind::DeviceLost;
      if (error->lossReport) report.deviceReport = *error->lossReport;
    } else if (error->outOfMemory()) {
      report.kind = FailureKind::OutOfMemory;
    }
  } else if (const auto* lost = dynamic_cast<const core::DeviceLostError*>(&e)) {   // the same loss, as the loads above the RHI's boundary carry it
    report.kind = FailureKind::DeviceLost;
    report.deviceReport = lost->lossReport;
  } else if (dynamic_cast<const std::bad_alloc*>(&e) != nullptr) {
    report.kind = FailureKind::OutOfMemory;
    report.message = "out of memory: the system memory ran out (std::bad_alloc)";
  } else if (dynamic_cast<const core::OutOfMemoryError*>(&e) != nullptr) {
    report.kind = FailureKind::OutOfMemory;
  }
  return report;
}

std::optional<FailureDialog> failureDialog(const FailureReport& report, const std::string& logPath, const std::string& memoryLeft) {
  FailureDialog dialog;
  switch (report.kind) {
    case FailureKind::DeviceLost:
      dialog.title = "Kamata: the graphics device was lost";
      dialog.body = "The graphics card or its driver stopped answering (a driver crash, a reset or a timeout), so Kamata cannot go on.\n\n" +
                    (report.deviceReport.empty() ? report.message : firstLines(report.deviceReport, 3)) + "\n\nThe details are in the log:\n" + logPath + "\n\nStart Kamata again?";
      dialog.offersRestart = true;
      return dialog;
    case FailureKind::OutOfMemory:
      dialog.title = "Kamata: out of memory";
      dialog.body = "Kamata ran out of memory and cannot go on.\n\n" + report.message + "\n" + (memoryLeft.empty() ? "" : memoryLeft + "\n") +
                    "\nClosing other programs, or a smaller window or lower settings in kamata.ini, may help.\nThe whole log: " + logPath;
      return dialog;
    case FailureKind::Other: break;
  }
  return std::nullopt;
}

}  // namespace kamata::host::live
