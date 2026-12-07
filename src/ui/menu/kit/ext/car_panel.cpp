// The turntable's 2D panels: `0x27EB28` (the intro half: the car's name in 3D letters, its class, type and three dimensions) and `0x27F1A8` (the leaving half: the engine's name, class, displacement,
// transmission and drivetrain), called once a tick before the scene's own drawing (moved from the status report's files, K8 U5). Every text is the user's executable's or a label the function builds from
// immediates in its own code.
#include "ui/menu/kit/ext/turntable.h"

#include <algorithm>
#include <vector>

#include "ui/menu/kit/ext/car_table.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::turntable {

namespace {

namespace u1b = ext::u1b;
using Arg = u1b::FormatArg;

// ---- The game's numbers (both functions) ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr int kColourText = 0xFB, kColourRule = 0xF3;
constexpr std::uint32_t kLettersMode = 0xB000;
// The word the game stores as the cursor's third float: the intro reads gp - 0x6E8C (0x3337E4), the leaving half gp - 0x6E88 (0x3337E8); both hold the same float in the executable.
constexpr std::uint32_t kLettersScaleIntro = 0x3337E4, kLettersScaleLeaving = 0x3337E8;
constexpr float kLettersStartX = 600.0f, kLettersY = 50.0f;   // the 3D letters' cursor: 600.0 (`0x44160000`) less the name's own half width twice, and 50.0 (`0x42480000`)
constexpr int kNameFont = 1, kNameTextFont = 0, kNameY = 0x27, kNameBack = 0x14, kLabelFont = 6, kRight = 0x26C;
constexpr std::uint32_t kFormatText = 0x334140, kFormatClass = 0x32DF58, kFormatInches = 0x334150, kFormatCc = 0x334158;
constexpr int kClassCut = 7;                    // "CLASS :" of "CLASS : <class>": the game ends the buffer after 7 characters
constexpr std::uint32_t kColourClassBase = 0x79, kColourSpecial = 0xFC;

std::vector<std::uint8_t> exeName(MenuKit& kit, std::uint32_t address) {
  std::vector<std::uint8_t> name;
  for (std::uint32_t i = 0; i < 31; ++i) {
    const std::uint8_t c = static_cast<std::uint8_t>(kit.exeByte(address + i));
    if (c == 0) break;
    name.push_back(c);
  }
  name.push_back(0);   // the letters' width loop reads the terminator too
  return name;
}

// The 3D letters' cursor of the car's name: x 600.0 less the name's width (`0x2596B8` twice), the same in both halves.
float lettersCursor(MenuKit& kit, const std::vector<std::uint8_t>& name, std::uint32_t scaleAddress) {
  const float half = kit.lettersHalfWidth(name.data(), name.size() - 1, kit.exeReal(scaleAddress));
  return kLettersStartX + half + half;
}

// One line of text at a fixed place or right aligned: the colour is fetched before the text call, as the game's argument list does.
void textLine(MenuKit& kit, Site colourSite, Site textSite, int font, int x, int y, std::uint32_t text, int colourId) {
  const std::uint32_t colour = kit.colour(colourSite, colourId);
  kit.text(textSite, font, x, y, text, colour);
}
void rightLine(MenuKit& kit, Site widthSite, Site colourSite, Site textSite, int y, std::uint32_t text, int colourId) {
  const int width = kit.textWidth(widthSite, kLabelFont, text);
  textLine(kit, colourSite, textSite, kLabelFont, kRight - width, y, text, colourId);
}

// The fade of the colour entry 0xF0 over the panel's own timer and the first two sites of the heading: shared by both halves.
struct HeadingSites {
  Site save, gauge, fade, width, colour, text, letters, restore;
};
void heading(MenuKit& kit, const HeadingSites& s, std::uint32_t function, std::uint32_t nameSlot, std::uint32_t nameAddress, const std::vector<std::uint8_t>& name, std::uint32_t scaleAddress) {
  kit.colourSave(s.save, 0, 0xF0);
  const float level = kit.gauge(s.gauge, static_cast<int>(kit.word(word::kCounter)), 0x40, 0x7F);
  kit.colourFade(s.fade, 0xF0, static_cast<int>(127.0f - level) & 0xFF);
  const float cursor = lettersCursor(kit, name, scaleAddress);
  const std::uint32_t text = u1b::bufferText(kit.context().frame, kFormatText, {Arg::text(inlineLabel(function, nameSlot))});
  const int width = kit.textWidth(s.width, kNameFont, inlineLabel(function, nameSlot));   // the game measures the label on its stack, not the formatted copy
  textLine(kit, s.colour, s.text, kNameTextFont, static_cast<int>(cursor) - width - kNameBack, kNameY, text, kColourText);
  letters3d(kit, s.letters, exeText(nameAddress), kLettersMode, cursor, kLettersY, kit.exeReal(scaleAddress));
  kit.colourRestore(s.restore, 0, 0xF0);
}

// The rule under the heading and the class line, which both halves draw the same way.
void ruleAndClass(MenuKit& kit, Site colourA, Site colourB, Site ruleSite, Site widthSite, Site colourSiteA, Site textSiteA, Site widthSiteB, Site colourSiteB, Site textSiteB, std::uint32_t function,
                  std::uint32_t classSlot, int classIndex, Site colourSiteSpecial, Site textSiteSpecial) {
  const std::uint32_t ruleA = kit.colour(colourA, kColourRule);
  const std::uint32_t ruleB = kit.colour(colourB, kColourRule);
  gradientLine(kit, ruleSite, 10, 0x36, 0x276, 0x36, ruleA + 0x80000000u, ruleB, 0xFFFFFF);
  const std::uint32_t full = u1b::bufferText(kit.context().frame, kFormatClass, {Arg::text(inlineLabel(function, classSlot))});
  const int width = kit.textWidth(widthSite, kLabelFont, full);
  textLine(kit, colourSiteA, textSiteA, kLabelFont, kRight - width, 0x3E, cutText(kit.context().frame, full, kClassCut), kColourText);
  const std::uint32_t only = u1b::bufferText(kit.context().frame, kFormatText, {Arg::text(inlineLabel(function, classSlot))});
  const int widthB = kit.textWidth(widthSiteB, kLabelFont, only);
  if (classIndex == 3 && colourSiteSpecial != 0) textLine(kit, colourSiteSpecial, textSiteSpecial, kLabelFont, kRight - widthB, 0x3E, only, static_cast<int>(kColourSpecial));
  else textLine(kit, colourSiteB, textSiteB, kLabelFont, kRight - widthB, 0x3E, only, static_cast<int>(kColourClassBase) + classIndex);
}

// The closing rule and the two prompts at the bottom (not drawn in the state the garage reuses the function in).
void footer(MenuKit& kit, Site colourA, Site colourB, Site ruleSite, bool prompts, std::uint32_t labelA, Site colourSiteA, Site textSiteA, std::uint32_t labelB, Site widthSite, Site colourSiteB, Site textSiteB) {
  const std::uint32_t a = kit.colour(colourA, kColourRule);
  const std::uint32_t b = kit.colour(colourB, kColourRule);
  gradientLine(kit, ruleSite, 10, 400, 0x276, 400, a, b, 0xFFFFFF);
  if (!prompts) return;
  textLine(kit, colourSiteA, textSiteA, kNameTextFont, 0x14, 0x17E, exeText(labelA), kColourText);
  const int width = kit.textWidth(widthSite, 2, exeText(labelB));
  textLine(kit, colourSiteB, textSiteB, kNameTextFont, 0xA0 - width / 2, 0x196, exeText(labelB), kColourText);
}

}  // namespace

