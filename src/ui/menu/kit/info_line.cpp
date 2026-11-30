// The information box's typed line `0x250F28` with its text expander `0x250A58` and its glyph primitive `0x2508A8` (docs/status/k8/k5.md), written from what the game's functions do. The box at the bottom of most
// menus shows one line of text that describes the selected item: the text comes from the game's text bank (a text id the screen stores in the word `0x1E3083C`), is expanded into a buffer of glyph codes (the record's
// name, numbers and other texts are substituted), and typed out a glyph per 16 counts. Each glyph typed is one call of the 16 by 16 glyph primitive.
#include <algorithm>

#include "career/codec.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu {

namespace {

using view::MenuPrimitive;

// Sites of the two glyph calls inside `0x250F28` (the jal plus 8): the glyphs more than 15 behind the typing head and the newest ones.
constexpr Site kGlyphOld = 0x25110C, kGlyphNew = 0x251128;
constexpr Site kInfoSend = 0x2511F4;   // K8 R7: the return of the line's `0x21F980`
constexpr std::uint32_t kSend = 0x21F980, kInfoSheetSlot = 0xFFFFA998;   // the send and its slot (gp - 0x5668)

// The game's numbers: the pen's start, the line height, the right margin, the colour (alpha 0x7F, black), the typing speed at the start, the page end and new line codes.
constexpr std::uint16_t kPenX = 0x1E, kPenY = 0x176, kLineHeight = 0x12, kRightMargin = 0x25F, kSpeedStart = 0xB;
constexpr std::uint32_t kColour = 0x7F000000;
constexpr std::uint16_t kEndOfPage = 0x25, kNewLine = 1, kGlyphBase = 0x40, kWideGlyph = 0xD0;
constexpr std::uint32_t kCharGlyphTable = 0x32B1E8;   // the executable's table: a character's glyph, 4 bytes a character from 0x20
constexpr std::uint32_t kAdvanceTable = 0x307330;     // the glyph advances, halfwords
constexpr std::uint32_t kEventLog = 0x22A0;           // the record's slot offset of the event log (the numbers of some codes)
constexpr std::size_t kSafety = 4096;                 // the game's loops end at a zero the bank holds; a bank without one must not hang the kit

std::uint16_t asHalf(std::uint32_t v) { return static_cast<std::uint16_t>(v); }

// What the expander reads of the player's record, by the game's addresses (computed when a code asks).
class RecordBytes {
 public:
  RecordBytes(const career::Record& record, const MenuState& state) : record_(record), state_(state) {}
  std::uint8_t slot(std::size_t offset) {
    if (!encoded_) {
      bytes_ = career::encode_record(record_);
      encoded_ = true;
    }
    return offset < bytes_.size() ? bytes_[offset] : 0;
  }
  // The prefix word 0x1E2D140 (the 16th word below the slot).
  std::int16_t prefixHalf() const { return static_cast<std::int16_t>(state_.outside[outside_word::kRecordPrefix + 16] & 0xFFFF); }
  std::uint32_t distance() const { return record_.career_distance; }

