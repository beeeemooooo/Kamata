#pragma once
// The pieces of the demo camera's record step (docs/behaviour/demo-camera.md; the game's 0x2418E0 and the functions it calls): which entry of a section a car's node falls in (0x241C70), whether the
// car has reached the point of an entry's range where its shot begins to move (0x241E10), picking the entry (0x241820, 0x2418A0) and stepping a record (0x2418E0). Pure functions with the original's
// order of operations; the stage that runs them each tick is `demo_camera_step.h`.
#include <cstddef>
#include <cstdint>
#include <span>

#include "sim/camera_constants.h"
#include "sim/demo_camera_state.h"
#include "sim/demo_path.h"
#include "sim/intro_camera.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// The words of the followed car the records read (`Car::node`, `Car::carFraction`, `Car::lap`: +0x1BC, +0x1D0, +0x204).
struct DemoCarWords {
  std::int32_t node = 0;
  float fraction = 0.0f;
  std::int32_t lap = 0;
};

// What 0x241E10 answers: the car is below the margin of the entry's range (the shot is held), past it (a moving shot starts), or outside the range (a new entry is picked).
enum class DemoSpan { BeforeMargin = 0, PastMargin = 1, Outside = 2 };

// 0x241E10: where the car at (`node`, `fraction`) stands in the entry's range, from `first` (the higher node) to `last`, `margin` nodes in from the end the car enters it by: `last` when the reverse word is
// nonzero (the car drives up the node numbers), `first` when it is zero. A range with `first` below `last` wraps the ring of `nodeCount` nodes.
inline DemoSpan demoSpanOf(float margin, float fraction, std::int32_t nodeCount, std::int32_t first, std::int32_t last, std::int32_t node, bool reverse) {
  std::int32_t high = first, place = node;
  if (first < last) {
    const bool above = first < node;
    high = first + nodeCount;
    place = node + nodeCount;
    if (above) place = node;
  }
  if (!(last <= place && place <= high)) return DemoSpan::Outside;
  const float at = fraction + static_cast<float>(place);   // both tests are the game's compare-less-than, so a NaN is "before the margin"
  if (!reverse) return at < static_cast<float>(high) - margin ? DemoSpan::PastMargin : DemoSpan::BeforeMargin;
  return margin + static_cast<float>(last) < at ? DemoSpan::PastMargin : DemoSpan::BeforeMargin;
}

// 0x241C70: the entry a node is in, by the binary search over the entries' first nodes (sorted from the highest down): the last entry whose first node is not below the node, and the last entry of the
// section when the node is above them all. The game's loop runs at most `count` rounds.
inline std::int32_t demoEntryAt(std::span<const DemoEntry> entries, std::int32_t node) {
  const std::int32_t count = static_cast<std::int32_t>(entries.size());
  std::int32_t low = 0, high = count;
  for (std::int32_t round = 0; round < count; ++round) {
    std::int32_t middle = (high + low) / 2;
    if (node <= static_cast<std::int32_t>(entries[static_cast<std::size_t>(middle)].firstNode)) {
      low = middle + 1;
      middle = high;
    }
    high = middle;
    if (!(low < high)) break;
  }
  return low - 1 >= 0 ? low - 1 : count - 1;
}

// The section a record picks from (0x241820): the second record's is section 1; the first's is section 2 or 3 by the parity of the car's lap less one (a lap below 1 counts as the first).
inline std::uint8_t demoSectionOf(int index, std::int32_t lap) {
  if (index != 0) return 1;
  const std::int32_t before = lap - 1 < 0 ? 0 : lap - 1;
  return static_cast<std::uint8_t>(2 + (before & 1));
}

inline const DemoEntry& demoEntryOf(const DemoPath& path, const DemoRecord& record) {
  if (record.section < 1 || record.section > kDemoSections) throw SimFault("demo camera: a record that has picked no section");
  const auto& entries = path.sections[static_cast<std::size_t>(record.section) - 1];
  if (record.entry >= entries.size()) throw SimFault("demo camera: a record's entry is not in its section");
  return entries[record.entry];
}

// 0x2418A0: the record picks the entry the car's node is in, in the section its view and the car's lap give, and holds it.
inline void pickDemoEntry(DemoRecord& record, int index, const DemoCarWords& car, const DemoPath& path) {
  const std::uint8_t section = demoSectionOf(index, car.lap);
  const auto& entries = path.sections[static_cast<std::size_t>(section) - 1];
  if (entries.empty()) throw SimFault("demo camera: a section with no entries");
  record.section = section;
  record.entry = static_cast<std::uint32_t>(demoEntryAt(entries, car.node));
  record.state = kDemoRecordHolding;
  record.picked = true;
}

// What the record step reads of the race besides the car.
struct DemoCourseWords {
  std::int32_t nodeCount = 0;   // the course's nodes (gp - 0x592C)
  bool reverse = false;        // the hub's reverse word (+0x10), nonzero when the course runs in reverse: the car drives up the node numbers
};

// 0x2418E0: one tick of record `index`: it clears its `picked` flag, picks an entry when it has none or when the car has left its entry's range, and plays a moving shot: from the tick the car is past
// the margin of the range, `counter` counts the shot's ticks and `eased` is `ease((counter * demoTickScale) / span)` (0 while it is not playing).
inline void stepDemoRecord(DemoRecord& record, int index, const DemoCarWords& car, const DemoPath& path, const DemoCourseWords& course, const CameraConstants& constants) {
  record.picked = false;
  if (record.state == kDemoRecordEmpty) pickDemoEntry(record, index, car, path);
  const DemoEntry* entry = &demoEntryOf(path, record);
  const DemoSpan span = demoSpanOf(entry->shot.nodeHint, car.fraction, course.nodeCount, entry->firstNode, entry->lastNode, car.node, course.reverse);
  if (span == DemoSpan::Outside) {
    pickDemoEntry(record, index, car, path);
    entry = &demoEntryOf(path, record);
  } else if (record.state != kDemoRecordMoving && entry->shot.moving && span == DemoSpan::PastMargin) {
    record.state = kDemoRecordMoving;
    record.counter = 0;
  }
  if (record.state != kDemoRecordMoving) {
    record.counter = 0;
    record.eased = 0.0f;
    return;
  }
  const std::int32_t played = record.counter;
  record.counter = played + 1;
  const float divisor = entry->span != 0.0f ? entry->span : constants.demoDefaultSpan;
  record.eased = introEase((static_cast<float>(played + 1) * constants.demoTickScale) / divisor, entry->shot.easeA, entry->shot.easeB);
}

// 0x2429D0's last lines: the byte it stores for the sound driver (`current` is its value now) when the shot's record carries the demo's switch: the record's level plus one, but a level of 2 or 3 only at the
// tick the entry was picked (`picked`). `picked` is the record's flag the game passes as the call's last argument.
inline std::uint8_t demoShotNotice(const ShotEffects& effects, bool picked, std::uint8_t current) {
  if (!effects.notice) return current;
  if (effects.noticeLevel < 2 || picked) return static_cast<std::uint8_t>(effects.noticeLevel + 1);
  return current;
}

}  // namespace kamata::sim