// ---- 0x27EB28 -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void drawIntroPanel(MenuKit& kit) {
  constexpr std::uint32_t kFunction = 0x27EB28, kTable = 0x304B90, kRowSize = 0x18;
  constexpr std::uint32_t kStrideName = 0x304B9B, kType = 0x304B9C, kClass = 0x304B9D, kFigures = 0x304BA0;
  constexpr std::uint32_t kTypeDrift = 0x32DF68, kTypeGrip = 0x32DF78, kColon = 0x334148;
  constexpr std::uint32_t kFigureLabel[3] = {0x32DF88, 0x32DF98, 0x32DFA8};
  constexpr int kFigureY[3] = {0x5E, 0x6E, 0x7E};
  constexpr Site kLabelColour[3] = {0x27EEEC, 0x27EF98, 0x27F02C}, kLabelText[3] = {0x27EF04, 0x27EFB0, 0x27F044}, kColonColour[3] = {0x27EF14, 0x27EFB8, 0x27F04C}, kColonText[3] = {0x27EF2C, 0x27EFD0, 0x27F064},
                kValueWidth[3] = {0x27EF5C, 0x27EFF0, 0x27F084}, kValueColour[3] = {0x27EF68, 0x27EFFC, 0x27F090}, kValueText[3] = {0x27EF80, 0x27F014, 0x27F0A8};
  const std::uint32_t row = selectedCarHalf(kit, car_table::kModelColumn) * kRowSize;   // the intro's table is by the car's model (`0x304A48 + 12 * car`, halfword 0)
  const std::uint32_t nameAddress = kTable + row;
  const std::uint32_t nameIndex = std::min<std::uint32_t>(static_cast<std::uint8_t>(kit.exeByte(kStrideName + row)), 7);   // 8 names from slot 4
  const std::uint32_t classIndex = std::min<std::uint32_t>(static_cast<std::uint8_t>(kit.exeByte(kClass + row)), 2);       // 3 classes from slot 1
  const HeadingSites sites{0x27EC8C, 0x27ECA0, 0x27ECC0, 0x27ED48, 0x27ED68, 0x27ED80, 0x27ED8C, 0x27ED98};
  heading(kit, sites, kFunction, 4 + nameIndex, nameAddress, exeName(kit, nameAddress), kLettersScaleIntro);
  ruleAndClass(kit, 0x27EDA0, 0x27EDB0, 0x27EDD4, 0x27EDFC, 0x27EE0C, 0x27EE24, 0x27EE48, 0x27EE58, 0x27EE70, kFunction, 1 + classIndex, static_cast<int>(classIndex), 0, 0);

  const std::uint32_t type = exeText(kit.exeByte(kType + row) == 0 ? kTypeDrift : kTypeGrip);
  rightLine(kit, 0x27EEA8, 0x27EEB4, 0x27EED4, 0x4E, type, kColourText);
  for (int i = 0; i < 3; ++i) {
    textLine(kit, kLabelColour[i], kLabelText[i], kLabelFont, 0x1A2, kFigureY[i], exeText(kFigureLabel[i]), kColourText);
    textLine(kit, kColonColour[i], kColonText[i], kLabelFont, 0x214, kFigureY[i], exeText(kColon), kColourText);
    const std::uint32_t value = u1b::bufferText(kit.context().frame, kFormatInches, {Arg::number(static_cast<std::int16_t>(kit.exeHalf(kFigures + row + static_cast<std::uint32_t>(i) * 2)))});
    rightLine(kit, kValueWidth[i], kValueColour[i], kValueText[i], kFigureY[i], value, kColourText);
  }
  footer(kit, 0x27F0B0, 0x27F0BC, 0x27F0E0, kit.word(word::kState) != 0x15, 0x32DFB8, 0x27F10C, 0x27F124, 0x32DFD0, 0x27F140, 0x27F15C, 0x27F174);
}