 private:
  const career::Record& record_;
  const MenuState& state_;
  std::array<std::uint8_t, career::kSlotSize> bytes_{};
  bool encoded_ = false;
};

// The text ids the substitution codes 0x28 to 0x39 add the record's history byte to (the table the expander builds on its stack; the others are zero).
std::uint32_t substituteBase(std::uint16_t code) {
  switch (code) {
    case 0x28: return 0x41;
    case 0x29: return 0x44;
    case 0x2A: return 0x55;
    case 0x2B: return 0x59;
    case 0x2C: return 0x5C;
    case 0x2D: return 0x6A;
    case 0x32: return 0x42;
    case 0x33: return 0x25;
    case 0x39: return 0x56;
    default: return 0;
  }
}

// `0x250A58`: the text `s.entry` expanded into `s.glyphs`, from the page `s.lineOffset`. `pageEnd` is set when the page ends with its end code.
void expand(const MenuKit& kit, const TextBank& bank, InfoLine& s, const career::Record& record, const MenuState& state) {
  RecordBytes recordBytes(record, state);
  const std::uint32_t id = s.entry;
  std::size_t out = 0;
  std::uint32_t variable = 0;   // the game's running index into the record's per-text values; a number substitution resets it
  std::size_t pos = 0;
  const auto put = [&](std::uint16_t code) {
    if (out < s.glyphs.size()) s.glyphs[out] = code;
    ++out;
  };
  const auto at = [&](std::size_t p) { return bank.half(id, static_cast<std::uint32_t>(p)); };

  if (s.lineOffset != 0) {   // skip the pages before the wanted one, counting the codes 2 to 0x3F on the way
    std::uint32_t lines = 0;
    std::uint16_t v = at(pos++);
    for (std::size_t guard = 0; guard < kSafety; ++guard) {
      const std::uint32_t next = lines + 1;
      if (v != kEndOfPage) {
        do {
          v = at(pos++);
          if (static_cast<std::uint16_t>(v - 2) < 0x3E) ++variable;
        } while (v != kEndOfPage && pos < kSafety);
      }
      lines = next;
      if (static_cast<std::int32_t>(lines) < static_cast<std::int32_t>(s.lineOffset)) {
        v = at(pos++);   // the game reads the next code and steps past it in the delay slot of the test for the page end
        continue;
      }
      break;
    }
  }

  for (std::size_t guard = 0; guard < kSafety; ++guard) {
    const std::uint16_t code = at(pos);
    if (static_cast<std::uint32_t>(code) - 2 >= 0x3E || static_cast<std::uint32_t>(code) - 0x26 >= 0x14 || (code >= 0x35 && code <= 0x37)) {
      put(code);   // an ordinary code, a speed code, the end of the page, and 0x35 to 0x37
    } else if (code == 0x26) {   // the record's long name, from the character `variable` on, each character as its glyph
      std::size_t p = variable;
      if (recordBytes.slot(p) != 0) {
        do {
          const std::int8_t c = static_cast<std::int8_t>(recordBytes.slot(p));
          ++variable;
          ++p;
          put(asHalf(kit.exeHalf(kCharGlyphTable + static_cast<std::uint32_t>((c - 0x20) * 4)) + kGlyphBase));
        } while (recordBytes.slot(p) != 0);
      }
    } else if (code == 0x27 || code == 0x2F || code == 0x30 || code == 0x31 || code == 0x34 || code == 0x38) {   // a number in decimal digits
      const std::uint32_t entry = state.block[blockIndex(0x1E30840)];
      std::int32_t value = 0;
      switch (code) {
        case 0x27: value = static_cast<std::int32_t>(recordBytes.distance() / 1000); break;
        case 0x2F: value = recordBytes.slot(kEventLog + entry * 4 + 1) + recordBytes.slot(kEventLog + entry * 4 + 2) * 0x100; break;
        case 0x30: value = recordBytes.slot(kEventLog + entry * 4 + variable); break;
        case 0x31: value = static_cast<std::int8_t>(recordBytes.slot(0x83)); break;
        case 0x34: value = 3; break;
        default: value = recordBytes.prefixHalf(); break;   // 0x38
      }
      std::array<std::uint16_t, 16> digits{};
      std::size_t count = 0;
      do {
        digits[count++ % digits.size()] = asHalf(static_cast<std::uint32_t>(value % 10) + 0x61);
        value /= 10;
      } while (value != 0 && count < digits.size());
      for (std::size_t k = count; k > 0; --k) put(digits[k - 1]);
      variable = 0;   // the game's counter ends at 0 after the digits
    } else {   // another text of the bank, chosen by the code and the record's per-text byte
      const std::uint32_t entry = state.block[blockIndex(0x1E30840)];
      const std::uint32_t sub = substituteBase(code) + recordBytes.slot(kEventLog + entry * 4 + variable);
      ++variable;
      std::uint16_t c = bank.half(sub, 0);
      for (std::uint32_t k = 1; c != 0 && k < kSafety; ++k) {
        put(c);
        c = bank.half(sub, k);
      }
    }
    // the common tail: the end of a page stops the expansion and marks the page end, a zero ends the text, anything else goes on
    const std::uint16_t here = at(pos);
    if (here == kEndOfPage) s.pageEnd = 1;
    if (here != 0) {
      ++pos;
      if (here == kEndOfPage) return;
    } else {
      s.pageEnd = 0;
      return;
    }
  }
}

}  // namespace

void MenuKit::layoutBlock(Site site, std::uint32_t pointer) {
  append(MenuPrimitive::LayoutBlock, site, {pointer});
  state_.kit.layoutBlock = pointer;
  state_.kit.info.state = 0;
}

