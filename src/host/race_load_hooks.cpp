#include "host/race_load_hooks.h"

#include <utility>

namespace kamata::host {

RaceLoadHooks::RaceLoadHooks(PlayerRaces& races, RaceLoadMoments moments) : races_(races), moments_(std::move(moments)) {}

void RaceLoadHooks::load(const RaceStart& start) {
  races_.load(start);
  waitBegun_ = false;
}

core::Status RaceLoadHooks::reload() {
  const core::Status status = races_.reload();
  if (status.ok()) waitBegun_ = false;
  return status;
}

bool RaceLoadHooks::poll() {
  if (!waitBegun_) {
    waitBegun_ = true;
    if (moments_.waitBegins) {
      const core::Status status = moments_.waitBegins();
      if (!status.ok() && failure_.empty()) failure_ = "the race's wait: " + status.error;
    }
  }
  return races_.poll();
}

core::Status RaceLoadHooks::finish() {
  waitBegun_ = true;   // (a wait that ends with no poll runs no hook)
  const core::Status status = races_.finish();
  const std::string hook = std::exchange(failure_, std::string());
  if (!status.ok()) return status;
  if (moments_.raceBegins) moments_.raceBegins();
  if (!hook.empty()) return core::failed(hook);
  return core::done();
}

}  // namespace kamata::host
