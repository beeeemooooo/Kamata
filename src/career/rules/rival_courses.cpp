#include "career/rules/rival_courses.h"

namespace kamata::career {

namespace {
constexpr std::uint8_t kBeaten = 0xFF;
constexpr std::size_t kSecondMode = 1;
}  // namespace

bool beatRivalCourse(Record& record, int time_attack_class, std::size_t rival, std::uint8_t course) {
  if (time_attack_class < 0 || time_attack_class >= 2 || rival >= kRivalCount) return false;
  std::uint8_t& rival_course = record.rival_course[static_cast<std::size_t>(time_attack_class) + 2 * rival];
  if (rival_course != course) return false;
  record.challenge_state[rival] = static_cast<ChallengeState>(static_cast<std::uint8_t>(record.challenge_state[rival]) + 1);
  rival_course = kBeaten;
  return true;
}

bool openRivalChallenge(Record& record, std::size_t rival) {
  if (rival >= kRivalCount || record.challenge_state[rival] != ChallengeState::Available) return false;
  record.challenge_open_count += 1;
  if (record.mode_unlocked[kSecondMode] == 0) {
    record.mode_unlocked[kSecondMode] = 1;
    record.mode_unlocked_count += 1;
  }
  return true;
}

}  // namespace kamata::career
