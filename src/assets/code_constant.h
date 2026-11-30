#pragma once
// A constant of the game's code, named by the address of the instruction that makes it (read by `CodeConstants`, assets/code_constants.h; the release rows, assets/release.h, hold them).
#include <cstdint>

namespace kamata::assets {

// `second` is 0 for one instruction (`addiu` or `ori` with an immediate, read as the instruction's 16 bits) and the address of the `ori` that completes a `lui` at `first` (the 32-bit constant the pair builds);
// for a 64-bit constant (`readWide`) the last of its six instructions.
struct CodeConstant {
  std::uint32_t first = 0;
  std::uint32_t second = 0;
};

}  // namespace kamata::assets
