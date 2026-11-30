#pragma once
// What the program makes of a failure that ends a run (K10 H1, real-machine cases). Three kinds: the graphics device was lost (a driver crash, a reset, a timeout: the dialog says so and offers to start the game
// again), the memory ran out (the dialog says what and how much is left), and anything else (the log's last lines in a box, `reportFailure`). `guarded` (device_support.h) describes the exception that ends a run and
// puts the report in the `FailureSlot` that `main` owns (a parameter of every run); `main` tells the player once the run is over, so that the device and the window are gone before a dialog is shown and a restart
// begins (problem_dialog.h, relaunch.h). Nothing is sent anywhere.
#include <exception>
#include <optional>
#include <string>

namespace kamata::host::live {

enum class FailureKind { Other, DeviceLost, OutOfMemory };

struct FailureReport {
  FailureKind kind = FailureKind::Other;
  std::string message;        // the exception's own words
  std::string deviceReport;   // the loss, as the RHI could say it while the device existed (the reason, the command list that stopped, the page fault); empty otherwise
};

// What `e` says of the run's failure: an RHI error that says the device is gone (with its report), a refused allocation (the RHI's, `core::OutOfMemoryError` or `std::bad_alloc`), or neither.
FailureReport describeFailure(const std::exception& e);

// Where a run that ends in a failure leaves its report for the program's end. One per program: a run ends once. Owned by `main`.
struct FailureSlot {
  std::optional<FailureReport> report;
};

// The dialog a failure is told with, or nothing for a failure that has none of its own (the log's tail is shown for it). `logPath` is where the log is, `memoryLeft` the system's own figure (`systemMemoryText`).
struct FailureDialog {
  std::string title;
  std::string body;
  bool offersRestart = false;   // Yes starts the program again, No ends it
};
std::optional<FailureDialog> failureDialog(const FailureReport& report, const std::string& logPath, const std::string& memoryLeft);

}  // namespace kamata::host::live
