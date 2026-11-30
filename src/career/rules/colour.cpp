#include "career/rules/colour.h"

namespace kamata::career {

std::uint32_t packed_team_colour(const Record& r, std::uint32_t index) {
  std::uint32_t remapped = index;
  if (r.emblem_index == 1)
    remapped = static_cast<std::int32_t>(index) > 1 ? 1u : 0u;
  else if (r.emblem_index == 0)
    remapped = index == 1 ? 1u : 0u;
  if (r.colour_slot < 0 || static_cast<std::size_t>(r.colour_slot) >= r.team_colours.size() || remapped >= r.team_colours[0].size()) return 0;
  const Rgb c = r.team_colours[static_cast<std::size_t>(r.colour_slot)][remapped];
  return c.r + (static_cast<std::uint32_t>(c.b) + 30u) * 0x10000u + (static_cast<std::uint32_t>(c.g) + 30u) * 0x100u + 0x8000001Eu;
}

}  // namespace kamata::career
