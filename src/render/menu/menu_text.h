#pragma once
// The text of a tagged word (`view::text_ref`) of a menu frame: an executable address, a stack copy of one, an inline literal and the like go through the caller's lookup (they need the executable); a runtime word
// names a record in the frame's text pool, which this module evaluates: a plain string (zero-terminated), a format record (kind 0x01: the format's tagged word, an argument count, then each argument as 's' or 'd'
// and a u32 little endian: a text word or a number, substituted for `%s`, `%d`, `%02d`, `%03d`, `%c`) and a join record (kind 0x02: a part count, then each part's tagged word, concatenated). The kinds are the kit's
// (`ui/menu/kit/text_ref.h`'s `joinText`, `ext::u1b::bufferText`); a text's first byte is never 1 or 2, so the kind is read from it. [observed in the kit, k8/k4-walks]
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace kamata::render::menu {

using MenuTextLookup = std::function<std::string(std::uint32_t word)>;

// The text of `word`; empty for a word that names no text. `pool` is the frame's text pool. A record that names itself (a join or format whose part is its own offset) ends at depth 8.
std::string resolveMenuText(std::uint32_t word, const std::vector<char>& pool, const MenuTextLookup& lookup);

}  // namespace kamata::render::menu
