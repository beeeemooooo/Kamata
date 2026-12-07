#pragma once
// The two casts between the game's words (unsigned 32 bits) and the signed values the code compares (D1946 4, D1947 9): one definition for the screens and kit pieces that used to carry a private copy each. A file
// takes them with `using kit::ext::cast::asInt;` (a namespace-level using-declaration), so that a file that still has its own copy cannot be made ambiguous by including this header.
#include <cstdint>

namespace kamata::ui::menu::kit::ext::cast {

constexpr std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
constexpr std::uint32_t asWord(std::int32_t v) { return static_cast<std::uint32_t>(v); }

}  // namespace kamata::ui::menu::kit::ext::cast
