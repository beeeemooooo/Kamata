#pragma once
// The original's spark table (docs/behaviour/fields-spark.md 1) as the test layer keeps it, now that the simulation holds no slot (D34, D451): the slot record, and the three
// functions of the update tree that work on it (0x2A2CA0 finds a free slot, 0x2A2CD8 starts a burst into the first free one, 0x2A3920 launches one spark into a place), over the
// view side's launch kernels (view/effects/spark_launch.h). The thunks run them on the guest's memory so that the V1 windows and V0 still compare the original's own slot table;
// `applySparkBurst` is the adapter that puts an event of the simulation (`sim::SparkBurstEvent`) into a slot, the proof that the event carries what the picture needs.
// Where each member sits in the game's block is the field map in thunks/spark_map.h. Plain values, copied with `=`.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/library_random.h"
#include "core/vec4.h"
#include "sim/events.h"
#include "view/effects/spark_launch.h"

namespace kamata::v1 {

inline constexpr std::int32_t kSparkSlotCount = 8;   // the original's table: a burst is refused when all eight are in use (D167; the log of the live bursts, sim/spark_burst_log.h, keeps eight too)
inline constexpr std::int32_t kSparkSlotRoom = 96;    // the places of a slot: a burst launches `view::kSparksPerBurst` of them

// The slot: a head of four bytes, then parallel arrays over the 96 places, a place being launched once its flag is 1.
struct SparkSlot {
  std::uint8_t inUse;         // the slot is taken
  std::uint8_t clearedOne;    // cleared by a burst; nothing in the tree reads it
  std::uint8_t launched;      // sparks launched: 0 when the slot is taken, +1 for each one launched
  std::uint8_t clearedThree;  // as clearedOne
  std::array<std::uint8_t, kSparkSlotRoom> life;
  std::array<core::Vec4, kSparkSlotRoom> pathFar;   // the position plus the velocity twice
  std::array<core::Vec4, kSparkSlotRoom> pathNear;  // the position plus the velocity
  std::array<core::Vec4, kSparkSlotRoom> position;
  std::array<core::Vec4, kSparkSlotRoom> velocity;
  std::array<std::uint8_t, kSparkSlotRoom> launchedFlag;
};

// The slots are reached through `slotAt(n)`, a callable that gives slot n of the table (a reference to a record the caller keeps), so that a caller holding the table lazily reads
// only the slots a call looks at (simstate.md 7.7).

// 0x2A2CA0: the first slot not in use, none when all eight are.
template <class SlotAt>
std::optional<std::int32_t> findFreeSparkSlot(SlotAt&& slotAt) {
  for (std::int32_t slot = 0; slot < kSparkSlotCount; ++slot)
    if (slotAt(slot).inUse == 0) return slot;
  return std::nullopt;
}

// 0x2A3920: one spark from `origin` along `direction` into place `index` (below the slot's room: the game's callers keep it so) of the slot, counted in the slot. The new count is
// the result, not masked to a byte as the one stored is.
inline std::uint32_t launchIntoSlot(SparkSlot& slot, std::size_t index, const core::Vec4& origin, const core::Vec4& direction, const view::SparkConstants& constants,
                                    core::LibraryRandomStream& random) {
  const view::SparkLaunch launch = view::launchSpark(origin, direction, constants, random);
  random = launch.random;
  slot.pathFar[index] = launch.spark.pathFar;
  slot.pathNear[index] = launch.spark.pathNear;
  slot.position[index] = launch.spark.position;
  slot.velocity[index] = launch.spark.velocity;
  slot.life[index] = launch.spark.life;
  slot.launchedFlag[index] = 1;
  const std::uint32_t launched = static_cast<std::uint32_t>(slot.launched) + 1u;
  slot.launched = static_cast<std::uint8_t>(launched);
  return launched;
}

// What the burst does to a taken slot, from an origin and a direction already normalised: the slot is taken (in use, its count of launched sparks and two other bytes cleared), 72
// sparks are launched from the origin moved by two draws each, along the direction, and the places from there to the slot's room are marked as not launched.
inline void fillSparkSlot(SparkSlot& slot, const core::Vec4& origin, const core::Vec4& direction, const view::SparkConstants& constants, core::LibraryRandomStream& random) {
  slot.inUse = 1;
  slot.clearedThree = 0;
  slot.clearedOne = 0;
  slot.launched = 0;
  for (std::size_t index = 0; index < static_cast<std::size_t>(view::kSparksPerBurst); ++index) {
    const core::Vec4 start = view::sparkStart(origin, random);
    launchIntoSlot(slot, index, start, direction, constants, random);
  }
  for (std::size_t index = static_cast<std::size_t>(view::kSparksPerBurst); index < static_cast<std::size_t>(kSparkSlotRoom); ++index) slot.launchedFlag[index] = 0;
}

// 0x2A2CD8: the first free slot is taken and filled; the direction is normalised in place. The result is the slot, none (and nothing changes) when all eight are in use. `origin` and
// `direction` may be the same vector, in which case the origin is the normalised direction, as the original reads it after normalising.
template <class SlotAt>
std::optional<std::int32_t> burstIntoFreeSparkSlot(SlotAt&& slotAt, core::Vec4& origin, core::Vec4& direction, const view::SparkConstants& constants, core::LibraryRandomStream& random) {
  const std::optional<std::int32_t> found = findFreeSparkSlot(slotAt);
  if (!found) return std::nullopt;
  direction = core::normalize(direction);
  fillSparkSlot(slotAt(*found), origin, direction, constants, random);
  return found;
}

// A burst of the simulation put into the first free slot: the launch replayed from the library generator's state before the burst, with the event's own (normalised) direction. The
// state the burst leaves is not returned: the simulation advanced its own by the burst's draws when it emitted the event. None when all eight are in use.
template <class SlotAt>
std::optional<std::int32_t> applySparkBurst(SlotAt&& slotAt, const sim::SparkBurstEvent& burst, const view::SparkConstants& constants) {
  const std::optional<std::int32_t> found = findFreeSparkSlot(slotAt);
  if (!found) return std::nullopt;
  core::LibraryRandomStream random{burst.libraryRandomBefore};
  fillSparkSlot(slotAt(*found), burst.origin, burst.direction, constants, random);
  return found;
}

}  // namespace kamata::v1
