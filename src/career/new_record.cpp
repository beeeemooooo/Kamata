#include "career/new_record.h"

#include <algorithm>

#include "career/codec.h"
#include "career/rules/awards.h"

namespace kamata::career {

Record fresh_record(const RecordDefaults& defaults, const Record& previous, std::int8_t difficulty) {
  const std::int8_t clamped = std::clamp<std::int8_t>(difficulty, 0, static_cast<std::int8_t>(kDifficultyCount) - 1);
  const std::size_t index = static_cast<std::size_t>(clamped);
  const std::array<std::uint8_t, kSlotSize>& mask = defaults.written[index];
  const bool known = std::any_of(mask.begin(), mask.end(), [](std::uint8_t b) { return b != 0; });
  Record r = defaults.templates[index];
  if (known) {   // the bytes the initialiser does not write keep the previous record's
    std::array<std::uint8_t, kSlotSize> bytes = encode_record(previous);
    const std::array<std::uint8_t, kSlotSize> fresh = encode_record(r);
    for (std::size_t i = 0; i < bytes.size(); ++i)
      if (mask[i] != 0) bytes[i] = fresh[i];
    r = decode_record(bytes);
  }
  r.difficulty = clamped;
  clear_awards(r);
  return r;
}

core::Outcome<Record> make_new_record(const RecordDefaults& defaults, const NewEntry& entry) {
  using Result = core::Outcome<Record>;
  if (entry.difficulty < 0 || entry.difficulty >= static_cast<std::int8_t>(kDifficultyCount)) return Result::failure("difficulty is outside 0..2");
  if (entry.long_name.empty() || entry.long_name.size() > kLongNameMax) return Result::failure("long name is empty or longer than 16 characters");
  if (entry.short_name.size() > kShortNameMax) return Result::failure("short name is longer than 8 characters");
  if (entry.long_name[0] == '\0') return Result::failure("long name starts with a NUL, which marks an empty slot");

  Record r = defaults.templates[static_cast<std::size_t>(entry.difficulty)];
  r.difficulty = entry.difficulty;
  r.name_long.fill(0);
  r.name_short.fill(0);
  std::copy(entry.long_name.begin(), entry.long_name.end(), r.name_long.begin());
  std::copy(entry.short_name.begin(), entry.short_name.end(), r.name_short.begin());
  return Result::success(std::move(r));
}

}  // namespace kamata::career
