#pragma once
// Why a race of the flow ended in failure (race-flow-host.md 2): a tick the simulation refused, an input the source could not give, a race that could not start or a restart with nothing to load. The race screen
// writes it; the lead-in shows it to the loop, which ends the run with the message as a refusal (printed, exit code 1) and not as a race left by the player. The first failure is kept.
#include <string>
#include <utility>

namespace kamata::host {

class RaceFailure {
 public:
  void set(std::string message) {
    if (message_.empty()) message_ = std::move(message);
  }
  bool any() const { return !message_.empty(); }
  const std::string& message() const { return message_; }

 private:
  std::string message_;
};

}  // namespace kamata::host
