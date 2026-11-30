// The pages of screen 18 that are about the whole record: REPORT SUMMARY (`0x287220`), GRAND PRIX (`0x2896E8`) and EXIT (`0x28B338`). Sites are the return addresses of the original's calls (jal address plus 8; checked against walk W17).
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/records_report/records_page_parts.h"

namespace kamata::ui::menu::records_report {

namespace {

namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;

constexpr std::uint32_t kDifficultyWords = 0x32E820;   // "easy", "normal", "hard", eight bytes each: the page copies them onto its stack (ldl/ldr, sdl/sdr)
constexpr std::uint32_t kMilesFormat = 0x32E8A0, kThousandsFormat = 0x32E878;

// One row of the page: the label's format, the value's, and the sites of the label (width, two colours, text) and of the value (two colours, text).
struct Row {
  int y;
  std::uint32_t labelFormat;
  Site widthCall, labelColours[2], labelText, valueColours[2], valueText;
};
constexpr Row kRows[9] = {
    {0x95, 0x32E838, 0x28747C, {0x287488, 0x287494}, 0x2874B0, {0x2874C8, 0x2874D4}, 0x2874F0},
    {0xA7, 0x32E848, 0x28750C, {0x287518, 0x287524}, 0x287540, {0x28755C, 0x287568}, 0x287584},
    {0xB9, 0x32E858, 0x2875A0, {0x2875AC, 0x2875B8}, 0x2875D4, {0x2875F4, 0x287600}, 0x28761C},
    {0xCB, 0x32E868, 0x287638, {0x287644, 0x287650}, 0x28766C, {0x287740, 0x287750}, 0x287770},
    {0xDD, 0x32E8B0, 0x28778C, {0x287798, 0x2877A4}, 0x2877C0, {0x2877D8, 0x2877E4}, 0x287800},
    {0xEF, 0x334210, 0x28781C, {0x287828, 0x287834}, 0x287850, {0x287868, 0x287874}, 0x287890},
    {0x101, 0x32E8C0, 0x2878AC, {0x2878B8, 0x2878C4}, 0x2878E0, {0x2878F8, 0x287904}, 0x287920},
    {0x113, 0x32E8D0, 0x28793C, {0x287948, 0x287954}, 0x287970, {0x287988, 0x287994}, 0x2879B0},
    {0x125, 0x32E8E0, 0x2879CC, {0x2879D8, 0x2879E4}, 0x287A00, {0x287A18, 0x287A24}, 0x287A40},
};
constexpr int kLayerColour[3] = {0xF8, 0xFB, 0xF6};
constexpr Site kReportSave[3] = {0x2873D0, 0x2873DC, 0x2873E8}, kReportGauge[3] = {0x2873F8, 0x287420, 0x287448}, kReportFade[3] = {0x287410, 0x287438, 0x287460}, kReportRestore[3] = {0x287A4C, 0x287A58, 0x287A64};
constexpr Site kGpSave[3] = {0x289768, 0x289774, 0x289780}, kGpGauge[3] = {0x289790, 0x2897B8, 0x2897E0}, kGpFade[3] = {0x2897A8, 0x2897D0, 0x2897F8}, kGpRestore[3] = {0x289BDC, 0x289BE8, 0x289BF4};

// GRAND PRIX (`0x2896E8`): the classes of the difficulty, "name  count" with a mark when the class was won without a retry. Slot offsets are the game's address minus 0x1E2D160: 0x1D the difficulty, 0x1F how far the Grand
// Prix has been played, 0x26 to 0x2A the counts of the five "- Standard" classes, 0x2B the "- Maximum" class's, 0x2E to 0x33 their perfect flags.
constexpr std::uint32_t kCountFormat = 0x334288, kPerfectMark = 0x334290, kBlockFormat = 0x334298;
constexpr std::uint32_t kStandardTitle = 0x32EAC0, kMaximumTitle = 0x32EAD0;
constexpr int kMarkColour = 0xFC;

// The three texts of one line and the sites of each (two colours, then the text).
struct ClassLine {
  Site nameColours[2], nameText, countColours[2], countText, markColours[2], markText;
};
constexpr ClassLine kFirstLine = {{0x289860, 0x28986C}, 0x289888, {0x2898A0, 0x2898AC}, 0x2898C8, {0x2898E8, 0x2898F4}, 0x289910};
constexpr ClassLine kLoopLine = {{0x2899AC, 0x2899B8}, 0x2899D4, {0x2899F4, 0x289A00}, 0x289A1C, {0x289A40, 0x289A4C}, 0x289A6C};
constexpr ClassLine kMaximumLine = {{0x289B1C, 0x289B28}, 0x289B44, {0x289B60, 0x289B6C}, 0x289B88, {0x289BA8, 0x289BB4}, 0x289BD0};

void classLine(MenuKit& kit, const SlotBytes& slot, const ClassLine& sites, int y, std::uint32_t nameIndex, std::size_t valueOffset, std::size_t flagOffset) {
  auto& frame = kit.context().frame;
  shadowText(kit, kFont, sites.nameColours[0], sites.nameColours[1], sites.nameText, 0x122, y, className(kit, nameIndex));
  const std::uint32_t count = u1b::bufferText(frame, kCountFormat, {Arg::number(slot.u8(valueOffset))});
  shadowText(kit, kFont, sites.countColours[0], sites.countColours[1], sites.countText, 0x1B8, y, count);
  if (slot.u8(flagOffset) == 1) shadowText(kit, kFont, sites.markColours[0], sites.markColours[1], sites.markText, 500, y, exeText(kPerfectMark), kMarkColour);
}

}  // namespace

void drawReportPage(MenuKit& kit, const SlotBytes& slot) {
  // What the page counts in the record: the Time Attack classes beaten (the 3 by 14 bytes at 0x1E2F050 that are 1), the cars and engines won (the 27 car states above 1; a car counts unless it is a third entry before
  // the 18th), the trophies and medals (the two flag rows' non-zero bytes).
  std::int32_t timeAttack = 0, cars = 0, engines = 0, trophies = 0, medals = 0;
  for (std::size_t i = 0; i < 3 * 14; ++i)
    if (slot.u8(0x1EF0 + i) == 1) ++timeAttack;
  for (int i = 0; i < 0x1B; ++i) {
    if (slot.s8(0x68 + static_cast<std::size_t>(i)) > 1) {
      ++engines;
      if (i % 3 != 2 || i > 0x11) ++cars;
    }
  }
  for (std::size_t i = 0; i < 8; ++i) {
    if (slot.s8(0x21C8 + i) > 0) ++trophies;
    if (slot.s8(0x21D0 + i) > 0) ++medals;
  }
  const LayerSites layers{1, kLayerColour, kReportSave, kReportGauge, kReportFade, kReportRestore};
  layersSave(kit, layers);
  layersFade(kit, layers, pageFade(kit));
  // The values, in the order of the rows.
  const std::uint32_t name = runtimeText(kit.context().frame, std::string_view(reinterpret_cast<const char*>(kit.record().name_long.data()), strnlen(reinterpret_cast<const char*>(kit.record().name_long.data()), kit.record().name_long.size())));
  const std::uint32_t nameRef = u1b::bufferText(kit.context().frame, kItemFormat, {Arg::text(name)});
  const std::uint32_t numberRef = u1b::bufferText(kit.context().frame, kByteFormat, {Arg::number(slot.u8(0x83))});
  const std::uint32_t difficultyRef = u1b::bufferText(kit.context().frame, kItemFormat, {Arg::text(stackCopyOfExeText(kDifficultyWords + static_cast<std::uint32_t>(slot.s8(0x1D)) * 8))});
  // The difficulty is 0 to 2 in any valid save (the game indexes three words by it); the distance is divided unsigned, which differs from the game's signed divide only from 2^31 on, beyond what a save holds.
  const std::uint32_t miles = slot.u32(0x20) / 1000;
  const std::uint32_t distanceRef = miles < 1000 ? u1b::bufferText(kit.context().frame, kMilesFormat, {Arg::number(static_cast<std::int32_t>(miles))})
                                                 : u1b::bufferText(kit.context().frame, kThousandsFormat, {Arg::number(static_cast<std::int32_t>(miles / 1000)), Arg::number(static_cast<std::int32_t>(miles % 1000))});
  auto number = [&](std::int32_t value) { return u1b::bufferText(kit.context().frame, kNumberFormat, {Arg::number(value)}); };
  const std::uint32_t values[9] = {nameRef, numberRef, difficultyRef, distanceRef, number(timeAttack), number(cars), number(engines), number(trophies), number(medals)};
  for (int i = 0; i < 9; ++i) {
    const Row& row = kRows[i];
    const std::uint32_t label = u1b::bufferText(kit.context().frame, row.labelFormat);
    const std::int32_t width = kit.textWidth(row.widthCall, kFont, label);
    shadowText(kit, kFont, row.labelColours[0], row.labelColours[1], row.labelText, 0x178 - width, row.y, label);
    shadowText(kit, kFont, row.valueColours[0], row.valueColours[1], row.valueText, 0x182, row.y, values[i]);
  }
  layersRestore(kit, layers);
  scanLines(kit);   // the page shows no course picture
}

void drawGrandPrixPage(MenuKit& kit, const SlotBytes& slot) {
  auto& frame = kit.context().frame;
  const LayerSites layers{1, kLayerColour, kGpSave, kGpGauge, kGpFade, kGpRestore};
  layersSave(kit, layers);
  layersFade(kit, layers, pageFade(kit));
  const std::uint32_t difficulty = static_cast<std::uint32_t>(slot.s8(0x1D));
  shadowText(kit, 5, 0x289810, 0x28981C, 0x289838, 0x100, 0x95, u1b::bufferText(frame, kStandardTitle));
  classLine(kit, slot, kFirstLine, 0xA7, difficulty * 5, 0x26, 0x2E);
  if (slot.s8(0x1F) > 0) {
    shadowText(kit, 5, 0x28993C, 0x289948, 0x289964, 0x100, 0xB9, u1b::bufferText(frame, kBlockFormat));
    for (std::uint32_t i = 0; i < 4; ++i) classLine(kit, slot, kLoopLine, (static_cast<int>(i) + 3) * 0x12 + 0x95, difficulty * 5 + i + 1, 0x27 + i, 0x2F + i);
  }
  if (slot.s8(0x1D) == 2 && slot.s8(0x1F) > 1) {
    shadowText(kit, 5, 0x289ABC, 0x289AC8, 0x289AE4, 0x100, 0x113, u1b::bufferText(frame, kMaximumTitle));
    classLine(kit, slot, kMaximumLine, 0x125, difficulty * 5 + 5, 0x2B, 0x33);
  }
  layersRestore(kit, layers);
  scanLines(kit);
}

void drawExitPage(MenuKit& kit) {
  kit.colourSave(0x28B36C, 2, kColourShadowFront);
  fadeLayer(kit, 0x28B39C, 0x28B37C, kColourShadowFront, pageFade(kit));
  shadowText(kit, 7, 0x28B3AC, 0x28B3B8, 0x28B3D4, 0x154, 0xC8, exeText(0x32EBC8));
  shadowText(kit, 7, 0x28B3E4, 0x28B3F0, 0x28B40C, 0x122, 0xDC, exeText(0x32EBD8));
  kit.colourRestore(0x28B418, 2, kColourShadowFront);
  scanLines(kit);   // the page's tail call: 0x277860(-1, -1, -1, -1, 0)
}

}  // namespace kamata::ui::menu::records_report
