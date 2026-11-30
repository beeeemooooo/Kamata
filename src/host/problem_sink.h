#pragma once
// Where a problem the game survives is told to the player: a load given up for want of memory, after which the game is back at its menus. The live run's sink shows a dialog (host/live/failure_report.h) and writes the
// log line; a test's records what it was told. The screens that give a load up know nothing of dialogs.
#include <string>

namespace kamata::host {

class ProblemSink {
 public:
  virtual ~ProblemSink() = default;
  // `what` names what could not be done ("The race could not be loaded ..."), `detail` is the cause as the load reported it. Called on the thread that drives the flow, once for each problem; it may block (a dialog).
  virtual void tell(const std::string& what, const std::string& detail) = 0;
};

}  // namespace kamata::host
