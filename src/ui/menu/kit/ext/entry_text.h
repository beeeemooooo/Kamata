#pragma once
// The text helpers the name-and-colour pages share (the New Entry screens 0x13 and the factory's colour page): a line centred on x = 0x140, a name as the string the game formats, a string it copies into its
// sprintf buffer. Free functions over `MenuKit&` in the kit's `ext/`, as the other shared drawing helpers are.
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::entry {

// A record's name as the text the game reads: up to its terminator (the record keeps names in fixed arrays).
template <class Name>
std::string_view viewOf(const Name& name) {
  std::size_t length = 0;
  while (length < name.size() && name[length] != 0) ++length;
  return std::string_view(reinterpret_cast<const char*>(name.data()), length);
}

// A string copy the game does with `0x2D6730` (up to and including the terminator): the rest of the destination is left as it was.
template <class Dst, class Src>
void copyString(Dst& dst, const Src& src) {
  for (std::size_t i = 0; i < dst.size() && i < src.size(); ++i) {
    dst[i] = static_cast<std::uint8_t>(src[i]);
    if (src[i] == 0) break;
  }
}

// A line of text centred on x = 0x140 (the game's `x - width / 2` after `0x250788`).
inline void centredText(MenuKit& kit, int font, int y, std::uint32_t ref, Site widthSite, Site colourSite, Site textSite, int colourId) {
  const int width = kit.textWidth(widthSite, font, ref);
  kit.text(textSite, font, 0x140 - width / 2, y, ref, kit.colour(colourSite, colourId));
}

// The text "<format> <name>" the game builds with its sprintf: a record of the pool that the builder resolves (ext/u1b_primitives.h).
inline std::uint32_t formatted(MenuKit& kit, std::uint32_t format, std::string_view name) {
  return u1b::bufferText(kit.context().frame, format, {u1b::FormatArg::text(runtimeText(kit.context().frame, name))});
}

// A string the game first copies into its sprintf buffer (`0x2D6430(0x1E2F550, address)`): the calls then take the buffer, so the text is a record of the pool like the formatted ones.
inline std::uint32_t copied(MenuKit& kit, std::uint32_t address) { return u1b::bufferText(kit.context().frame, address); }

}  // namespace kamata::ui::menu::kit::ext::entry