// ---- 0x27F1A8 -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void drawLeavingPanel(MenuKit& kit) {
  constexpr std::uint32_t kFunction = 0x27F1A8, kTable = car_table::kSpecTable, kRowSize = car_table::kSpecRowBytes;
  constexpr std::uint32_t kNameKind = 0x304D93, kClass = 0x304D94, kTypeText = 0x304D95, kDisplacement = 0x304DAE, kGear = 0x304DAC, kDrive = 0x304DAB;
  constexpr std::uint32_t kLabel[3] = {0x32E080, 0x32E090, 0x32E0A0};
  constexpr int kY[3] = {0x5E, 0x6E, 0x7E};
  constexpr int kLabelX[3] = {0x181, 0x17E, 0x19E};
  constexpr Site kLabelColour[3] = {0x27F69C, 0x27F714, 0x27F794}, kLabelText[3] = {0x27F6B4, 0x27F72C, 0x27F7AC}, kValueWidth[3] = {0x27F6D8, 0x27F758, 0x27F7D4}, kValueColour[3] = {0x27F6E4, 0x27F764, 0x27F7E0},
                kValueText[3] = {0x27F6FC, 0x27F77C, 0x27F7F8};
  const std::uint32_t row = selectedCarHalf(kit, car_table::kEngineColumn) * kRowSize;   // the leaving half's by its engine (halfword 1, at +2)
  const std::uint32_t nameAddress = kTable + row;
  const std::uint32_t nameIndex = std::min<std::uint32_t>(static_cast<std::uint8_t>(kit.exeByte(kNameKind + row)), 7);   // 8 names from slot 5
  const std::uint32_t classByte = static_cast<std::uint8_t>(kit.exeByte(kClass + row));
  const std::uint32_t classIndex = std::min<std::uint32_t>(classByte, 3);                                             // 4 classes from slot 1
  const HeadingSites sites{0x27F3F4, 0x27F40C, 0x27F430, 0x27F4BC, 0x27F4DC, 0x27F4F4, 0x27F500, 0x27F50C};
  heading(kit, sites, kFunction, 5 + nameIndex, nameAddress, exeName(kit, nameAddress), kLettersScaleLeaving);
  ruleAndClass(kit, 0x27F514, 0x27F524, 0x27F548, 0x27F570, 0x27F580, 0x27F598, 0x27F5BC, 0x27F600, 0x27F618, kFunction, 1 + classIndex, static_cast<int>(classByte), 0x27F5D8, 0x27F5F0);

  rightLine(kit, 0x27F65C, 0x27F66C, 0x27F684, 0x4E, u1b::bufferText(kit.context().frame, kFormatText, {Arg::text(exeText(kTypeText + row))}), kColourText);
  const std::uint32_t gearSlot = 19 + std::min<std::uint32_t>(static_cast<std::uint8_t>(kit.exeByte(kGear + row)), 5);
  const std::uint32_t driveSlot = 13 + std::min<std::uint32_t>(static_cast<std::uint8_t>(kit.exeByte(kDrive + row)), 5);
  const std::uint32_t values[3] = {u1b::bufferText(kit.context().frame, kFormatCc, {Arg::number(static_cast<std::int16_t>(kit.exeHalf(kDisplacement + row)))}),
                                   u1b::bufferText(kit.context().frame, kFormatText, {Arg::text(inlineLabel(kFunction, gearSlot))}),
                                   u1b::bufferText(kit.context().frame, kFormatText, {Arg::text(inlineLabel(kFunction, driveSlot))})};
  for (int i = 0; i < 3; ++i) {
    textLine(kit, kLabelColour[i], kLabelText[i], kLabelFont, kLabelX[i], kY[i], exeText(kLabel[i]), kColourText);
    rightLine(kit, kValueWidth[i], kValueColour[i], kValueText[i], kY[i], values[i], kColourText);
  }
  footer(kit, 0x27F800, 0x27F80C, 0x27F830, kit.word(word::kState) != 0x1A, 0x32E0B0, 0x27F85C, 0x27F874, 0x32E0C8, 0x27F890, 0x27F8AC, 0x27F8C4);
}

}  // namespace kamata::ui::menu::kit::ext::turntable
