#pragma once
// The dialogs of the failures and problems the program can name (K10 H1): the end of a run that failed (`concludeFailure`) and the problems the game survives (`DialogProblemSink`).
#include <optional>
#include <string>

#include "host/live/failure_report.h"
#include "host/problem_sink.h"

namespace kamata::host::live {

// How much memory the system has left, in a sentence ("1,204 MiB of 16,000 MiB of memory is free, 3,100 MiB of the commit limit"); empty where the system does not say.
std::string systemMemoryText();

enum class FailureEnd {
  NotTold,   // nothing was recorded, or no dialog was asked for, or the failure has none: the caller's log tail follows
  Told,      // the player saw the dialog
  Restart,   // the player asked to start the game again: the caller ends the program and then calls `relaunch`
};

// Shows `report`'s dialog when `showDialogs` (a run someone plays) and says how it ended.
FailureEnd concludeFailure(const std::optional<FailureReport>& report, bool showDialogs, const std::string& logPath);

// The problems the game survives (`host::ProblemSink`: a race given up for want of memory, after which it is back at its menus), told in the log and, in a run someone plays (`showDialogs`), in a dialog with the system's
// own figure of the memory left.
class DialogProblemSink final : public ProblemSink {
 public:
  explicit DialogProblemSink(bool showDialogs) : showDialogs_(showDialogs) {}
  void tell(const std::string& what, const std::string& detail) override;
  unsigned told() const { return told_; }   // the problems told so far (a recorded flow that was given one cannot be reproduced)

 private:
  bool showDialogs_;
  unsigned told_ = 0;
};

}  // namespace kamata::host::live
