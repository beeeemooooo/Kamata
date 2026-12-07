#pragma once
// What one demo of the attract loop is, in the words the program needs (docs/behaviour/demo-selector.md 3 to 6; D810): the selector's pick, the cars, the saved seed, the wait that loads it (its length, the last counter
// at which Start cancels, the load's `srand`) and the frame word at its first tick. The demo's own start block and its wait are made from it.
#include <array>
#include <cstdint>
#include <optional>

#include "sim/demo_selector.h"
#include "ui/loading/loading_constants.h"

namespace kamata::host {

struct DemoPlan {
  sim::DemoPick pick;
  std::int32_t cars = 10;                // computer cars (no player): the class count of the group's class table
  std::uint32_t seed = 186;              // the saved seed `start.seed`
  ui::LoadingTimeline wait;              // the wait the demo is loaded in
  std::uint32_t reseedAt = 0;            // the wait's counter at which the load calls `srand`
  std::uint32_t frameWord = 0;           // the main loop's frame word at the demo's first tick: 0 until the wait that loads the demo sets it (`DemoSource::setFrameWord`, from the flow's tick)
  std::int32_t classWord = 0;            // hub +0xC: 0 the attract's demo, 1 the music player's preview (`planPreview`)
};

// The car count of the demo of each course group: the class count of the group's class table (`load::DiscGame::demoCars`).
using DemoCars = std::array<std::int32_t, sim::kDemoRampGroups>;

// The plan of the `index`-th demo shown since the program started (0 for the first) with the selector's `pick`. The rules, each labelled in the document:
//  - cars: the class count of the pick's group's class table, `groupCars[pick.group]` (the line-up 0x21A3A8 case 8 writes it as the race's car count; the table depends on the group only);
//  - the wait: 144 ticks and Start cancels up to the counter 76 for 10 cars, 149 and 86 for 12 [measured on `0x333B3C`]; no other count exists (`DiscGame::demoCars` refuses one, `planDemo` asserts it, and that the group is one the selector picks);
//  - the load's `srand` at the counter after the cancel limit's (the step word becomes 0x1B): its value is the flow's tick plus 28, set by the wait (`LoadingFlowScreen`), not by the plan [measured, demo-selector.md 5];
//  - the seed: 186 and 187 alternating [measured on the four, **ours** as a rule: the game reads a hardware timer];
//  - the frame word is the wait's too: the `srand`'s value plus the counters that remain and 2 [measured: 4602, 17002, 29402, 41807].
DemoPlan planDemo(std::uint32_t index, const sim::DemoPick& pick, const DemoCars& groupCars);
// The music player's preview (docs/behaviour/menus/music_player_room.md 1): the demo of course group `group` at the time of day `timeOfDay` with the class word 1 (its class table is the preview's: `0x2F282C`'s
// entry, `previewCars[group]` cars), no sound ramp word (the preview starts no race music), the first seed. Its wait is the menus' race-loader poll, not a loading screen: `wait` stays as made. Fails (nullopt)
// for a group with no preview table (count 0).
std::optional<DemoPlan> planPreview(std::int32_t group, std::int32_t timeOfDay, const DemoCars& previewCars);
// A plan of the music player's preview (`planPreview`), not of the attract's demo.
inline bool isPreview(const DemoPlan& plan) { return plan.classWord == 1; }

// The selector with the program's own timer seed (409, the oracle's measured value, **ours**: the game reads a hardware timer) and the plans in the order the demos are shown.
class DemoPlanner {
 public:
  // `previewCars`: the preview's car count of each group (`load::DiscGame::previewCars`); zeros: no preview.
  DemoPlanner(const std::array<std::int32_t, sim::kDemoRampGroups * sim::kDemoSubs>& rampTable, const DemoCars& groupCars, const DemoCars& previewCars = {})
      : selector_(rampTable, kTimerSeed), cars_(groupCars), previewCars_(previewCars) {}
  DemoPlan next() { return planDemo(index_++, selector_.next(), cars_); }
  // The music player's preview (`planPreview`): not a pick of the selector, which it leaves as it is.
  std::optional<DemoPlan> preview(std::int32_t group, std::int32_t timeOfDay) const { return planPreview(group, timeOfDay, previewCars_); }

  static constexpr std::uint32_t kTimerSeed = 409;

 private:
  sim::DemoSelector selector_;
  DemoCars cars_;
  DemoCars previewCars_;
  std::uint32_t index_ = 0;
};

}  // namespace kamata::host
