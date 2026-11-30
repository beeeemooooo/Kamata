#pragma once
// K8, the ending (docs/status/k8/ending.md): the staff roll's names, `0x247560`'s four text calls a line (dark, light, light, dark copies 8 units apart). The game draws them under the state the roll's beams
// `0x2471D8` set in the same ordering slot (ALPHA_2 = 0x48: the colour times its alpha, added), so the four copies of a line add up to white. The screen makes its calls at these sites; the layer builder draws the
// text of these sites adding. One owner for the fact, read by both sides.
#include <array>
#include <cstdint>

namespace kamata::view::ending_roll {

inline constexpr std::array<std::uint32_t, 4> kLineSites = {0x247608, 0x247624, 0x247640, 0x24765C};

// The text routine's descriptors of the names' fonts (0x76, 0x77, 0x79 and 0x7A in fixed point; trace k8-end-c), whose letters are the ending's texture 0x39.
inline constexpr std::array<std::int32_t, 4> kFontDescriptors = {18, 19, 21, 22};

constexpr bool isLineSite(std::uint32_t site) {
  for (const std::uint32_t s : kLineSites)
    if (s == site) return true;
  return false;
}

}  // namespace kamata::view::ending_roll
