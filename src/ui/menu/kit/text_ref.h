#pragma once
// How a screen names text it draws, and how the text is found. Every string the game draws is the game's own and is read from the user's executable at load; none is written in Kamata's source or tests. A string
// argument of a kit call is a tagged word (view::text_ref, src/view/menu_calls.h); a screen makes one of these:
//
//   exeText(address)                       text at an address in the executable (the game passes `"..."` literals this way; a text width reads the same bytes).
//   stackCopyOfExeText(address)            text the game first copies onto its stack: the oracle shows a stack address, the text is the executable's at `address` (the main menu's welcome text: a table of 20 entries
//                                          of 56 bytes, copied by the game and drawn one entry a letter).
//   inlineLabel(function, slot)            a label the game builds on its stack from constants in a function's code (the main menu's five item labels, in `0x275E78`). There is no address to name it, so it is
//                                          named by the function and the slot. **The rule the string reader (lane R, U0a) implements:** read the function's code from the executable and follow its straight-line stores of
//                                          constants into the stack frame (a constant made by `lui`/`ori`/`li`, then `sw`/`sd`/`sh`/`sb` at `n(sp)`), in program order, into a map from frame offset to byte. The lowest offset written
//                                          is the start of slot 1; slot `s` starts at that offset plus 12 * (s - 1) (the game lays the labels 12 bytes apart); its text is the bytes from there up to the first zero. Slot 0 is the
//                                          unwritten slot before the first, and draws nothing the reader can know. [observed on `0x275E78`: slots 1 to 5 are the labels in the order of the menu's items; not checked on another function]
//   runtimeText(frame, text)               text the kit formats at run time (numbers, a player's name): copied into the frame's pool, the word is the pool offset.
#include <cstdint>
#include <initializer_list>
#include <string_view>

#include "view/menu_calls.h"

namespace kamata::ui::menu {

constexpr std::uint32_t exeText(std::uint32_t address) { return view::text_ref::exe(address); }
constexpr std::uint32_t stackCopyOfExeText(std::uint32_t address) { return view::text_ref::stackCopy(address); }
constexpr std::uint32_t inlineLabel(std::uint32_t function, std::uint32_t slot) { return view::text_ref::inlineLiteral(function, slot); }
// K8 U2b (additive): a stack copy that sits at a known byte offset in a list of texts the game builds on its stack, each copied or formatted from a different executable text (the results' choice list: ten bytes a
// slot). Bits 22 to 29 hold the offset plus one (0 for the plain `stackCopyOfExeText`), the low 22 bits the executable address of the text; the test module takes the oracle's stack distance between two such texts from
// the offsets. (The picture work reads `word & 0x3FFFFFFF` as an address for the plain kind only: a request names this one.)
constexpr std::uint32_t stackSlotText(std::uint32_t address, std::uint32_t offset) { return 0x80000000u | (((offset + 1) & 0xFFu) << 22) | (address & 0x3FFFFFu); }
// Two texts of the executable the results' choice lists fill their stack slots with: the text " " (a slot the page sets to a space) and a zero byte, the empty text (a slot the page leaves untouched: the stack starts zeroed).
inline constexpr std::uint32_t kExeTextSpace = 0x333F58, kExeTextEmpty = 0x333F59;

// Appends `text` and a zero byte to the frame's pool and returns the word that names it.
inline std::uint32_t runtimeText(view::MenuCallFrame& frame, std::string_view text) {
  const std::uint32_t offset = static_cast<std::uint32_t>(frame.textPool.size());
  frame.textPool.insert(frame.textPool.end(), text.begin(), text.end());
  frame.textPool.push_back('\0');
  return view::text_ref::runtime(offset);
}

// Text the game builds by appending texts to its shared buffer (`0x2D6430` then `0x2D64B0`...): a join record in the pool, byte 0x02, the part count (u8), then each part's tagged word (u32, little endian: an
// executable text or another pool word, such as a format record of `ext::u1b::bufferText`, whose own record kind is 0x01). The builder and the test module evaluate it by concatenation. Additive to K2's text kinds.
inline std::uint32_t joinText(view::MenuCallFrame& frame, std::initializer_list<std::uint32_t> parts) {
  const std::uint32_t offset = static_cast<std::uint32_t>(frame.textPool.size());
  frame.textPool.push_back(2);
  frame.textPool.push_back(static_cast<char>(parts.size()));
  for (const std::uint32_t part : parts)
    for (int shift = 0; shift < 32; shift += 8) frame.textPool.push_back(static_cast<char>((part >> shift) & 0xFF));
  return view::text_ref::runtime(offset);
}

// The first `length` characters of a text (the game's `buffer[length] = 0` after a `sprintf`): a cut record in the pool, byte 0x03, the length (u8), the cut text's tagged word (u32). Evaluated like the others (K8 K5;
// additive to K2's text kinds, D1343).
inline std::uint32_t cutText(view::MenuCallFrame& frame, std::uint32_t word, std::uint8_t length) {
  const std::uint32_t offset = static_cast<std::uint32_t>(frame.textPool.size());
  frame.textPool.push_back(3);
  frame.textPool.push_back(static_cast<char>(length));
  for (int shift = 0; shift < 32; shift += 8) frame.textPool.push_back(static_cast<char>((word >> shift) & 0xFF));
  return view::text_ref::runtime(offset);
}

}  // namespace kamata::ui::menu
