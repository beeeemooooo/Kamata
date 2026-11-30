#pragma once
// The result history insert (rule RL03; the game's `0x28B990`): after a race the newest result goes to the front of the 30-entry history, the older ones move
// back one place, and the career's race counter goes up to 9,999. (The decompiler shows the time word stored before the entries move; the code keeps it in a
// register and stores it into the front entry last, so every older entry keeps its own time: the V0 case against `0x28B990` settled it.)
#include <cstdint>

#include "career/record.h"

namespace kamata::career {

struct HistoryPush {
  std::uint8_t mode_kind = 0;           // low nibble of the first byte
  std::uint8_t mode_code = 0;           // high nibble of the first byte (Grand Prix: difficulty * 5 + class, challenge: the opponent)
  std::uint8_t result = 0;              // Grand Prix: position, 0 is first
  std::uint32_t detail = 0;             // the round (Grand Prix) or the best lap: the fourth argument
  std::uint8_t car = 0;                 // the car's id byte, from the game's table by the record's `selected_car` (looked up by the caller)
  std::uint8_t course = 0;              // the race's course word
  std::uint8_t direction = 0;           // the race's direction word; the entry holds course + 7 * direction
  std::uint32_t time_word = 0;          // see `history_time_word`
};

// The time word of the new entry by the race kind (the game's word outside the record): kind 4 takes `kind4_value` (what `0x27FC88` returns), kind 5
// takes 0 unless `kind5_sub` is 4, every other kind takes `shared_value` (the race's result word `0x1DC098C`).
std::uint32_t history_time_word(std::uint32_t race_kind, std::uint32_t kind5_sub, std::uint32_t kind4_value, std::uint32_t shared_value);

void push_history(Record& record, const HistoryPush& push);

}  // namespace kamata::career
