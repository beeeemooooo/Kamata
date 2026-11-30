#include "career/rules/mode_gate.h"

#include "career/codec.h"

namespace kamata::career {
namespace {

constexpr std::uint32_t kItemBase = 0x28;
constexpr std::size_t kModeFlagsAt = 0x40;  // slot offset of `mode_unlocked` (SAVE.md 4.1)

}  // namespace

std::uint32_t mode_list_item(const Record& r, std::int32_t row) {
  // The game reads the flags as a run of bytes of the slot from `mode_unlocked` on; so does this, from the slot's own bytes.
  const auto bytes = encode_record(r);
  std::uint32_t item = static_cast<std::uint32_t>(row) + kItemBase;
  std::uint32_t bound = static_cast<std::uint32_t>(row) + 1;  // 32-bit wrapping, as the game's
  for (std::int32_t i = 0; static_cast<std::int32_t>(bound) > i; ++i) {
    const std::size_t at = kModeFlagsAt + static_cast<std::size_t>(i);
    if (at >= bytes.size()) break;  // past the slot: outside what the game's list can reach
    if (bytes[at] == 0) {
      ++bound;
      ++item;
    }
  }
  return item;
}

bool car_group_reached(const Record& r, CarGroup group) {
  const std::size_t first = group == CarGroup::First ? 0 : 1;
  for (std::size_t i = 0; i < 6; ++i)
    if (static_cast<std::int8_t>(r.car_state[first + 3 * i]) >= 2) return true;
  return false;
}

ModeGateResult mode_list_gate(const Record& r, std::uint32_t item) {
  if (!car_group_reached(r, CarGroup::First) && (item == 0x2A || item == 0x2C || item == 0x27)) return {ModeGate::ShutByGroup0, 0x27};
  if (!car_group_reached(r, CarGroup::Second) && (item == 0x2D || item == 0x31)) return {ModeGate::ShutByGroup1, 0x31};
  return {ModeGate::Open, item};
}

}  // namespace kamata::career
