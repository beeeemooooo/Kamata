#include "career/rules/distance.h"

#include "career/rules/awards.h"

namespace kamata::career {

void add_race_distance(Record& r, std::int32_t distance, std::uint32_t race_kind) {
  if (race_kind != kRaceKindNoDistanceB && race_kind != kRaceKindNoDistanceA) {
    const std::int32_t scaled = static_cast<std::int32_t>(static_cast<std::uint32_t>(distance) * 0x26Du);  // 32-bit wrap as the game's mult
    r.career_distance += static_cast<std::uint32_t>(scaled / 1000);
  }
  if (r.mode_unlocked[5] == 0 && r.career_distance > 499999u) {
    r.mode_unlocked[5] = 1;
    r.mode_unlocked_count = static_cast<std::uint8_t>(r.mode_unlocked_count + 1);
    raise_award(r, kAwardDistance500k, 0, 0, 0);
  }
  if (r.list_unlock_level == 10 && r.career_distance > 249999u) {
    r.list_unlock_level = 13;
    raise_award(r, kAwardDistance250k, 0, 0, 0);
  }
  if (r.mode_unlocked[6] == 0 && r.career_distance > 1499999u && r.gp_progress > 1) {
    r.mode_unlocked_count = static_cast<std::uint8_t>(r.mode_unlocked_count + 1);
    r.car_state[22] = CarState::Won;
    r.mode_unlocked[6] = 1;
    r.list_unlock_level = 14;
    raise_award(r, kAwardDistance1500k, 0, 0, 0);
  }
}

}  // namespace kamata::career
