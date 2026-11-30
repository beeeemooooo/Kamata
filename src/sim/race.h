#pragma once
// The game's car classes and places as the computer drivers' logic tells them apart (assumed from what the code does
// with them; the names say what they are used for). Named once for catch_up.h, chase.h and rev_band.h. The race modes are in race_mode_rules.h.
#include <array>
#include <cstdint>

namespace kamata::sim {

inline constexpr std::int32_t kRegularClassLimit = 12;   // classes below this get the regular logic (rev_band.h)
inline constexpr std::int32_t kFirstFlaggedClass = 12;   // four classes from here have a status flag (catch_up.h)
inline constexpr std::int32_t kFlaggedClassCount = 4;
inline constexpr std::int32_t kFollowingClass = 13;      // 0xD: follows the leader
inline constexpr std::int32_t kBlockingClass = 15;       // 0xF: only the first pulse of chase.h
inline constexpr std::int32_t kVariantClass = 17;        // 0x11: counts as the following class when its variant is 0
inline constexpr std::int32_t kBurstVariant = 3;         // 0x205D38: the variant of that class that throws particle bursts
inline constexpr std::int32_t kLeadingPlaces = 2;        // places below this are the leading ones

// The cars of the race are kept in a list; the arrays the game sorts them in have room for this many.
// 0x27FCD8: the start value of the best lap's section times: none.
inline constexpr std::int32_t kNoSectionTime = 0x7FFFFFFF;

inline constexpr std::int32_t kMaxRaceCars = 14;
// Whether the race's count of cars fits the arrays the original keeps for them (the lists, the ring, the sorted keys): the stages that go over the cars
// index them up to the count, and the original indexes past them otherwise.
template <class RaceRecord>
constexpr bool raceCountFits(const RaceRecord& race) { return race.carCount >= 0 && race.carCount <= kMaxRaceCars; }
using RaceKeys = std::array<std::int32_t, kMaxRaceCars>;  // one value per car, by list index
using RaceList = std::array<std::int32_t, kMaxRaceCars>;  // list indices of cars

inline RaceList identityList(std::int32_t count) {
  RaceList list{};
  for (std::int32_t i = 0; i < count; ++i) list[static_cast<std::size_t>(i)] = i;
  return list;
}

// 0x215758 ranks the cars only while the game's state word is under 4.
inline bool ranksInGameState(std::int32_t state) { return state < 4; }

}  // namespace kamata::sim