void MenuKit::loaderResets() {
  state_.kit.info.state = 0;
  state_.kit.strip.shown = 0;
  state_.kit.strip.lastWanted = 0;
  state_.kit.strip.row = 0;
  state_.block[pointer_word::kWords[0]] = pointer_word::kLoaderHandle;   // the round models' table (`0x1E30880`, the loader's state 5) is where the loader put it
}

bool MenuKit::infoNextPage() {
  InfoLine& s = state_.kit.info;
  if (s.pageEnd != 1) return false;
  s.lineOffset = static_cast<std::uint16_t>(s.lineOffset + 1);
  return true;
}

void MenuKit::infoLine(Site site, std::uint32_t textId) {
  append(MenuPrimitive::InfoLine, site, {textId});
  // K8 R7: on every way out the function sends the glyph sheet's upload, `0x21F980(..., *(gp - 0x5668))` (the race's loader puts entry 0x20D there: the sheet the menus load too), which closes the glyphs' batch. Recorded
  // on a race-side handler (`raceSide`), as a send of the slot `kInfoSheetSlot` (the gp-relative word, named as the decompile names it); not logged by the oracle.
  const auto send = [&]() {
    if (raceSide()) append(MenuPrimitive::DirectPacket, kInfoSend, {kSend, kInfoSheetSlot});
  };
  const TextBank* bank = context_.tables.textBank;
  InfoLine& s = state_.kit.info;
  std::uint16_t id = asHalf(textId);

  if (s.lineOffset != s.mirror || s.lastId != id) {   // a new text (or page): start again
    if (s.lastId != id) {
      s.lineOffset = 0;
      s.mirror = 0;
    }
    s.mirror = s.lineOffset;
    s.lastId = id;
    s.state = 0;
    s.pageEnd = 0;
  }
  std::uint32_t& shown = state_.block[blockIndex(0x1E30844)];
  if (shown == 1) {   // a screen that shows a new entry asks for a restart
    shown = 0;
    s.mirror = s.lineOffset;
    s.lastId = id;
    s.state = 0;
    s.pageEnd = 0;
  }
  if (bank == nullptr) {   // no bank wired: the restart above and the word `0x1E30844` are all the line does
    send();
    return;
  }
  if (!(id < bank->count())) {
    state_.block[word::kTextId] = 0;
    id = 0;
  }
  if (s.state >= 2) {   // finished
    send();
    return;
  }
  if (s.state == 0) {
    s.state = 1;
    s.speed = kSpeedStart;
    s.x = kPenX;
    s.y = kPenY;
    s.colour = kColour;
    s.typed = 0;
    s.entry = id;
  }
  expand(*this, *bank, s, context_.record, state_);

  s.x = kPenX;
  s.y = kPenY;
  s.cursor = kInfoBufferAddress;
  const std::int32_t typedGlyphs = s.typed >> 4;
  for (std::int32_t typedSoFar = 0;;) {
    const std::size_t index = (s.cursor - kInfoBufferAddress) / 2;
    const std::uint16_t code = index < s.glyphs.size() ? s.glyphs[index] : 0;
    if (code == kNewLine || !(s.x < kRightMargin)) {
      s.x = kPenX;
      s.y = static_cast<std::uint16_t>(s.y + kLineHeight);
    }
    if (code < kGlyphBase) {
      if (static_cast<std::uint16_t>(code - 2) < 10) s.speed = static_cast<std::uint16_t>(code * 4 - 3);
    } else {
      const std::uint32_t glyph = static_cast<std::uint32_t>(code) - kGlyphBase;
      append(MenuPrimitive::InfoGlyph, typedGlyphs - typedSoFar < 0x10 ? kGlyphNew : kGlyphOld, {glyph & 0xFFFF, s.x, s.y, s.colour});
      s.x = static_cast<std::uint16_t>(s.x + (code < kWideGlyph ? exeHalf(kAdvanceTable + glyph * 2) : 0x10u));
    }
    const std::uint16_t after = index < s.glyphs.size() ? s.glyphs[index] : 0;
    if (after == 0) break;
    s.cursor += 2;
    if (after == kEndOfPage) break;
    ++typedSoFar;
    if (!(typedSoFar < typedGlyphs)) break;
  }
  if (s.typed <= 0xEA5F) s.typed = static_cast<std::uint16_t>(s.typed + s.speed);
  send();
}

}  // namespace kamata::ui::menu
