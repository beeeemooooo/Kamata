// 0x2861D8, the ring's drawing of screen 18 (docs/behaviour/menus/records_report.md). Written from the decompile; every site is the return address of the original's call (the jal's address plus 8, checked against the
// trace of walk W17).
#include <array>
#include <string>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/records_report/records_report_internal.h"

namespace kamata::ui::menu::records_report {

namespace {

namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kNames = 0x32E750;          // the ten titles, sixteen bytes each (the game copies them onto its stack); "SELECT CATEGORY" follows at 0x32E7F0
constexpr std::uint32_t kHeading = 0x32E7F0;
constexpr std::uint32_t kFirstItemFormat = 0x3341F0;  // `sprintf(names, ...)` overwrites the first title with the first item's short name
constexpr std::uint32_t kItemFormat = 0x3341F8;       // "%s"
constexpr std::uint32_t kLettersScale = 0x333814;
constexpr int kRowFont = 6;
constexpr int kColourRule = 0xF3, kColourTitle0 = 0xF0, kColourTitle1 = 0xF3, kColourTitle2 = 0xF6, kColourText = 0xFB, kColourChosen = 0xF8;
constexpr int kRuleY0 = 0x62, kRuleY1 = 0x88, kRuleX0 = 200, kRuleX1 = 600;
constexpr float kTitleX0 = 407.0f, kTitleY0 = 127.0f, kTitleX2 = 410.0f, kTitleY2 = 129.0f;

// ---- Sites ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kRuleColour[2][2] = {{0x28631C, 0x286328}, {0x286354, 0x286360}};
constexpr Site kRuleLine[2] = {0x28634C, 0x286384};
// The three title layers: save, gauge, fade, (letters), restore.
constexpr Site kTitleSave[3] = {0x2863A0, 0x286454, 0x28650C}, kTitleGauge[3] = {0x2863B0, 0x286464, 0x28651C}, kTitleFade[3] = {0x2863C8, 0x28647C, 0x286534};
constexpr Site kInitialLetter = 0x28642C;
constexpr Site kTitleRestore[3] ={0x286438, 0x2864E0, 0x286598}, kTitleLetters[2] = {0x2864D4, 0x28658C};
constexpr Site kHeadingColour = 0x2865A0, kHeadingText = 0x2865B8;
constexpr Site kItemWidth = 0x286640, kEaseNear = 0x286688, kEaseFar = 0x2866A8;
constexpr Site kRestoreShared = 0x286E5C, kColourShared = 0x286E88, kTextShared = 0x286EA4, kFadedShared = 0x286FF4;

// A title layer: the colour entry is saved, faded by the timer's gauge and restored around the letters (the first layer's single letter is drawn by a helper that is not logged).
void titleLayer(MenuKit& kit, int layer, int colourId, const Ring& ring, const std::uint32_t scale, float x, float y, std::uint32_t mode) {
  const std::int32_t counter = asInt(kit.word(word::kCounter));
  kit.colourSave(kTitleSave[layer], 0, colourId);
  const float g = kit.gauge(kTitleGauge[layer], counter, 0x12, 0x7F);
  kit.colourFade(kTitleFade[layer], colourId, fadeStep(127.0f - g));
  if (layer == 0) {
    // The first layer is the title's initial in the highlight colour: `0x258CD8` draws the one glyph at the pose after the caller has moved the pose by the whole title's centring.
    const std::uint32_t address = kNames + static_cast<std::uint32_t>(ring.ids[static_cast<std::size_t>(asInt(kit.word(word::kSelV)))]) * 0x10;
    std::array<std::uint8_t, 17> title{};
    std::size_t length = 0;
    while (length < 16 && (title[length] = static_cast<std::uint8_t>(kit.exeByte(address + static_cast<std::uint32_t>(length)))) != 0) ++length;
    if (length > 0) {
      const float letterScale = kit.exeReal(scale);
      const std::string first(1, static_cast<char>(title[0]));
      letterGlyph(kit, kInitialLetter, runtimeText(kit.context().frame, first), mode, x + kit.lettersHalfWidth(title.data(), length, letterScale), y, letterScale);
    }
  } else {
    const std::uint32_t title = stackCopyOfExeText(kNames + static_cast<std::uint32_t>(ring.ids[static_cast<std::size_t>(asInt(kit.word(word::kSelV)))]) * 0x10);
    letters3d(kit, kTitleLetters[layer - 1], title, mode, x, y, kit.exeReal(scale), true);
  }
  kit.colourRestore(kTitleRestore[layer], 0, colourId);
}

// What one of the seven rows of the ring draws from: its text and where it goes, the slide's offset and the clock, and which way the selection has just moved.
struct RingRow {
  std::uint32_t text;
  std::int32_t textX;
  std::int32_t offset;
  std::int32_t rowOffset;
  std::int32_t counter;
  bool movedBack;
  bool movedOn;
};

// A row that stands still: its text alone.
void drawPlainRow(MenuKit& kit, const RingRow& r) {
  kit.text(kTextShared, kRowFont, r.textX, r.rowOffset + r.offset + 0x94, r.text, kit.colour(kColourShared, kColourText));
}

// Slot 0, above the first row: the bar that slides in at the top, or stands there.
void drawTopEdgeSlot(MenuKit& kit, const RingRow& r) {
  const std::int32_t counter = r.counter, offset = r.offset, textX = r.textX;
  const std::uint32_t text = r.text;
  if (r.movedBack) {
    kit.colourSave(0x286710, 0, kColourText);
    kit.colourFade(0x28674C, kColourText, fadeStep(127.0f - kit.gauge(0x286728, counter, 6, 0x7F)));
    const std::int32_t w = kit.textWidth(0x28675C, kRowFont, text);
    const std::int32_t d = w / 2 - truncated(kit.gauge(0x28677C, counter - 6, 0xC, w / 2));
    kit.spriteWidth(0x2867BC, 0x53, 100 - d, offset + 0x74, d * 2 + 0xC, kit.colour(0x2867A0, kColourText));
    kit.sprite(0x2867E4, 0x57, d + 0x70, offset + 0x74, 0xFFFFFF, 1, kit.colour(0x2867C4, kColourText));
    kit.colourRestore(0x2867F0, 0, kColourText);
    kit.textFaded(0x286828, kRowFont, textX, offset + 0x78, text, kColourText, truncated(kit.gauge(0x286804, counter - 6, 1, 0x7F)));
    kit.colourSave(0x286834, 0, kColourText);
    kit.colourFade(0x28685C, kColourText, fadeStep(kit.gauge(0x286844, counter, 0x12, 0x7F)));
    kit.spriteWidth(0x28687C, 0x53, 100, offset + 0x58, 0xC, kit.colour(0x286864, kColourText));
    kit.sprite(0x2868A4, 0x57, 0x70, offset + 0x58, 0xFFFFFF, 1, kit.colour(0x286884, kColourText));
  } else {
    kit.colourSave(0x2868B4, 0, kColourText);
    kit.colourFade(0x2868E8, kColourText, fadeStep(127.0f - kit.gauge(0x2868C8, counter, 0x12, 0x7F)));
    kit.spriteWidth(0x286908, 0x53, 100, offset + 0x74, 0xC, kit.colour(0x2868F0, kColourText));
    kit.sprite(0x286930, 0x57, 0x70, offset + 0x74, 0xFFFFFF, 1, kit.colour(0x286910, kColourText));
  }
  kit.colourRestore(kRestoreShared, 0, kColourText);
}

// Slot 1, the row above the chosen one: its bar grows when the selection has moved on, else its text alone.
void drawUpperSlot(MenuKit& kit, const RingRow& r) {
  if (!r.movedOn) {
    drawPlainRow(kit, r);
    return;
  }
  const std::int32_t counter = r.counter;
  kit.colourSave(0x286970, 0, kColourText);
  kit.colourFade(0x28699C, kColourText, fadeStep(kit.gauge(0x286984, counter - 6, 0xC, 0x7F)));
  const std::int32_t w = kit.textWidth(0x2869AC, kRowFont, r.text);
  const std::int32_t d = truncated(kit.gauge(0x2869C4, counter, 6, w / 2));
  const std::int32_t y = r.rowOffset + r.offset + 0x90;
  kit.spriteWidth(0x286A1C, 0x53, 100 - d, y, d * 2 + 0xC, kit.colour(0x286A04, kColourText));
  kit.sprite(0x286A44, 0x57, d + 0x70, y, 0xFFFFFF, 1, kit.colour(0x286A24, kColourText));
  kit.colourRestore(0x286A50, 0, kColourText);
  kit.textFaded(kFadedShared, kRowFont, r.textX, r.rowOffset + r.offset + 0x94, r.text, kColourText, fadeStep(127.0f - kit.gauge(0x286A6C, counter - 6, 0xC, 0x7F)));
}

// Slot 2, the chosen row: the bar that opens and closes round it, and its text in the chosen colour.
void drawChosenSlot(MenuKit& kit, const RingRow& r) {
  const std::int32_t counter = r.counter, offset = r.offset;
  const std::uint32_t text = r.text;
  kit.colourSave(0x286AB8, 0, kColourText);
  kit.colourFade(0x286AFC, kColourText, fadeStep(127.0f - kit.gauge(0x286ADC, counter, 0x12, 0x7F)));
  const std::int32_t w = kit.textWidth(0x286B08, kRowFont, text);
  const std::int32_t d = truncated(kit.gauge(0x286B20, counter, 0x12, w / 2));
  kit.spriteWidth(0x286B60, 0x52, 100 - d, offset + 0xAC, d * 2 + 0xC, kit.colour(0x286B44, kColourText));
  kit.sprite(0x286B88, 0x56, d + 0x70, offset + 0xAC, 0xFFFFFF, 1, kit.colour(0x286B68, kColourText));
  kit.colourRestore(0x286B94, 0, kColourText);
  kit.colourSave(0x286BA0, 0, kColourText);
  kit.colourFade(0x286BC8, kColourText, fadeStep(kit.gauge(0x286BB0, counter, 0x12, 0x7F)));
  const std::int32_t w2 = kit.textWidth(0x286BD4, kRowFont, text);
  const std::int32_t d2 = w2 / 2 - truncated(kit.gauge(0x286BF0, counter, 0x12, w2 / 2));
  const std::int32_t y2 = (r.movedOn ? 200 : 0x90) + offset;
  kit.spriteWidth(0x286C5C, 0x52, 100 - d2, y2, d2 * 2 + 0xC, kit.colour(0x286C3C, kColourText));
  kit.sprite(0x286C8C, 0x56, d2 + 0x70, y2, 0xFFFFFF, 1, kit.colour(0x286C6C, kColourText));
  kit.colourRestore(0x286C98, 0, kColourText);
  kit.text(kTextShared, kRowFont, r.textX, offset + 0xB0, text, kit.colour(0x286CA0, kColourChosen));
}

// Slot 4, the row below the chosen one: its bar and a fading copy of its text when the selection has moved back, else its text alone.
void drawLowerSlot(MenuKit& kit, const RingRow& r) {
  if (!r.movedBack) {
    drawPlainRow(kit, r);
    return;
  }
  const std::int32_t counter = r.counter;
  kit.colourSave(0x286D04, 0, kColourText);
  kit.colourFade(0x286D38, kColourText, fadeStep(kit.gauge(0x286D20, counter - 6, 0xC, 0x7F)));
  const std::int32_t w = kit.textWidth(0x286D44, kRowFont, r.text);
  const std::int32_t d = truncated(kit.gauge(0x286D5C, counter, 6, w / 2));
  const std::int32_t y = r.rowOffset + r.offset + 0x90;
  kit.spriteWidth(0x286DB4, 0x53, 100 - d, y, d * 2 + 0xC, kit.colour(0x286D9C, kColourText));
  kit.sprite(0x286DDC, 0x57, d + 0x70, y, 0xFFFFFF, 1, kit.colour(0x286DBC, kColourText));
  kit.colourRestore(0x286DE8, 0, kColourText);
  kit.colourSave(0x286DF4, 0, kColourText);
  kit.colourFade(0x286E28, kColourText, fadeStep(127.0f - kit.gauge(0x286E08, counter - 6, 0xC, 0x7F)));
  kit.text(0x286E50, kRowFont, r.textX, r.rowOffset + r.offset + 0x94, r.text, kit.colour(0x286E38, kColourText));
  kit.colourRestore(kRestoreShared, 0, kColourText);
}

// Slot 5, two rows below the chosen one: the bar that closes when the selection has moved on, or stands.
void drawLowerEdgeSlot(MenuKit& kit, const RingRow& r) {
  const std::int32_t counter = r.counter, offset = r.offset;
  if (r.movedOn) {
    kit.colourSave(0x286EE0, 0, kColourText);
    kit.colourFade(0x286F18, kColourText, fadeStep(127.0f - kit.gauge(0x286EF8, counter, 0xC, 0x7F)));
    const std::int32_t w = kit.textWidth(0x286F28, kRowFont, r.text);
    const std::int32_t d = w / 2 - truncated(kit.gauge(0x286F48, counter - 0xC, 6, w / 2));
    kit.spriteWidth(0x286F88, 0x53, 100 - d, offset + 0x100, d * 2 + 0xC, kit.colour(0x286F6C, kColourText));
    kit.sprite(0x286FB0, 0x57, d + 0x70, offset + 0x100, 0xFFFFFF, 1, kit.colour(0x286F90, kColourText));
    kit.colourRestore(0x286FBC, 0, kColourText);
    kit.textFaded(kFadedShared, kRowFont, r.textX, offset + 0x104, r.text, kColourText, truncated(kit.gauge(0x286FD0, counter - 6, 1, 0x7F)));
  } else {
    kit.spriteWidth(0x28701C, 0x53, 100, offset + 0x100, 0xC, kit.colour(0x287004, kColourText));
    kit.sprite(0x287044, 0x57, 0x70, offset + 0x100, 0xFFFFFF, 1, kit.colour(0x287024, kColourText));
  }
}

// Slot 6, the last row's bar: it slides in when the selection has moved back, else a second bar follows it.
void drawBottomEdgeSlot(MenuKit& kit, const RingRow& r) {
  const std::int32_t counter = r.counter, offset = r.offset;
  kit.colourSave(0x287058, 0, kColourText);
  if (r.movedBack) {
    kit.colourFade(0x2870B4, kColourText, fadeStep(127.0f - kit.gauge(0x287094, counter, 0x12, 0x7F)));
    kit.spriteWidth(0x2870D4, 0x53, 100, offset + 0x120, 0xC, kit.colour(0x2870BC, kColourText));
    kit.sprite(0x2870FC, 0x57, 0x70, offset + 0x120, 0xFFFFFF, 1, kit.colour(0x2870DC, kColourText));
  } else {
    kit.spriteWidth(0x287128, 0x53, 100, offset + 0x120, 0xC, kit.colour(0x28710C, kColourText));
    kit.sprite(0x287150, 0x57, 0x70, offset + 0x120, 0xFFFFFF, 1, kit.colour(0x287130, kColourText));
    kit.colourFade(0x287178, kColourText, fadeStep(kit.gauge(0x287160, counter, 0x12, 0x7F)));
    kit.spriteWidth(0x287198, 0x53, 100, offset + 0x13C, 0xC, kit.colour(0x287180, kColourText));
    kit.sprite(0x2871C0, 0x57, 0x70, offset + 0x13C, 0xFFFFFF, 1, kit.colour(0x2871A0, kColourText));
  }
  kit.colourRestore(0x2871CC, 0, kColourText);
}

// One of the seven rows of the ring, by its slot.
void drawRingSlot(MenuKit& kit, int slot, const RingRow& row) {
  switch (slot) {
    case 0: drawTopEdgeSlot(kit, row); break;
    case 1: drawUpperSlot(kit, row); break;
    case 2: drawChosenSlot(kit, row); break;
    case 3: drawPlainRow(kit, row); break;
    case 4: drawLowerSlot(kit, row); break;
    case 5: drawLowerEdgeSlot(kit, row); break;
    case 6: drawBottomEdgeSlot(kit, row); break;
    default: break;
  }
}

}  // namespace

void drawRing(MenuKit& kit, const Ring& ring) {
  std::uint32_t& timer20 = kit.word(word::kTimer20);
  std::uint32_t& counterWord = kit.word(word::kCounter);
  timer20 += 1;
  counterWord += 1;
  const int n = ring.count;
  const std::int32_t sel = asInt(kit.word(word::kSelV));
  const std::int32_t previous = asInt(kit.word(word::kSelVPrev));
  const std::int32_t counter = asInt(counterWord);
  // The rules.
  for (int i = 0; i < 2; ++i) {
    const std::uint32_t from = kit.colour(kRuleColour[i][0], kColourRule);
    const std::uint32_t to = kit.colour(kRuleColour[i][1], kColourRule);
    gradientLine(kit, kRuleLine[i], kRuleX0, i == 0 ? kRuleY0 : kRuleY1, kRuleX1, i == 0 ? kRuleY0 : kRuleY1, from, to, 0xFFFFFF);
  }
  // The title in three layers (`0x258CD8`, the first layer's initial, is a helper the trace does not log).
  titleLayer(kit, 0, kColourTitle0, ring, kLettersScale, kTitleX0, kTitleY0, 0xB000);
  titleLayer(kit, 1, kColourTitle1, ring, kLettersScale, kTitleX0, kTitleY0, 0xB300);
  titleLayer(kit, 2, kColourTitle2, ring, kLettersScale, kTitleX2, kTitleY2, 0xB600);
  kit.text(kHeadingText, 0, 10, 0x46, exeText(kHeading), kit.colour(kHeadingColour, kColourText));

  // Whether the selection has just moved by one: the items slide (the previous selection is `0x1E30838`).
  const bool movedBack = (sel - 1 == previous) || (n - 1 + sel == previous);    // the first item's side
  const bool movedOn = (sel + 1 == previous) || (sel - (n - 1) == previous);    // the second item's side
  for (int slot = 0; slot < 7; ++slot) {
    const int idIndex = (slot + sel + n - 2) % n;
    const int id = ring.ids[static_cast<std::size_t>(idIndex)];
    const std::uint32_t name = id == 0 ? exeText(kFirstItemFormat) : stackCopyOfExeText(kNames + static_cast<std::uint32_t>(id) * 0x10);
    const std::uint32_t text = u1b::bufferText(kit.context().frame, kItemFormat, {Arg::text(name)});
    const std::int32_t width = kit.textWidth(kItemWidth, kRowFont, text);
    const std::int32_t textX = 0x70 - width / 2;
    std::int32_t offset;
    if (movedBack) offset = 0x1C - truncated(kit.gauge(kEaseNear, counter, 0x12, 0x1C));
    else offset = truncated(kit.gauge(kEaseFar, counter, 0x12, 0x1C)) - 0x1C;
    const int rowOffset = (slot - 1) * 0x1C;
    drawRingSlot(kit, slot, RingRow{text, textX, offset, rowOffset, counter, movedBack, movedOn});
  }
}

}  // namespace kamata::ui::menu::records_report
