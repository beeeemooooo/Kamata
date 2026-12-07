// The profile page `0x2B4248` and the shared player step `0x2B3838` (VS04, VS08; docs/behaviour/menus/vs_state_04.md).
#include <optional>
#include <string>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/ext/vs_panel.h"
#include "ui/menu/kit/ext/vs_profile.h"
#include "ui/menu/kit/ext/vs_player.h"
#include "ui/menu/kit/ext/vs_player_area.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::vs {

namespace {

// ---- Sites (the jal's address plus 8, from the disassembly of 0x2B3838) -------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kLayout = 0x2B38F0, kNavNoCars = 0x2B3A98, kNav = 0x2B3AD0, kConfirm = 0x2B3AEC, kCancelPad0 = 0x2B3B90, kCancelPad = 0x2B3BA0, kBackLayout = 0x2B3BD0;
constexpr Site kTopGauge = 0x2B3C00, kTopColourA = 0x2B3C14, kTopColourB = 0x2B3C20, kTopLine = 0x2B3C44, kBottomGauge = 0x2B3C58, kBottomColourA = 0x2B3C74, kBottomColourB = 0x2B3C80, kBottomLine = 0x2B3CA4;
constexpr FadeSites kNameFade{0x2B3CE8, 0x2B3D0C, 0x2B3D3C}, kCountFade{0x2B3D8C, 0x2B3DA0, 0x2B3DB8}, kLetterFade{0x2B3DC4, 0x2B3DD8, 0x2B3DF0};
constexpr Site kNameColour = 0x2B3D5C, kNameText = 0x2B3D74, kNameRestore = 0x2B3D80;
constexpr Site kKindColour = 0x2B3E00, kKindText = 0x2B3E1C, kTimesWidth = 0x2B3E34, kTimesColour = 0x2B3E50, kTimesText = 0x2B3E68, kCountWidth = 0x2B3E8C, kCountColour = 0x2B3EA8, kCountText = 0x2B3EC4;
constexpr LabelDigitSites kPlayerDigit{0x2B3ED8, 0x2B3EF8, 0x2B3F4C, 0x2B3F74};   // "PLAYER" and the digit: colour, text, back and front letters
constexpr Site kLetterRestore = 0x2B3F80, kCountRestore = 0x2B3F8C;
constexpr FadeSites kPanelFade{0x2B3FAC, 0x2B3FC0, 0x2B3FE0};
constexpr Site kPanelColour = 0x2B3FE8, kPanelSprite = 0x2B4008, kPanelPacket = 0x2B4010, kPanelRestore = 0x2B401C;
constexpr FadeSites kItemFadeA{0x2B4038, 0x2B4054, 0x2B406C}, kItemFadeB{0x2B4078, 0x2B408C, 0x2B40A4}, kItemFadeC{0x2B40B0, 0x2B40C4, 0x2B40DC};
constexpr Site kOkColourDim = 0x2B4104, kOkColour = 0x2B4114, kOkText = 0x2B4134, kLoadColour = 0x2B4154, kLoadText = 0x2B416C, kDefaultColourDim = 0x2B4194, kDefaultColour = 0x2B41A4, kDefaultText = 0x2B41C0;
constexpr Site kItemRestoreC = 0x2B41CC, kItemRestoreB = 0x2B41D8, kItemRestoreA = 0x2B41E4;

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitle = 0x334798, kTitleDetail = 0x3347A0;    // "GARAGE" and the empty text
constexpr std::uint32_t kNameFormat = 0x32FEF8;                        // "NO%02d %s"
constexpr std::uint32_t kKindTexts = 0x32FEA8, kKindTextBytes = 0x10;  // "STANDARD CAR", "EXTRA CAR", "OVAL ENGINE", "DUEL CAR"
constexpr std::uint32_t kTimesInstruction = 0x2B3E1C;                  // `addiu v0, zero, 'x'`: the character drawn between a kind and its count
constexpr std::uint32_t kOkLabel = 0x334780, kLoadLabel = 0x334788, kDefaultLabel = 0x334790;
constexpr LabelDigitData kPlayerDigitData{0x334778, 0x333A34, 0x333A38};   // "PLAYER", the letters' scale and the front letter's x (floats of the executable's small data)
constexpr int kKinds = 4, kKindRowStep = 0x23, kKindFirstRow = 0x78;
constexpr int kTop = 0x24, kItems = 0x36, kCounterMost = 0x5A;
constexpr int kBackdropItems = 0x21;   // (the rule pages' backdrop is vs_names.h's `kBackdropRules`)
constexpr int kItemOk = 0, kItemLoad = 1, kItemDefault = 2;
constexpr std::uint8_t kStepCard = 5, kStepCardRuns = 6;

std::uint8_t& cursorByte(Pool& pool, std::size_t which) { return reinterpret_cast<std::uint8_t*>(&playerWord(pool, player_word::kProfileCursor))[which]; }
std::int8_t cursor(Pool& pool) { return static_cast<std::int8_t>(cursorByte(pool, 0)); }
std::uint8_t& countByte(Pool& pool, int kind) { return reinterpret_cast<std::uint8_t*>(&playerWord(pool, player_word::kCounts))[kind]; }

// Case 1: the profile's cars by kind: the classes' first, second and third cars of the rows 0 to 17, then the special cars 18 to 26.
void countCars(Pool& pool, std::uint32_t player) {
  for (int kind = 0; kind < kKinds; ++kind) countByte(pool, kind) = 0;
  for (std::int32_t row = 0; row < static_cast<std::int32_t>(kClassCars); ++row)
    if (ownsCar(pool, player, row)) ++countByte(pool, row % 3);
  for (std::int32_t row = kClassCars; row < static_cast<std::int32_t>(kCarRows); ++row)
    if (ownsCar(pool, player, row)) ++countByte(pool, 3);
  std::uint8_t total = 0;
  for (int kind = 0; kind < kKinds; ++kind) total = static_cast<std::uint8_t>(total + countByte(pool, kind));
  cursorByte(pool, 1) = total;
  cursorByte(pool, 0) = total == 0 ? kItemDefault : kItemOk;
}

// Case 4: the cursor, then the decision or the cancel. Returns the handler's return when the page is left.
std::optional<Handler> choose(MenuKit& kit, Pool& pool, std::uint32_t player) {
  const int pad = static_cast<int>(player);
  std::uint32_t& selection = kit.word(word::kSelH);
  if (areaByte(pool, player, area::kProfile) == 1 || cursorByte(pool, 1) != 0) {
    selection = static_cast<std::uint32_t>(static_cast<std::int32_t>(cursor(pool)));
    if (kit.listNav(kNav, areaByte(pool, player, area::kProfile) == 1 ? 2 : 3, 1, pad, 0)) {
      cursorByte(pool, 0) = static_cast<std::uint8_t>(selection);
      return std::nullopt;
    }
  } else {   // no car: the cursor runs over LOAD and DEFAULT only
    selection = static_cast<std::uint32_t>(cursor(pool) - 1);
    if (kit.listNav(kNavNoCars, 2, 1, pad, 0)) {
      cursorByte(pool, 0) = static_cast<std::uint8_t>(selection + 1);
      return std::nullopt;
    }
  }
  if (kit.listConfirm(kConfirm, pad) == 0) {
    if (kit.listCancel(kCancelPad0, 0) == 0 && kit.listCancel(kCancelPad, pad) == 0) return std::nullopt;
    if (player == 0) return nextState(pool, player, vs_state::kRows, vs_state::kRows);   // player 1 back to the rule rows
    kit.layoutBlock(kBackLayout, kit.state().outside[outside_word::kLayoutCarSelect]);
    setBlockByte(pool, kBackdrop, kBackdropRules);
    return nextState(pool, player, vs_state::kGearbox1, vs_state::kGearbox1);   // player 2 back to player 1's gearbox
  }
  switch (cursor(pool)) {
    case kItemLoad:
      setBlockByte(pool, kBackdrop, kBackdropRules);
      setBlockByte(pool, kStep, kStepCard);
      setHalf(pool, kPageCounter2, 0);   // the card flow's first panel counter
      break;
    case kItemOk:
      setBlockByte(pool, kBackdrop, kBackdropRules);
      return nextState(pool, player, vs_state::kCar1, vs_state::kCar2);
    case kItemDefault:
      defaultProfile(kit, pool, static_cast<int>(player));   // returns to 0x2B3B74
      setBlockByte(pool, kStep, 1);
      setBlockByte(pool, kBackdrop, kBackdropRules);
      break;
    default: break;
  }
  return std::nullopt;
}

// The two lines sliding in at the top and the bottom.
void drawLines(MenuKit& kit, int ticks) {
  const int top = truncated(kit.gauge(kTopGauge, ticks - kTop, 0x12, 0x280));
  const std::uint32_t topA = kit.colour(kTopColourA, 0xF3), topB = kit.colour(kTopColourB, 0xF3);
  gradientLine(kit, kTopLine, 0, 0x59, top, 0x59, topA, topB, 0xFFFFFF);
  const int bottom = truncated(640.0f - kit.gauge(kBottomGauge, ticks - kTop, 0x12, 0x144));
  const std::uint32_t bottomA = kit.colour(kBottomColourA, 0xF3), bottomB = kit.colour(kBottomColourB, 0xF3);
  gradientLine(kit, kBottomLine, bottom, 0x13E, 0x280, 0x13E, bottomA, bottomB, 0xFFFFFF);
}

// The profile's name ("NO%02d %s"), the four counts, "PLAYER" and the player's digit in 3D letters.
void drawProfile(MenuKit& kit, Pool& pool, std::uint32_t player, int ticks) {
  view::MenuCallFrame& frame = kit.context().frame;
  fadeIn(kit, kNameFade, 0, 0xF8, ticks - kItems);
  std::string name;
  for (std::uint32_t i = 0; i < area::kNameBytes; ++i) {
    const auto ch = static_cast<char>(areaByte(pool, player, area::kName + i));
    if (ch == 0) break;
    name.push_back(ch);
  }
  const std::uint32_t line = u1b::bufferText(frame, kNameFormat, {u1b::FormatArg::number(areaByte(pool, player, player_byte::kNumber)), u1b::FormatArg::text(runtimeText(frame, name))});
  kit.text(kNameText, 2, 0x19, 0x46, line, kit.colour(kNameColour, 0xF8));
  kit.colourRestore(kNameRestore, 0, 0xF8);
  fadeIn(kit, kCountFade, 1, 0xFB, ticks - kItems);
  fadeIn(kit, kLetterFade, 2, 0xF3, ticks - kItems);
  const std::uint32_t times = immediateCharacter(kit, kTimesInstruction);
  for (int kind = 0, y = kKindFirstRow; kind < kKinds; ++kind, y += kKindRowStep) {
    kit.text(kKindText, 8, 0x3C, y, exeText(kKindTexts + kKindTextBytes * static_cast<std::uint32_t>(kind)), kit.colour(kKindColour, 0xFB));
    const int timesWidth = kit.textWidth(kTimesWidth, 8, times);
    kit.text(kTimesText, 8, 0x141 - timesWidth / 2, y, times, kit.colour(kTimesColour, 0xFB));
    const std::uint32_t count = digitText(kit, countByte(pool, kind));
    const int countWidth = kit.textWidth(kCountWidth, 8, count);
    kit.text(kCountText, 8, 0x156 - countWidth / 2, y, count, kit.colour(kCountColour, 0xFB));
  }
  labelWithDigit(kit, kPlayerDigit, kPlayerDigitData, 0xFB, static_cast<char>('1' + player));
  kit.colourRestore(kLetterRestore, 2, 0xF3);
  kit.colourRestore(kCountRestore, 1, 0xFB);
}

// The panel's sprite 0xD2 at the top.
void drawPanel(MenuKit& kit, int ticks) {
  fadeIn(kit, kPanelFade, 3, 0xFB, ticks - kTop);
  kit.sprite(kPanelSprite, 0xD2, -0x1C, 0, 0xFFFFFF, 1, kit.colour(kPanelColour, 0xFB));
  kit.directPacket(kPanelPacket, 0x258350, {0x14, 0, 0, 0});
  kit.colourRestore(kPanelRestore, 3, 0xFB);
}

// The three items: OK (dim without cars), LOAD and DEFAULT (dim on the default profile), the cursor's lit.
void drawItems(MenuKit& kit, Pool& pool, std::uint32_t player, int ticks) {
  fadeIn(kit, kItemFadeA, 4, 0xFB, ticks - kItems);
  fadeIn(kit, kItemFadeB, 5, 0xF8, ticks - kItems);
  fadeIn(kit, kItemFadeC, 6, 0xF7, ticks - kItems);
  const int at = cursor(pool);
  const std::uint32_t ok = cursorByte(pool, 1) == 0 ? kit.colour(kOkColourDim, 0xF7) : at == kItemOk ? kit.colour(kOkColourDim, 0xF8) : kit.colour(kOkColour, 0xFB);
  kit.text(kOkText, 8, 0x13E, 300, exeText(kOkLabel), ok);
  kit.text(kLoadText, 8, 0x188, 300, exeText(kLoadLabel), kit.colour(kLoadColour, at == kItemLoad ? 0xF8 : 0xFB));
  const bool isDefault = areaByte(pool, player, area::kProfile) == 1;
  const std::uint32_t def = isDefault ? kit.colour(kDefaultColourDim, 0xF7) : at == kItemDefault ? kit.colour(kDefaultColourDim, 0xF8) : kit.colour(kDefaultColour, 0xFB);
  kit.text(kDefaultText, 8, 0x1F2, 300, exeText(kDefaultLabel), def);
  kit.colourRestore(kItemRestoreC, 6, 0xF7);
  kit.colourRestore(kItemRestoreB, 5, 0xF8);
  kit.colourRestore(kItemRestoreA, 4, 0xFB);
}

// 0x2B3838's drawing, from the counter as the step left it.
void drawPage(MenuKit& kit, Pool& pool, std::uint32_t player) {
  const int ticks = counter(pool);
  if (ticks > kTop) drawLines(kit, ticks);
  if (ticks > kItems) drawProfile(kit, pool, player, ticks);
  if (ticks > kTop) drawPanel(kit, ticks);
  if (ticks > kItems) drawItems(kit, pool, player, ticks);
  stepCounter(pool, kCounterMost);
}

// 0x2B3838(player): the shared player step.
Handler playerStep(MenuKit& kit, Pool& pool, std::uint32_t player) {
  const bool items = counter(pool) > kItems;
  setBlockByte(pool, kBackdrop, items ? cursor(pool) + kBackdropItems : kBackdropRules);
  setBlockByte(pool, kStripSet, items ? 1 : 0);
  switch (signedByteAt(pool, kStep)) {
    case 0:
      kit.layoutBlock(kLayout, kit.state().outside[outside_word::kLayoutVs]);
      [[fallthrough]];
    case 1:
      countCars(pool, player);
      setBlockByte(pool, kStep, 2);
      setBlockByte(pool, kBackdrop, kBackdropRules);
      setCounter(pool, 0);
      break;
    case 2: setBlockByte(pool, kStep, 3); break;
    case 3:
      kit.hintPort(static_cast<int>(player));
      setBlockByte(pool, kStep, 4);
      break;
    case 4:
      if (const std::optional<Handler> left = choose(kit, pool, player)) return *left;
      break;
    default: break;
  }
  drawPage(kit, pool, player);
  return kStay;
}

}  // namespace

std::optional<Handler> profilePage(MenuKit& kit, Pool& pool, std::uint32_t player, CardFlow cardFlow) {
  slotPanel(kit, pool, kTitle, 0xFB, kTitleDetail, 0xFB);   // returns to 0x2B4280
  const std::int8_t step = signedByteAt(pool, kStep);
  if (step == kStepCard) {
    setBlockByte(pool, kStep, kStepCardRuns);
    setBlockByte(pool, kHold, 1);
  } else if (step != kStepCardRuns) {
    setBlockByte(pool, kHold, 0);
    return playerStep(kit, pool, player);
  }
  const std::optional<std::uint32_t> flow = cardFlow(kit, player == 0 ? 1 : 2);
  if (!flow) return std::nullopt;
  const std::uint32_t answer = *flow;
  if (answer == 1) setAreaByte(pool, player, area::kProfile, 0);
  if (answer == 1 || answer == 2) setBlockByte(pool, kStep, 0);
  return kStay;
}

}  // namespace kamata::ui::menu::kit::ext::vs
