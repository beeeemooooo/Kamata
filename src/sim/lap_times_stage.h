#pragma once
// The lap and section times of the race (K3 S2, docs/behaviour/rules.md 3): 0x214D30 (a player's car), 0x2153E8 (a computer-driven car), 0x2149E0 (a section
// done) and 0x214900 (the zone a car enters), over the race record's tables. The times are the HUD's, but they draw from the first random stream the tree reads
// (the shown time's last digit, lap_clock.h), so the draws are kept in the original's order. Roles are assumed from the arithmetic.
//
// The second player (the two-player race, K6 M2, docs/research/k6-modes.md; the original's 0x214D30 is one function over the player index `p`, the car's word +0xE1C, `Car::padWord`): its
// tables are the second half of the first player's (frames and milliseconds from lap 50, stamps from slot 150: 50 laps each when two play, so a lap above 50 is refused, the original writes past
// the table), its sign timers are the next pair of each of the four, its sums, section words and best laps the next of each, and race mode 6 adds the leader of the last tick's ranks, no zone,
// and the clock of a section done stored in the other player's stamps. A checkpoint race is refused (no recording runs one: register row D66). The callees are in rules_view.h.
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/race_mode.h"
#include "sim/car_record.h"
#include "sim/checkpoint_stage.h"
#include "sim/lap_clock.h"
#include "sim/race.h"
#include "sim/race_end.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"
#include "sim/rules_view.h"

