#include "ui/menu/kit/ext/name_keyboard.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/entry_backdrop.h"
#include "ui/menu/kit/ext/entry_text.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::name_entry {

namespace {

namespace exe = kit::ext::exe;
using entry::centredText;
using entry::copied;
using entry::formatted;
using entry::viewOf;

// ---- Sites (the jal's address plus 8, read from the executable; proved by the New Entry walk W1 and the factory walk W5c) ------------------------------------------------------------------------------------------
// 0x285178, the keyboard (cue sites read from the disassembly by the argument of the call).
constexpr Site kCueRight = 0x285288, kCueLeft = 0x2852D0, kCueUp = 0x285318, kCueDown = 0x285390;
constexpr Site kCueBackspaceKey = 0x28540C, kCueOkKey = 0x2854EC, kCueExitKey = 0x28559C, kCueRefusedA = 0x2855EC, kCueRefusedB = 0x2855FC, kCueCharacter = 0x285610, kCueCancelButton = 0x2856FC;
constexpr Site kCueStartRefusedA = 0x285854, kCueStartRefusedB = 0x285864, kCueStartOk = 0x285878;
// 0x284090, the keyboard's drawing (called from 0x285178 at 0x28591C; the highlight's fill is a tail call, so its site is that return address plus 0: 0x285924).
constexpr Site kKbRowColourA = 0x2840DC, kKbRowColourB = 0x2840E8, kKbRowLine = 0x28410C, kKbColColourA = 0x284138, kKbColColourB = 0x284148, kKbColLineA = 0x28416C, kKbColColourC = 0x284178, kKbColColourD = 0x284184,
               kKbColLineB = 0x2841A8, kKbArrowColourA = 0x2841BC, kKbArrowA = 0x2841DC, kKbArrowColourB = 0x2841E8, kKbArrowB = 0x284200, kKbKeyColour = 0x284234, kKbKeySprite = 0x284258, kKbBsColour = 0x284270,
               kKbBsText = 0x284290, kKbOkColour = 0x2842A0, kKbOkText = 0x2842BC, kKbExitColour = 0x2842C4, kKbExitText = 0x2842DC, kKbHighlightColourA = 0x284390, kKbHighlightColourB = 0x284318, kKbHighlight = 0x285924;
// 0x2843D8, the header.
constexpr std::uint32_t kTeamLettersScale = 0x33380C, kDriverLettersScale = 0x333810;   // the 3D letters' scale words of the two pages (executable floats)
constexpr Site kHeadWidth = 0x284444, kHeadColour = 0x28445C, kHeadText = 0x284474, kTeamLabelColour = 0x284498, kTeamLabelText = 0x2844B0, kTeamLetters = 0x284504, kDriverLabelColour = 0x284518,
               kDriverLabelText = 0x284530, kDriverLetters = 0x284584, kTeamEchoWidth = 0x2845A4, kTeamEchoColour = 0x2845BC, kTeamEchoText = 0x2845D4;

// ---- The game's numbers ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTeamEntryTitle = 0x32E5E8, kDriverEntryTitle = 0x32E5F8, kTeamNameFormat = 0x32E630, kBackspaceText = 0x3341B8, kOkText = 0x3341C0, kExitText = 0x3341C8;
constexpr int kColumns = 14, kLastColumn = 0xE;
constexpr int kTeamNameMax = 0x10, kDriverNameMax = 8;
constexpr std::uint32_t kPadStart = 0x800;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// 0x284090: the keyboard's drawing (the grid, the page arrows, the four visible rows of keys, the BS / OK / EXIT keys and the highlight of the key under the cursor).
void drawKeyboard(MenuKit& kit, int column, int row, int page) {
  int y = 0xAF;
  for (int i = 0; i < 5; ++i, y += 0x20) {
    const std::uint32_t a = kit.colour(kKbRowColourA, 0x84);
    const std::uint32_t b = kit.colour(kKbRowColourB, 0x84);
    gradientLine(kit, kKbRowLine, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  int x = 0x40;
  for (int i = 0; i < 15; ++i, x += 0x20) {
    std::uint32_t a = kit.colour(kKbColColourA, 0x84);
    std::uint32_t b = kit.colour(kKbColColourB, 0x84);
    gradientLine(kit, kKbColLineA, x, 0xAF, x, 0x12F, a, b, 0xFFFFFF);
    a = kit.colour(kKbColColourC, 0x84);
    b = kit.colour(kKbColColourD, 0x84);
    gradientLine(kit, kKbColLineB, x + 1, 0xAF, x + 1, 0x12F, a, b, 0xFFFFFF);
  }
  arrow(kit, kKbArrowA, 0x20, 200, 0x12, 0, kit.colour(kKbArrowColourA, 0xF3));
  arrow(kit, kKbArrowB, 0x20, 0x118, 0x12, 1, kit.colour(kKbArrowColourB, 0xF3));
  // The four visible rows of key pictures: picture 0x78 plus the row's page modulo 8 (the keys' letters are pictures, not text).
  int keyY = 0xB1;
  for (int i = 0; i < 4; ++i, keyY += 0x20) {
    const int index = page + i;
    const int shifted = index >= 0 ? index : index + 7;
    kit.sprite(kKbKeySprite, index + (shifted >> 3) * -8 + 0x78, 0x41, keyY, 0xFFFFFF, 1, kit.colour(kKbKeyColour, 0xFB));
  }
  kit.text(kKbBsText, 2, 0x225, 0xD8, exeText(kBackspaceText), kit.colour(kKbBsColour, 0xFB));
  kit.text(kKbOkText, 2, 0x225, 0xF8, exeText(kOkText), kit.colour(kKbOkColour, 0xFB));
  kit.text(kKbExitText, 2, 0x217, 0x118, exeText(kExitText), kit.colour(kKbExitColour, 0xFB));
  if (column > 0xD) fillRect(kit, kKbHighlight, 0x200, row * 0x20 + 0xAF, 0x80, 0x20, kit.colour(kKbHighlightColourA, 0x86), 0xFFFFFF, 1);
  else fillRect(kit, kKbHighlight, column * 0x20 + 0x40, row * 0x20 + 0xAF, 0x20, 0x20, kit.colour(kKbHighlightColourB, 0x86), 0xFFFFFF, 1);
}

// One tick's view of the name being typed: the record's name for the page (team or driver), the count of characters typed this visit and the cursor.
struct Typing {
  MenuKit& kit;
  career::Record& record;
  Cursor& pool;
  std::uint32_t& length;   // 0x1E30820: how many characters of the name are typed
  std::uint8_t* name;
  bool team;
  int capacity;

  void cue(Site site, std::int32_t number) { kit.sound(site, SoundFn::Cue, {number, 0xFFFF, 3}); }
  bool rowHasControl() const { return pool.row - 1u < 3u; }   // rows 1 to 3 have the control column (BS, OK, EXIT)
  std::uint8_t firstKey() const { return name[0]; }
  // After the last typed character: zero what follows the name's terminator up to its capacity.
  void clearTail() {
    if (team) {
      int n = static_cast<int>(viewOf(record.name_long).size());
      while (++n < 0x10) record.name_long[static_cast<std::size_t>(n)] = 0;
    } else {
      int n = static_cast<int>(viewOf(record.name_short).size());
      while (n + 1 < 8) record.name_short[static_cast<std::size_t>(++n)] = 0;
    }
  }
  void clearName() {
    if (team) for (int i = 0; i < 16; ++i) record.name_long[static_cast<std::size_t>(i)] = 0;
    else for (int i = 0; i < 8; ++i) record.name_short[static_cast<std::size_t>(i)] = 0;
  }
  // The BS key and the cancel button: one character, or the whole name when none was typed this visit.
  void eraseLast() {
    if (asInt(length) < 1) {
      clearName();
      return;
    }
    length = length - 1;
    name[length] = 0;
  }
};

// The cursor's four moves (the pad's repeat); `newRow` is the row the cursor takes after the tick's other work. True when it moved.
bool moveCursor(Typing& t, const MenuPad& pad, int& newRow) {
  Cursor& pool = t.pool;
  if ((pad.repeat & kPadRight) != 0) {
    t.cue(kCueRight, 10);
    const std::uint32_t wrap = pool.column ^ (t.rowHasControl() ? 0xEu : 0xDu);
    pool.column += 1;
    if (wrap == 0) pool.column = 0;
    return true;
  }
  if ((pad.repeat & kPadLeft) != 0) {
    t.cue(kCueLeft, 10);
    const std::uint32_t last = t.rowHasControl() ? 0xEu : 0xDu;
    const bool atStart = pool.column == 0;
    pool.column -= 1;
    if (atStart) pool.column = last;
    return true;
  }
  if ((pad.repeat & kPadUp) != 0) {
    t.cue(kCueUp, 10);
    if (pool.row == 0) {
      const bool atTop = pool.page == 0;
      pool.page -= 1;
      if (atTop) {
        pool.row = 3;
        pool.page = 4;
      }
      newRow = asInt(pool.row);
    } else {
      if (pool.column == kLastColumn && pool.row == 1) pool.column = 0xD;
      newRow = asInt(pool.row) - 1;
    }
    return true;
  }
  if ((pad.repeat & kPadDown) != 0) {
    t.cue(kCueDown, 10);
    newRow = asInt(pool.row) + 1;
    if (pool.row == 3) {
      const bool atBottom = pool.page == 4;
      pool.page += 1;
      newRow = asInt(pool.row);
      if (atBottom) {
        pool.page = 0;
        pool.row = 0;
        newRow = 0;
      }
    }
    return true;
  }
  return false;
}

// No decision (or Start held): the cancel button erases, or leaves by Back from the EXIT key's place.
void pressCancel(Typing& t, const MenuPad& pad, KeyResult& result, bool& done) {
  if (pad.cancel == 0) return;
  t.cue(kCueCancelButton, 5);
  if (t.pool.column == kLastColumn && t.pool.row == 3) {
    result = KeyResult::Back;
    done = true;
  } else {
    t.eraseLast();
  }
}

// The decision on the control column: BS (row 1), OK (row 2), EXIT (row 3).
void pressControlKey(Typing& t, KeyResult& result, bool& done) {
  if (t.pool.row == 1) {
    t.cue(kCueBackspaceKey, 5);
    t.eraseLast();
  } else if (t.pool.row == 3) {
    result = KeyResult::Back;
    t.cue(kCueExitKey, 5);
    done = true;
  } else {   // row 2: OK
    const bool filled = t.firstKey() != 0 && t.firstKey() != ' ';
    if (filled) {
      t.cue(kCueOkKey, 2);
      t.clearTail();
      result = KeyResult::Accepted;
      done = true;
    } else {
      t.cue(kCueRefusedA, 0x235);
      t.cue(kCueRefusedB, 2);
    }
  }
}

// The decision on a key of the grid: the character is typed (a blank only after a first character).
void pressGridKey(Typing& t, const exe::ExeTables& tables) {
  const Cursor& pool = t.pool;
  const std::size_t at = (pool.page + pool.row) * kColumns + pool.column;
  const std::uint8_t key = at < tables.keyboard.size() ? tables.keyboard[at] : static_cast<std::uint8_t>(' ');
  if (key != ' ' || t.length != 0) {
    t.cue(kCueCharacter, 4);
    if (asInt(t.length) < t.capacity) {
      t.name[t.length + 1] = 0;
      t.name[t.length] = key;
      t.length = t.length + 1;
    }
  } else {
    t.cue(kCueRefusedA, 0x235);
    t.cue(kCueRefusedB, 2);
  }
}

// The Start press: on the OK key's place it accepts the name, anywhere else it moves the cursor there.
void pressStart(Typing& t, KeyResult& result, bool& done) {
  Cursor& pool = t.pool;
  if (pool.column == kLastColumn && pool.row == 2) {
    if (t.firstKey() == 0 || t.firstKey() == ' ') {
      t.cue(kCueStartRefusedA, 0x235);
      t.cue(kCueStartRefusedB, 2);
    } else {
      t.cue(kCueStartOk, 2);
      t.clearTail();
      result = KeyResult::Accepted;
      done = true;
    }
  } else {
    pool.column = kLastColumn;
    pool.row = 2;
  }
}

}  // namespace

// Written from the code. W1 reaches the Start press that moves the cursor to OK and the one that accepts it, W10 the typing (keys, the four moves, the BS key, the page change below, the OK key), W5c (the factory) the
// cancel button's erase, the wrap above the first page and EXIT by Cross. The refusals and a name at its capacity are not reached (register row D1945).
KeyResult runKeyboard(MenuKit& kit, Cursor& pool, NameKind kind, const exe::ExeTables& tables) {
  career::Record& record = kit.record();
  const MenuPad& pad = kit.pads().pad[0];
  const bool team = kind == NameKind::Team;
  Typing t{kit, record, pool, kit.word(word::kTimer20), team ? record.name_long.data() : record.name_short.data(), team, team ? kTeamNameMax : kDriverNameMax};

  KeyResult result = KeyResult::Typing;
  bool done = false;
  int newRow = asInt(pool.row);

  const bool moved = moveCursor(t, pad, newRow);
  if (!moved) {
    if (pad.decision == 0 || (pad.repeat & kPadStart) != 0) pressCancel(t, pad, result, done);
    else if (pool.column == kLastColumn && pool.row != 0) pressControlKey(t, result, done);
    else pressGridKey(t, tables);
  }
  if (moved) pool.row = static_cast<std::uint32_t>(newRow);
  if ((pad.pressed & kPadStart) != 0) pressStart(t, result, done);
  drawKeyboard(kit, asInt(pool.column), asInt(pool.row), asInt(pool.page));
  if (done) pool.column = pool.row = pool.page = 0;
  return result;
}

void drawHeader(MenuKit& kit, bool team) {
  const career::Record& record = kit.record();
  centredText(kit, 2, 0x44, copied(kit, team ? kTeamEntryTitle : kDriverEntryTitle), kHeadWidth, kHeadColour, kHeadText, 0xFB);
  if (team) {
    kit.text(kTeamLabelText, 0, 0x1C, 0x78, exeText(kTeamLabel), kit.colour(kTeamLabelColour, 0xF8));
    letters3d(kit, kTeamLetters, runtimeText(kit.context().frame, viewOf(record.name_long)), 0xB300, 320.0f, 162.0f, kit.exeReal(kTeamLettersScale), true);
  } else {
    kit.text(kDriverLabelText, 0, 0x1C, 0x78, exeText(kDriverLabel), kit.colour(kDriverLabelColour, 0xF8));
    letters3d(kit, kDriverLetters, runtimeText(kit.context().frame, viewOf(record.name_short)), 0xB300, 320.0f, 162.0f, kit.exeReal(kDriverLettersScale), true);
    centredText(kit, 5, 0x14A, formatted(kit, kTeamNameFormat, viewOf(record.name_long)), kTeamEchoWidth, kTeamEchoColour, kTeamEchoText, 0xFB);
  }
  entry::backdrop(kit);
}

}  // namespace kamata::ui::menu::kit::ext::name_entry
