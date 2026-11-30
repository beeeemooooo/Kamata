#pragma once
// A word of the executable's code read as an instruction, for the loaders that take numbers from a fixed run of stores of immediates (the table of ranges, the sound levels' bases): the
// loader checks each place against the template of the release it knows and refuses a different word (docs/formats/EXECUTABLE.md 4). It does not run the code.
#include <cstdint>
#include <cstdio>
#include <string>

#include "assets/executable_image.h"

namespace kamata::load {

inline constexpr std::uint32_t kOpAddiu = 9, kOpOri = 13, kOpLui = 15, kOpLw = 35, kOpSw = 43;

struct CodeWord {
  std::uint32_t op, rs, rt, imm;  // `imm` as the halfword the instruction holds
};

inline CodeWord decodeCodeWord(assets::ImageReader& reader, std::uint32_t pc) {
  const std::uint32_t w = reader.u32(pc);
  return {w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF};
}

// `addiu rt,zero,imm` or `ori rt,zero,imm`: a number made into a register.
inline bool isImmediateFromZero(const CodeWord& w) { return (w.op == kOpAddiu || w.op == kOpOri) && w.rs == 0; }

// The number such an instruction makes: addiu sign-extends its halfword, ori does not.
inline std::int32_t immediateOf(const CodeWord& w) { return w.op == kOpAddiu ? static_cast<std::int16_t>(w.imm) : static_cast<std::int32_t>(w.imm); }

inline std::string codePlace(std::uint32_t pc) {
  char text[16];
  std::snprintf(text, sizeof text, "0x%X", pc);
  return text;
}

}  // namespace kamata::load