namespace kamata::sim {

inline constexpr std::int32_t kLapCap = 0x34BBF;   // the most ticks a lap's counter holds
inline constexpr std::size_t kLapTableLaps = 100, kSectionsOfLap = 3;

namespace lap_times_detail {

// The word of the section stamps for the section `otherStanding` of lap `previousLap` (the original indexes `otherStanding + 3 x previousLap - 3` from the table);
// nothing when it lies outside the hundred laps (the original writes past them).
// The laps a player's tables hold: the hundred of a race of one player, half of them for each of two (`lapLimit`).
inline std::size_t lapLimit(const Race& race) { return race.playerCount > 1 ? kLapTableLaps / 2 : kLapTableLaps; }

// A player's rows of the shared tables (`player` is the car's word +0xE1C: 0, or 1 when two play): the first lap of its frames and milliseconds, the first of its section stamps, the first of
// its three section words, and the offset of its pair in each of the sign timers.
struct PlayerRows {
  std::size_t lap = 0, stamp = 0, section = 0, sign = 0, player = 0;
};

inline constexpr PlayerRows playerRows(std::size_t player, std::size_t lapsPerPlayer) {
  return {player * lapsPerPlayer, player * lapsPerPlayer * kSectionsOfLap, player * kSectionsOfLap, 2 * player, player};
}

// The player's tables, or nothing for a car that is no player the race has tables for.
inline std::optional<PlayerRows> rowsOf(const Race& race, const Car& car) {
  const std::size_t player = car.padWord;
  if (player >= 2 || player >= static_cast<std::size_t>(race.playerCount < 1 ? 1 : race.playerCount)) return std::nullopt;
  return playerRows(player, lapLimit(race));
}

inline std::optional<std::size_t> stampSlot(const Race& race, const Car& car) {
  const auto sections = static_cast<std::int32_t>(kSectionsOfLap);
  const std::int32_t index = static_cast<std::int32_t>(car.otherStanding) + sections * static_cast<std::int32_t>(car.previousLap) - sections;
  if (index < 0 || static_cast<std::size_t>(index) >= lapLimit(race) * kSectionsOfLap) return std::nullopt;
  return static_cast<std::size_t>(index);
}

inline std::size_t lapSlot(std::int32_t lap) {
  const auto laps = static_cast<std::int32_t>(kLapTableLaps);
  return static_cast<std::size_t>((lap + laps - 1) % laps);
}

// The sign goes up when a section is done in a lap up to the last, unless a checkpoint race is in its end modes.
inline bool signAllowed(const Race& race, const Car& car) {
  return static_cast<std::int32_t>(car.lap) <= race.lapThreshold && (race.checkpointRace == 0 || race.gameMode < kModeFinished);
}

// The voice a finishing player's place picks (race mode 0): the place is 0 for the winner; `limit` is `RulesData::finishRankLimit`.
inline std::int32_t finishVoice(std::int32_t rank, std::int32_t limit) {
  if (rank == 0) return 0x13A;
  if (rank < limit) return rank < 3 ? (limit == 2 ? 0x10E : 0x13B) : 0x10E;
  return 0x13C;
}

// The voice for the laps to go (`laps` is the threshold less the car's lap, plus one); 0 for none.
inline std::int32_t lapsToGoVoice(std::int32_t laps) {
  switch (laps) {
    case 5: return 0x133;
    case 3: return 0x131;
    case 2: return 0x130;
    case 4: return 0x132;
    case 10: return 0x135;
    case 6: return 0x134;
    case 0x32: return 0x111;
    case 99: return 0x110;
    default: return 0;
  }
}

}  // namespace lap_times_detail

// 0x2149E0: the section `otherStanding` of lap `previousLap` is done.
template <RulesCallees C>
RulesOutcome stepSectionDone(Race& race, const Car& car, const RulesView& view, C& callees) {
  using namespace lap_times_detail;
  const auto section = static_cast<std::size_t>(car.otherStanding);
  const std::optional<std::size_t> slot = stampSlot(race, car);
  const std::optional<PlayerRows> rows = rowsOf(race, car);
  if (section >= kSectionsOfLap || !slot) return RulesOutcome::TableOverrun;
  if (!rows) return RulesOutcome::NoPlayerTables;
  const std::size_t marks = rows->section;
  race.sectionMarks[marks + section] = race.lapMilliseconds[rows->lap + lapSlot(static_cast<std::int32_t>(car.previousLap))];
  race.sectionSpans[marks + section] = section == 0 ? race.sectionMarks[marks] : race.sectionMarks[marks + section] - race.sectionMarks[marks + section - 1];
  if (static_cast<std::int32_t>(car.lap) <= race.lapThreshold && raceModeOf(race) == core::RaceMode::TimeAttack) race.signTimers[kSignTarget + rows->sign] = kSignTicks;
  if (race.bestChanged != 0) {
    for (std::size_t k = 0; k < kSectionsOfLap; ++k) race.bestLapSectionsBefore[k] = race.bestLapSections[k];
    race.bestChanged = 0;
  }
  std::int32_t& stamp = race.sectionStamps[rows->stamp + *slot];
  if (stamp >= 1) {
    race.signTimers[kSignShown + rows->sign] = displayMilliseconds(race.raceClock - stamp, view.lapClockStep, callees.draw());
    if (signAllowed(race, car)) race.signTimers[kSignTarget + rows->sign] = kSignTicks;
  }
  if (stamp == 0) stamp = -race.raceClock;
  // Two players: the other player's stamp of the same section is this player's clock, so that the second to cross shows its gap to the first (after the stamp logic above, unconditionally).
  if (raceModeOf(race) == core::RaceMode::TwoPlayers) race.sectionStamps[playerRows(1 - rows->player, lapLimit(race)).stamp + *slot] = race.raceClock;
  race.signCountdown[rows->player] = kSignTicks;
  // The checkpoint race's time extension, last (D1080): while the race runs (game mode below 4, and the mode machine's seen mode not 4) and the table has a byte left, the
  // limit takes that byte's minutes, to the cap, the index moves on and the extension's voice starts.
  if (race.checkpointRace != 0 && race.gameMode < kModeFinished && race.modeSeen != kModeFinished && race.bonusIndex >= 0 &&
      static_cast<std::size_t>(race.bonusIndex) < view.data.timeExtensions.size()) {
    race.timeLimit += static_cast<std::int32_t>(view.data.timeExtensions[static_cast<std::size_t>(race.bonusIndex)]) * kExtensionTicksPerMinute;
    if (race.timeLimit > kExtendedLimitCap) race.timeLimit = kExtendedLimitCap;
    ++race.bonusIndex;
    callees.startExtensionVoice();
  }
  return RulesOutcome::Done;
}

// 0x214900: the zone a car has entered: with no zone (`zone == 0`) the first of the four whose first node the car has just passed (its number from 1, 0 for
// none), else whether it has passed the second node of the zone it is in.
inline std::int32_t zoneEntered(const Car& car, const RulesView& view, std::int32_t zone) {
  if (car.segmentChanged == 0) return 0;
  const auto crossed = [&](std::int32_t node) {
    return crossedNode(node, static_cast<std::int32_t>(car.previousNode), static_cast<std::int32_t>(car.node), view.checkpoint.reverse, view.checkpoint.nodeCount);
  };
  if (zone == 0) {
    for (std::size_t i = 0; i < kRuleZones; ++i) {
      const RuleZone& z = view.data.zones[i];
      if (z.first != z.second && crossed(z.first)) return static_cast<std::int32_t>(i) + 1;
    }
    return 0;
  }
  const RuleZone& z = view.data.zones[static_cast<std::size_t>(zone) - 1];
  return z.first != z.second && crossed(z.second) ? 1 : 0;
}

// 0x2153E8: a computer-driven car's sections: the lap and section step, and when a section was done the stamps of each player's table (the players in order, one table each).
template <RulesCallees C>
RulesOutcome stepCarSections(Race& race, Car& car, const RulesView& view, C& callees) {
  using namespace lap_times_detail;
  stepCheckpoint(car, view.checkpoint);
  if (car.otherStanding == car.standing || static_cast<std::int32_t>(car.previousLap) > race.lapThreshold) return RulesOutcome::Done;
  if (race.playerCount > 2) return RulesOutcome::NoPlayerTables;
  const std::optional<std::size_t> slot = stampSlot(race, car);
  if (race.playerCount > 0 && !slot) return RulesOutcome::TableOverrun;
  for (std::size_t player = 0; player < static_cast<std::size_t>(race.playerCount > 0 ? race.playerCount : 0); ++player) {
    const PlayerRows rows = playerRows(player, lapLimit(race));
    std::int32_t& stamp = race.sectionStamps[rows.stamp + *slot];
    if (stamp < 0) {
      race.signTimers[kSignRaise + rows.sign] = -displayMilliseconds(stamp + race.raceClock, view.lapClockStep, callees.draw());
      if (race.signTimers[kSignTarget + rows.sign] == 0 && signAllowed(race, car)) race.signTimers[kSignHold + rows.sign] = kSignTicks;
    }
    stamp = race.raceClock;
  }
  return RulesOutcome::Done;
}

// 0x2144C0, the end of the race (race-flow.md 3): it asks for mode 4 (once), sets the results wait to 240 ticks, keeps each player's place, lap and key for the voice and the
// results, clears the lap signs' timers 4 to 7 and hands each player's car the pad word its slot names (the car's `pulsePlanned` word, both halves: the autopilot's hand-over).
// Not here: the career total (0x24D008, the save's, K8: `RaceOutcome`'s distance), the pads' output words (`clearPadOutput`, run by `stepRaceEnd`'s caller) and the second
// player's `winnerFlag` (race mode 6: `twoPlayerWinner`, derived, D1096). The pad's type word `padKind` (0x1DC0A04) is written and read by nothing.
inline constexpr std::int32_t kResultsWait = 0xF0;
inline constexpr std::size_t kFirstEndedSign = 4, kEndedSigns = 4;  // `signTimers[4..7]` (0x1DC09C4 to 0x1DC09D0)

template <RulesCallees C>
void stepFinish(Race& race, C& callees) {
  if (race.modeSeen == kModeFinished) return;
  race.modeSeen = kModeFinished;
  race.modeWait = kResultsWait;
  for (std::int32_t i = 0; i < race.playerCount && i < 2; ++i) {
    const Car& car = callees.playerCar(i);
    const auto player = static_cast<std::size_t>(i);
    race.finishRank[player] = static_cast<std::int32_t>(car.rank);
    race.finishLap[player] = static_cast<std::int32_t>(car.lap);
    race.finishKey[player] = static_cast<std::int32_t>(car.trackKey);
  }
  for (std::size_t k = 0; k < kEndedSigns; ++k) race.signTimers[kFirstEndedSign + k] = 0;
  for (std::int32_t i = 0; i < race.playerCount && i < 2; ++i) {
    const std::uint32_t word = callees.padWordOf(i);  // the original stores the halfword twice, at +0xE48 and +0xE4A: one word of the car
    callees.playerCar(i).pulsePlanned = word | (word << 16);
  }
}

namespace lap_times_detail {

// The first part of 0x214D30: the frames the lap has taken and its shown milliseconds, and the sum of the laps' times.
template <RulesCallees C>
RulesOutcome countLapFrames(Race& race, const Car& car, const PlayerRows& rows, const RulesView& view, C& callees) {
  const auto lap = static_cast<std::int32_t>(car.lap);
  if (lap <= 0 || race.gameMode >= kModeFinished) return RulesOutcome::Done;
  if (static_cast<std::size_t>(lap) > lapLimit(race)) return RulesOutcome::TableOverrun;
  const std::size_t slot = rows.lap + lapSlot(lap);
  std::int32_t& frames = race.lapFrames[slot];
  frames = frames + 1;
  if (frames > kLapCap - 1) frames = kLapCap;
  race.lapMilliseconds[slot] = displayMilliseconds(frames, view.lapClockStep, callees.draw());
  race.lapSums[rows.player] = 0;
  for (std::int32_t i = 0; i < lap; ++i) race.lapSums[rows.player] += race.lapMilliseconds[rows.lap + static_cast<std::size_t>(i)];
  return RulesOutcome::Done;
}

// The zone the first player is in (0x214900 twice): entered, then left (a voice when it was in time). Only the first player of a race that is not the two-player race has one.
template <RulesCallees C>
void stepZone(Race& race, const Car& car, const PlayerRows& rows, const RulesView& view, C& callees) {
  if (rows.player != 0 || raceModeOf(race) == core::RaceMode::TwoPlayers) return;
  if (race.zoneNumber == 0) {
    if (const std::int32_t zone = zoneEntered(car, view, 0); zone != 0) {
      race.zoneNumber = zone;
      race.zoneStart = race.raceClock;
      race.zoneMilliseconds = 0;
      race.zoneTime = 0;
    }
  }
  if (car.contacts != 0 || car.againstEdge != 0) race.zoneNumber = 0;
  if (race.zoneNumber == 0) return;
  race.zoneTime = race.raceClock - race.zoneStart;
  if (zoneEntered(car, view, race.zoneNumber) == 0) return;
  race.zoneMilliseconds = displayMilliseconds(race.zoneTime, view.lapClockStep, callees.draw());
  if (!(view.data.zoneLimits[static_cast<std::size_t>(race.zoneNumber) - 1] < race.zoneMilliseconds)) callees.requestSound(8000);
  race.zoneNumber = 0;
}

// A lap has just been completed (`before` is the lap before it): the best lap and the best sections.
inline void recordBestLap(Race& race, std::uint32_t before, const PlayerRows& rows) {
  const std::int32_t time = race.lapMilliseconds[rows.lap + lapSlot(static_cast<std::int32_t>(before))];
  if (time <= race.bestLap) {   // the best lap and its sections are the race's: the better of both players
    race.bestLap = time;
    for (std::size_t k = 0; k < kSectionsOfLap; ++k) {
      race.bestLapSectionsBefore[k] = race.bestLapSections[k];
      race.bestLapSections[k] = race.sectionSpans[rows.section + k];
    }
    race.bestChanged = 1;
  }
  if (time <= race.bestLapMilliseconds[rows.player] || race.bestLapMilliseconds[rows.player] == 0) {
    race.bestLapMilliseconds[rows.player] = time;
    for (std::size_t k = 0; k < kSectionsOfLap; ++k) race.bestSectionSpans[rows.section + k] = race.sectionSpans[rows.section + k];
    race.bestLapNumber = static_cast<std::int32_t>(before);
  }
}

// The voice of a new lap for the leading player: the last lap, or the laps to go.
template <RulesCallees C>
void announceLap(const Race& race, const Car& car, const PlayerRows& rows, C& callees) {
  if (race.leaderPlayer != static_cast<std::int32_t>(rows.player)) return;
  const auto lap = static_cast<std::int32_t>(car.lap);
  if (race.lapThreshold == lap) {
    callees.requestSound(raceModeOf(race) == core::RaceMode::GrandPrix ? (car.rank != 0 ? 0x138 : 0x137) : 0x1F47);
  } else if (race.gameMode < kModeFinished && race.modeSeen != kModeFinished) {
    if (const std::int32_t voice = lapsToGoVoice(race.lapThreshold - lap + 1); voice != 0) callees.requestSound(voice);
  }
}

}  // namespace lap_times_detail

// 0x214D30: a player's car (the player is the car's word +0xE1C).
template <RulesCallees C>
RulesOutcome stepPlayerLap(Race& race, Car& car, const RulesView& view, C& callees) {
  using namespace lap_times_detail;
  if (raceModeOf(race) == core::RaceMode::FreeRun) {
    stepCheckpoint(car, view.checkpoint);
    return RulesOutcome::Done;
  }
  const std::optional<PlayerRows> found = rowsOf(race, car);
  if (!found) return RulesOutcome::NoPlayerTables;
  const PlayerRows rows = *found;
  if (const RulesOutcome counted = countLapFrames(race, car, rows, view, callees); counted != RulesOutcome::Done) return counted;
  if (race.signTimers[kSignTarget + rows.sign] > 0) --race.signTimers[kSignTarget + rows.sign];
  if (race.signTimers[kSignHold + rows.sign] > 0) --race.signTimers[kSignHold + rows.sign];
  if (race.signCountdown[rows.player] > 0) --race.signCountdown[rows.player];
  stepZone(race, car, rows, view, callees);
  const std::uint32_t before = stepCheckpoint(car, view.checkpoint);
  if (race.lapThreshold < static_cast<std::int32_t>(car.lap) && race.gameMode < kModeFinished) {
    stepFinish(race, callees);
    callees.setExitCode(kExitFinished);  // 0x1DDF590 = 0x20003, after the finish's voice in the original (nothing reads it in between)
    if (raceModeOf(race) == core::RaceMode::GrandPrix) callees.requestSound(finishVoice(race.finishRank[rows.player], view.data.finishRankLimit));
    else if (race.leaderPlayer == static_cast<std::int32_t>(rows.player)) callees.requestSound(0x10F);
  }
  if (car.otherStanding != car.standing) {
    if (const RulesOutcome outcome = stepSectionDone(race, car, view, callees); outcome != RulesOutcome::Done) return outcome;
  }
  if (before == car.lap) return RulesOutcome::Done;
  callees.carsSoundTheirMarks();   // the byte 0x1E36811 = 1 (0x2150E4), before the best lap
  if (static_cast<std::int32_t>(car.lap) > 1) recordBestLap(race, before, rows);
  announceLap(race, car, rows, callees);
  if (raceModeOf(race) == core::RaceMode::GrandPrix && before == 0) race.signTimers[kSignTarget + rows.sign] = kSignTicks;
  return RulesOutcome::Done;
}

// The winner of a two-player race (the original's word `winnerFlag`, 0x1DC0B6C, written once by 0x2144C0 in race mode 6 and read by the results and the replay's camera): player 1 when its place is not behind player 0's
// at the tick the race ended, else player 0. It is a function of `finishRank`, which nothing rewrites, so it needs no field of the record (the replay hashes of the other races stay as they are: D1096).
inline std::int32_t twoPlayerWinner(const Race& race) { return race.finishRank[1] <= race.finishRank[0] ? 1 : 0; }

}  // namespace kamata::sim
