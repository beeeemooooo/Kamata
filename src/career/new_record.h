#pragma once
// A fresh career entry (docs/formats/SAVE.md 4.3). The game's defaults (record times, names, colour presets, counters) are read from the
// user's executable at load by `host`; none is written in the source. `RecordDefaults` is the shape `host` fills: one complete template record
// for each difficulty, so the split of what depends on the difficulty is the data's, not a guess of this layer. `make_new_record` joins a
// template with the player's choices.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "career/record.h"
#include "career/save_file.h"
#include "core/outcome.h"

namespace kamata::career {

inline constexpr std::size_t kDifficultyCount = 3;

struct RecordDefaults {
  std::array<Record, kDifficultyCount> templates{};  // [difficulty]: every field a new entry starts with, names and difficulty aside
  // U1a (additive): which bytes of the slot the game's initialiser writes (1) and which it leaves as the record already held them (0: the options, the pad configuration; the game sets those at start-up). Empty
  // (all 0) means "unknown": `fresh_record` then takes the whole template. `make_new_record` does not read it.
  std::array<std::array<std::uint8_t, kSlotSize>, kDifficultyCount> written{};
};

struct NewEntry {
  std::string_view long_name;   // 1 to kLongNameMax characters
  std::string_view short_name;  // up to kShortNameMax characters; the name the record tables carry
  std::int8_t difficulty = 0;   // 0 to 2
};

// An empty, valid record: the difficulty's template with the player's names and the difficulty written in. A name's bytes after its terminator are
// zero (the policy of SAVE.md 4.3; the game leaves what the RAM held). The characters are the caller's: no code set is checked. Fails on an empty
// or too long long name, a first byte of zero (which marks an empty slot), a too long short name, or a difficulty outside 0..2.
// The record the game's initialiser leaves when the difficulty screen is left (`0x27A3E8` then the award list's clear `0x251620`) over the record the menus held (`previous`): every byte the initialiser writes
// comes from the difficulty's template, every other byte stays as `previous` had it (the options), the difficulty is written in and the award list is empty. The names are written by the initialiser when its mask says so (it
// copies an empty string over them) and otherwise keep what `previous` held; the name entry screen fills them. A difficulty outside 0..2 is clamped into it.
Record fresh_record(const RecordDefaults& defaults, const Record& previous, std::int8_t difficulty);

core::Outcome<Record> make_new_record(const RecordDefaults& defaults, const NewEntry& entry);

}  // namespace kamata::career
