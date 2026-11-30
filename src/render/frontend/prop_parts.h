#pragma once
// Which part of the props file a placement draws on a tick (the rule of the game's draw `0x221550`, docs/behaviour/course-draw-passes.md 9.1), a pure function of the placement's kind and the
// props' lit state (`view::PropFacts`).
//  kinds 0, 2, 5     the start gantry's green lamps: part `kind`, drawn while the green fade is not 0
//  kinds 1, 3, 6     its red lamps: part `kind`, while the red fade is not 0
//  kind 4            its yellow lamps: part 4, while the yellow fade is not 0
//  kind 7, 0xC       the board (7) and the roadside sign (0xC) while the hub's reverse word is zero: the part `message` (`sign`) names, none when it is -1
//  kinds 0x14, 0x15  the same two while the word is not zero (`reverse`)
// The kinds of the other records (8 to 0xB, 0xD to 0x13) are drawn by the original as whatever part it drew last; no course group holds one (checked at load), and none is drawn here.
#include <cstdint>
#include <optional>

#include "view/view_facts.h"

namespace kamata::render {

inline constexpr std::uint32_t kLastPropPart = 0x13;   // the highest part a lamp, a board or a sign names (the sign 0x12 is raised by one when it repeats the last)

inline constexpr bool isPlacementKind(std::uint32_t kind) { return kind <= 7 || kind == 0xC || kind == 0x14 || kind == 0x15; }

inline std::optional<std::uint32_t> propPartOf(std::uint32_t kind, const view::PropFacts& props) {
  const auto named = [](std::int32_t id) -> std::optional<std::uint32_t> {
    if (id < 0) return std::nullopt;
    return static_cast<std::uint32_t>(id);
  };
  switch (kind) {
    case 0: case 2: case 5: return props.greenFade != 0 ? std::optional<std::uint32_t>(kind) : std::nullopt;
    case 1: case 3: case 6: return props.redFade != 0 ? std::optional<std::uint32_t>(kind) : std::nullopt;
    case 4: return props.yellowFade != 0 ? std::optional<std::uint32_t>(kind) : std::nullopt;
    case 7: return props.reverse ? std::nullopt : named(props.message);
    case 0xC: return props.reverse ? std::nullopt : named(props.sign);
    case 0x14: return props.reverse ? named(props.message) : std::nullopt;
    case 0x15: return props.reverse ? named(props.sign) : std::nullopt;
    default: return std::nullopt;
  }
}

}  // namespace kamata::render
