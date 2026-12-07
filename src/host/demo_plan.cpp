#include "host/demo_plan.h"

#include <cassert>

namespace kamata::host {

namespace {

constexpr std::uint32_t kReseedAfterCancel = 2;   // the call after the one that makes the step word 0x1B (loading-screen.md 4.2, demo-selector.md 5)

}  // namespace

DemoPlan planDemo(std::uint32_t index, const sim::DemoPick& pick, const DemoCars& groupCars) {
  DemoPlan plan;
  plan.pick = pick;
  // The selector picks groups 0 to 6 and `DiscGame::demoCars` refuses the load unless each has 10 or 12: anything else is a caller's mistake, not a demo.
  assert(pick.group >= 0 && static_cast<std::size_t>(pick.group) < sim::kDemoListSize && "the selector picks groups 0 to 6");
  plan.cars = groupCars[static_cast<std::size_t>(pick.group)];
  assert((plan.cars == 10 || plan.cars == 12) && "demoCars admits only the measured counts");
  const bool twelve = plan.cars == 12;
  plan.seed = 186 + (index & 1);
  plan.wait.loadTicks = twelve ? 149 : 144;
  plan.wait.cancelUntil = twelve ? 86 : 76;
  plan.reseedAt = plan.wait.cancelUntil + kReseedAfterCancel;
  return plan;
}

std::optional<DemoPlan> planPreview(std::int32_t group, std::int32_t timeOfDay, const DemoCars& previewCars) {
  if (group < 0 || static_cast<std::size_t>(group) >= previewCars.size() || previewCars[static_cast<std::size_t>(group)] <= 0) return std::nullopt;
  DemoPlan plan;
  plan.pick = {.group = group, .sub = timeOfDay, .ramp = 0};
  plan.cars = previewCars[static_cast<std::size_t>(group)];
  plan.classWord = 1;
  return plan;
}

}  // namespace kamata::host
