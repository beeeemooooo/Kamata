#pragma once
// The record time a race starts from (the best lap's start value, `Race::bestLap`, world +0x864): what `0x27FCD8` copies from the front end's record tables (the save's, in the original) into the hub's
// word 0x1DC0994 at the race's set-up, and what the rules (`0x214D30`) then beat. With no memory card the tables hold the executable's own defaults (`0x27A3E8` writes them from two 7-word tables of the
// executable's data at 0x32DAB8 and 0x32DAD8, read in Ghidra 2026-11-13; the first's last three words, 0x2C21D, 0x3A0C5 and 0x3FE85, are the first-class table's second column, which 0x27FCD8 does not read for mode 0): the HUD's best-lap row shows the record from the first tick and the first lap at or under it sets the best lap.
//
// Ported from the executable here: mode 0 (the Grand Prix; `defaultBestLap`). The other modes' words are the recordings' values for the courses the recordings hold (`recordStartOf`, K6 H1b, D1120); a race of another
// mode and course keeps the start value 0 (register row D1100). V1 reads each recording's own value from the oracle's hub, so the lockstep does not need them.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/race_mode.h"
#include "sim/race.h"

namespace kamata::sim {

// 0x32DAB8: the Grand Prix's record of the first class, by round (0 to 3): 0'59"765, 1'18"765, 1'26"765, 2'12"765.
inline constexpr std::array<std::int32_t, 4> kFirstClassRecords{0xE975, 0x133AD, 0x152ED, 0x2069D};
// 0x32DAD8: the record of a course group (0 to 6) for the classes after the first (`0x1E2D39C`, the table that `0x27FCD8` reads with the group and, for the reverse course, seven more: the two halves are equal).
inline constexpr std::array<std::int32_t, 7> kGroupRecords{0x100E5, 0x15EA5, 0xDDBD, 0x11855, 0x13795, 0x1DBA5, 0x87CD};

// The record a race of `mode` on course group `group` (`surfaceWord`) starts from, for the Grand Prix's class and round words (`menuClass` 0x1E2D14A, `menuRound` 0x1E2D14E); nothing where it is not ported or the
// words name no entry. `0x27FCD8` indexes with `group + 7 x reverse` into a table of fourteen; the halves are equal, so the direction does not matter.
inline std::optional<std::int32_t> defaultBestLap(core::RaceMode mode, std::uint32_t group, std::int32_t menuClass, std::int32_t menuRound) {
  if (mode != core::RaceMode::GrandPrix) return std::nullopt;
  if (menuClass != 0) return group < kGroupRecords.size() ? std::optional<std::int32_t>(kGroupRecords[group]) : std::nullopt;
  if (menuRound < 0 || static_cast<std::size_t>(menuRound) >= kFirstClassRecords.size()) return std::nullopt;
  return kFirstClassRecords[static_cast<std::size_t>(menuRound)];
}

// What a race of `mode` on course group `group` and direction `reverse` starts its records from, for the modes the oracle recorded (K6 H1b, register D1120): the best lap and, for the time attack, the three section
// times to beat. The values are the hub's words in the recordings (`0x27FCD8` copies them from the front end's tables, which with no card hold the executable's defaults), read from the start blocks of `k6-ta`, `k6-ta-reverse`,
// `k6-free`, `k6-duel`, `k6-battle`, `k6-pacman`, `k6-trial99` and `k6-two` (all on course group 2 but the duel's, the Battle Royal's and the 99 Trial's own, which the table does not depend on); the code's reading of 0x27FCD8 says
// which word indexes what (the time attack by group and direction, the free run and the two-player race by group, the duel by opponent (the recordings hold opponents 0 and 4, whose word is the same 75,765), Pac-Man and the 99 Trial by nothing). A race of a mode and group the recordings do not hold
// has no entry: it keeps the start value 0 as before.
struct RecordStart {
  std::int32_t bestLap = 0;
  std::array<std::int32_t, 3> sections{kNoSectionTime, kNoSectionTime, kNoSectionTime};
};

inline std::optional<RecordStart> recordStartOf(core::RaceMode mode, std::uint32_t group, bool reverse, std::int32_t menuClass, std::int32_t menuRound) {
  using core::RaceMode;
  constexpr std::uint32_t kRecordedGroup = 2;
  switch (mode) {
    case RaceMode::GrandPrix: {
      const std::optional<std::int32_t> lap = defaultBestLap(mode, group, menuClass, menuRound);
      if (!lap) return std::nullopt;
      return RecordStart{*lap};
    }
    case RaceMode::Duel: return RecordStart{75765};
    case RaceMode::TimeAttack:
      if (group != kRecordedGroup) return std::nullopt;
      return reverse ? RecordStart{55765, {19188, 18905, 17672}} : RecordStart{54765, {17733, 19222, 17810}};
    case RaceMode::FreeRun:
    case RaceMode::TwoPlayers:
      if (group != kRecordedGroup || reverse) return std::nullopt;
      return RecordStart{54765};
    case RaceMode::NinetyNineTrial: return RecordStart{599999};
    case RaceMode::PacMan: return RecordStart{55765};
    case RaceMode::Demo: break;
  }
  return std::nullopt;
}

}  // namespace kamata::sim
