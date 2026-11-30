#pragma once
// Text the game builds on its stack from constants in a function's code (the main menu's item labels, `0x275E78`): no address in the executable names the text, only the instructions that store its bytes
// (`lui`/`ori`/`addiu` to make a constant, `sw`/`sd`/`sh`/`sb` at `n($sp)`). The rule is lane K's (`src/ui/menu/kit/text_ref.h`): follow the function's straight-line opening (up to its first branch, jump or
// call) into a map from frame offset to byte, in program order (a later store wins); the labels are the maximal runs of nonzero bytes by offset, and slot `s` is the s-th run. No text is in the program: the
// bytes are read from the user's executable at load. The walks compare every label the screens draw with the oracle's bytes through the test module's reader, which follows the same rule (K8 U6, 2026-11-19:
// the earlier rule of 12-byte slots held for the main menu `0x275E78` only; the class list `0x262558` packs its names 9 bytes apart and drew nothing).
#include <cstdint>
#include <string>

#include "assets/executable_image.h"
#include "core/outcome.h"

namespace kamata::assets {

// The most instructions one function is followed for (a straight-line scan that stops at the first `jr $ra`).
inline constexpr std::uint32_t kInlineLabelScanLimit = 4096;

// The text of slot `slot` (from 1) of the function at `function`. Fails, saying why, for a function the image does not hold, a slot past the stores, or a function that writes no stack bytes.
core::Outcome<std::string> readInlineLabel(const ExecutableImage& image, std::uint32_t function, std::uint32_t slot);

}  // namespace kamata::assets
