#pragma once
// What the lockstep tests read of the oracle's memory at the end of a tick (a `TraceImage`): a float matrix, a float vector, and the hub's words that choose the race. Shared by the tests that compare the
// picture's records with the original's draw record (`cull_lockstep`, `wheel_lockstep`; D102): one copy of the reads, so that a change of the hub's words is made once.
#include <cstdint>

#include "core/vec4.h"
#include "load/race_selection.h"
#include "select_memory.h"
#include "sim/race_mode_rules.h"
#include "trace_image.h"

namespace kamata::v4::trace_reads {

inline core::Mat4 matrixAt(const TraceImage& trace, std::uint32_t at) {
  core::Mat4 m;
  for (std::uint32_t row = 0; row < 4; ++row) {
    m.row[row] = {select_memory::readFloat(trace, at + 16 * row), select_memory::readFloat(trace, at + 16 * row + 4), select_memory::readFloat(trace, at + 16 * row + 8),
                  select_memory::readFloat(trace, at + 16 * row + 12)};
  }
  return m;
}

inline core::Vec4 vectorAt(const TraceImage& trace, std::uint32_t at) {
  return {select_memory::readFloat(trace, at), select_memory::readFloat(trace, at + 4), select_memory::readFloat(trace, at + 8), select_memory::readFloat(trace, at + 12)};
}

// The hub's words that choose the race, as `selectionOf` in tests/v1/disc_race_data.h reads them from a snapshot, here from the trace's memory.
inline load::RaceSelection selectionOf(const TraceImage& trace) {
  constexpr std::uint32_t kHub = 0x1DBFCE0, kPlayerCount = kHub + 0xAC, kPlayerMenu = kHub + 0xC0, kPlayerMenuStride = 0x70;
  load::RaceSelection s;
  const auto hub = [&](std::uint32_t at) { return static_cast<std::int32_t>(trace.read32(kHub + at)); };
  s.mode = sim::checkedRaceMode(hub(0));
  s.difficulty = hub(8);
  s.classWord = hub(0xC);
  s.reverse = hub(0x10) != 0;
  s.group = hub(0x18);
  s.courseSub = hub(0x1C);
  s.carCount = hub(0x34);
  s.playerCount = static_cast<std::int32_t>(trace.read32(kPlayerCount));
  s.computerCars = hub(0xB0);
  for (std::uint32_t p = 0; p < sim::kPlayerSpecCount; ++p) {
    const std::uint32_t menu = kPlayerMenu + p * kPlayerMenuStride;
    const auto word = [&](std::uint32_t at) { return static_cast<std::int32_t>(trace.read32(menu + at)); };
    s.players[p] = {word(0), word(4), word(0x10), word(0x14), word(0x18), word(0x1C), word(8)};
    for (std::uint32_t i = 0; i < 4; ++i)
      for (std::uint32_t c = 0; c < 3; ++c) s.players[p].ownColours[i][c] = word(0x30 + 16 * i + 4 * c);
  }
  return s;
}

}  // namespace kamata::v4::trace_reads
