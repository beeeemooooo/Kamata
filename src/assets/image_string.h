#pragma once
// Text by address from the executable: the strings of its data section (the HUD's signs, the menus' words), read at load for a release's addresses; no string of the game is in the program.
#include <cstdint>
#include <string>

#include "assets/executable_image.h"
#include "core/outcome.h"

namespace kamata::assets {

// The longest string the program reads in one go (the longest the menus' words are is well below it).
inline constexpr std::uint32_t kLongestImageString = 256;

// The NUL-terminated string at `address`, its bytes as they are (the text routine's control codes 7 and 10 included), without its terminator (it may be empty). Fails, saying the address and
// why, for bytes the image does not hold and for no terminator within `longest` bytes. A read that fails leaves the reader's own status failed too.
core::Outcome<std::string> readImageString(ImageReader& reader, std::uint32_t address, std::uint32_t longest = kLongestImageString);

}  // namespace kamata::assets
