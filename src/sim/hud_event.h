#pragma once
// The calls the HUD driver (0x218060, hud_driver.h) makes for the picture, in the order the original makes them: a record of what the HUD shows and what it
// draws, which the simulation never reads back (docs/behaviour/hud.md 1). The view layer folds them into the HUD's record (host/view_adapter) and the check
// against the generated driver compares exactly this list. One small struct per call, with the original's own arguments named; `flatten` gives the five words each call is hashed by (and printed by, in the check against the original); the call codes it uses are fixed, the former `HudCall` values, so the hash does not depend on the order of the alternatives.
#include <cstdint>
#include <variant>

namespace kamata::sim {

// The slots of a player's record that `Slot` calls name (slot 0, the best lap, is the rules': `Race::bestLap`), and the kinds `Banner` calls name.
inline constexpr std::int32_t kSlotTotal = 1, kSlotCountdown = 2, kSlotFirstRow = 3;
inline constexpr std::int32_t kBannerLap = 0, kBannerGain = 1, kBannerTime = 2, kBannerSection = 3, kBannerFirstLap = 4;

namespace hud_call {

// 0x251E20(player, revs, speed, gear, manual): the car's numbers; revs and speed truncated to int, the manual word the car body's.
struct Dynamics {
  std::int32_t player = 0, revs = 0, speed = 0, gear = 0, manual = 0;
  bool operator==(const Dynamics&) const = default;
};
// 0x251E08(player, place): the place (rank + 1).
struct Place {
  std::int32_t player = 0, place = 0;
  bool operator==(const Place&) const = default;
};
// 0x251DD0(code, value): a time slot of a player's record (1 total, 2 countdown, 3.. lap rows), in milliseconds.
struct Slot {
  std::int32_t player = 0, slot = 0, milliseconds = 0;
  bool operator==(const Slot&) const = default;
};
// 0x255E80(player): the message line.
struct Message {
  std::int32_t player = 0;
  bool operator==(const Message&) const = default;
};
// 0x254870(kind, value, timer): the lap sign, the gain sign, the time sign or the section sign (the `kBanner` kinds).
struct Banner {
  std::int32_t kind = 0, value = 0, timer = 0;
  bool operator==(const Banner&) const = default;
};
// 0x2538F0(player): the rest of the player's HUD.
struct Player {
  std::int32_t player = 0;
  bool operator==(const Player&) const = default;
};
// 0x2564E0(world count): the results' overlay.
struct Results {
  std::int32_t worldCount = 0;
  bool operator==(const Results&) const = default;
};
}  // namespace hud_call

using HudEvent = std::variant<hud_call::Dynamics, hud_call::Place, hud_call::Slot, hud_call::Message, hud_call::Banner, hud_call::Player, hud_call::Results>;

// A call as its fixed code (0 Dynamics, 1 Place, 2 Slot, 3 Message, 4 Banner, 5 Player, 6 Results; 7 and 8, the signs' voice starts, are not calls of the list since K4 I2: they are the driver's callee's) and five words: the form the events hash mixes and the check against the original prints. A call with fewer
// arguments has zeros after them.
struct HudEventWords {
  std::uint8_t call = 0;
  std::int32_t a = 0, b = 0, c = 0, d = 0, e = 0;
};

static_assert(std::variant_size_v<HudEvent> == 7, "a new call needs a code in flatten (and the events hash changes)");

inline HudEventWords flatten(const HudEvent& event) {
  struct Visitor {
    HudEventWords operator()(const hud_call::Dynamics& v) const { return {0, v.player, v.revs, v.speed, v.gear, v.manual}; }
    HudEventWords operator()(const hud_call::Place& v) const { return {1, v.player, v.place}; }
    HudEventWords operator()(const hud_call::Slot& v) const { return {2, v.player, v.slot, v.milliseconds}; }
    HudEventWords operator()(const hud_call::Message& v) const { return {3, v.player}; }
    HudEventWords operator()(const hud_call::Banner& v) const { return {4, v.kind, v.value, v.timer}; }
    HudEventWords operator()(const hud_call::Player& v) const { return {5, v.player}; }
    HudEventWords operator()(const hud_call::Results& v) const { return {6, v.worldCount}; }
  };
  return std::visit(Visitor{}, event);
}

}  // namespace kamata::sim
