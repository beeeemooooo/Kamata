#include "ui/menu/screens/sound_setup/sound_setup.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/options_list.h"

namespace kamata::ui::menu {

namespace {

using namespace sound_setup;
namespace race = kit::ext::race;
namespace u1b = kit::ext::u1b;

// ---- Sites ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// 0x291D80, the page's logic.
constexpr Site kHint = 0x291DA0, kList = 0x291DA8, kFadeIn = 0x291DC4;
constexpr Site kConfirm = 0x291E54, kConfirmFade = 0x291E64, kConfirmLeave = 0x291E78;
constexpr Site kCancel = 0x291EB4, kCancelFade = 0x291EC4, kCancelLeave = 0x291ED8;
constexpr Site kRestoreLevel[3] = {0x291F3C, 0x291F50, 0x291F64}, kRestoreStereo = 0x291F74;
constexpr Site kRowNav = 0x291FA8, kLevelNav = 0x291FE8, kSetLevelSite[3] = {0x292010, 0x292024, 0x292038};
constexpr Site kStopForEffects = 0x29205C, kStopForVoice = 0x29208C, kOutputNav = 0x2920D4;
constexpr Site kTailCall = 0x24F634;   // the page's tail calls (the sample sound, the stereo word) keep the dispatcher's return address

// 0x2918F0, the drawing.
constexpr Site kRowSave = 0x29199C, kRowPulseGauge = 0x2919B8, kRowPulse = 0x2919D8, kRowLabelGauge = 0x2919F8, kRowLabelFaded = 0x291A24, kBarColourSelected = 0x291A34, kBarSelected = 0x291A4C;
constexpr Site kRowDim = 0x291A5C, kBarColour = 0x291A6C, kBar = 0x291A84, kMarkColour = 0x291A90, kMark = 0x291AB8, kRowRestore = 0x291AC4, kLabelColour = 0x291ACC, kLabel = 0x291AE8;
constexpr Site kOutputGauge = 0x291B28, kOutputFaded = 0x291B54, kOutputColour = 0x291B60, kOutputLabel = 0x291B88, kStereoFaded = 0x291BC4, kMonoFaded = 0x291BF8;
constexpr Site kFrameColour = 0x291C00, kFrameSprite = 0x291C20, kFrameLine0 = 0x291C28, kFrameLine1 = 0x291C34, kFrameLine = 0x291C58, kFrameEndColour = 0x291C60, kFrameEnd = 0x291C80;
constexpr Site kRuleColours[3][2] = {{0x291C88, 0x291C94}, {0x291CC0, 0x291CCC}, {0x291CF8, 0x291D04}}, kRules[3] = {0x291CB8, 0x291CF0, 0x291D28};
constexpr Site kHelpColour = 0x291D30, kHelp = 0x291D48, kPacket = 0x291D50;

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kDrawFunction = 0x2918F0;   // builds the rows' three labels on its stack (inline labels 1 to 3)
constexpr std::uint32_t kStringFormat = 0x334310, kOutputText = 0x334318, kStereoText = 0x334320, kMonoText = 0x334328, kHelpText = 0x334330;
constexpr std::uint32_t kBarHelper = 0x25B730;   // the level's bar (writes its packet inline: a helper call)
constexpr std::uint32_t kPacketWriter = 0x258350;
constexpr int kHintSet = 10;
constexpr int kRows = 4, kLevelRows = 3, kLevelSteps = 0xF, kOutputChoices = 2;
constexpr int kOutputRow = 3;
constexpr std::uint32_t kSubOpen = 0, kSubList = 1, kSubConfirm = 2, kSubCancel = 3;
constexpr int kOptionsScreen = 5;
constexpr std::uint32_t kOptionsList = 2, kSoundItem = 2;
constexpr std::uint32_t kTextFirst = 0x78, kTextOutput = 0x7B;
constexpr std::int32_t kEffectsSample = 0x2BE, kVoiceSample = 0x2BD;

std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
int toInt(float v) { return static_cast<int>(v); }

// The level of row `row` (0 music, 1 effects, 2 voice): the record's bytes 0x2299, 0x229A and 0x229B.
std::uint8_t& level(career::Record& record, int row) { return row == 0 ? record.volume_2 : row == 1 ? record.volume_0 : record.volume_1; }
int signedByte(std::uint8_t b) { return static_cast<std::int8_t>(b); }

// `0x2993E0` for the three ramps, in the game's order (effects, voice, music), from the record.
void setLevels(MenuKit& kit, const Site (&sites)[3]) {
  career::Record& r = kit.record();
  kit.sound(sites[0], SoundFn::OptionLevel, {0, signedByte(r.volume_0) + 1});
  kit.sound(sites[1], SoundFn::OptionLevel, {1, signedByte(r.volume_1) + 1});
  kit.sound(sites[2], SoundFn::OptionLevel, {2, signedByte(r.volume_2) + 1});
}

void leaveToOptions(MenuKit& kit, Site site) {
  kit.enterScreen(site, kOptionsScreen, -1, 0);
  kit.word(word::kSelV) = kSoundItem;
  kit.word(word::kSubMode) = kSubList;
  kit.word(word::kState) = kOptionsList;
}

// 0x291D80
void stepPage(MenuKit& kit, std::uint32_t& saved) {
  career::Record& record = kit.record();
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& selection = kit.word(word::kSelV);
  hintSet(kit, kHint, kHintSet);
  options::slidingList(kit, static_cast<int>(kSoundItem), kList);
  if (subMode == kSubOpen) {
    const int fade = kit.fadeInStep(kFadeIn);
    if (fade == 1) {
      subMode = kSubList;
    } else if (fade == 2) {   // the page's first tick: what it found, for the cancel button
      saved = static_cast<std::uint32_t>(record.volume_2) | (static_cast<std::uint32_t>(record.volume_0) << 8) | (static_cast<std::uint32_t>(record.volume_1) << 16) |
              (static_cast<std::uint32_t>(record.sound_output_mode) << 24);
      selection = 0;
    }
  }
  if (subMode == kSubConfirm || (subMode == kSubList && kit.listConfirm(kConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kConfirmFade)) subMode = kSubConfirm;
    else leaveToOptions(kit, kConfirmLeave);
  }
  if (subMode != kSubCancel) {
    if (subMode != kSubList) return;
    if (kit.listCancel(kCancel, 0) == 0) goto rows;
  }
  if (!kit.fadeOutStep(kCancelFade)) {
    subMode = kSubCancel;
  } else {
    leaveToOptions(kit, kCancelLeave);
    record.volume_2 = static_cast<std::uint8_t>(saved);
    record.volume_0 = static_cast<std::uint8_t>(saved >> 8);
    record.volume_1 = static_cast<std::uint8_t>(saved >> 16);
    record.sound_output_mode = static_cast<std::uint8_t>(saved >> 24);
    setLevels(kit, kRestoreLevel);
    kit.sound(kRestoreStereo, SoundFn::OptionStereo, {1 - signedByte(record.sound_output_mode)});
  }
rows:
  if (subMode != kSubList) return;
  if (kit.listNav(kRowNav, kRows, 0, 0, 0)) kit.word(word::kTimer20) = 0;
  std::uint32_t& value = kit.word(word::kSelH);
  const int row = asInt(selection);
  if (row < kLevelRows) {
    std::uint8_t& byte = level(record, row);
    value = asWord(signedByte(byte));
    if (!kit.listNav(kLevelNav, kLevelSteps, 3, 0, -1)) return;
    byte = static_cast<std::uint8_t>(value);
    setLevels(kit, kSetLevelSite);
    if (row == 1) {
      kit.sound(kStopForEffects, SoundFn::Fn2A0898, {});
      kit.sound(kTailCall, SoundFn::SoundStart, {kEffectsSample, 0xFFFF, 0});
    } else if (row == 2) {
      kit.sound(kStopForVoice, SoundFn::Fn2A0898, {});
      kit.sound(kTailCall, SoundFn::SoundStart, {kVoiceSample, 0xFFFF, 1});
    }
  } else {
    value = asWord(signedByte(record.sound_output_mode));
    if (!kit.listNav(kOutputNav, kOutputChoices, 1, 0, 0)) return;
    record.sound_output_mode = static_cast<std::uint8_t>(value);
    kit.sound(kTailCall, SoundFn::OptionStereo, {1 - signedByte(static_cast<std::uint8_t>(value))});
  }
}

// 0x2918F0
void drawPage(MenuKit& kit) {
  career::Record& record = kit.record();
  view::MenuCallFrame& frame = kit.context().frame;
  std::uint32_t& pulse = kit.word(word::kTimer20);
  pulse += 1;
  const int timer = asInt(pulse);
  const int selection = asInt(kit.word(word::kSelV));
  int y = 0x8C;
  for (int row = 0; row < kLevelRows; ++row) {
    const std::uint32_t label = inlineLabel(kDrawFunction, static_cast<std::uint32_t>(row + 1));
    const int step = signedByte(level(record, row)) + 1;
    kit.colourSave(kRowSave, 1, 0xFB);
    if (row == selection) {
      kit.colourFade(kRowPulse, 0xFB, toInt(64.0f - kit.gauge(kRowPulseGauge, timer, 0x12, 0x3F)));
      const std::uint32_t faded = u1b::bufferText(frame, kStringFormat, {u1b::FormatArg::text(label)});
      const int alpha = toInt(127.0f - kit.gauge(kRowLabelGauge, timer, 0x12, 0x7F));
      kit.textFaded(kRowLabelFaded, 7, 0x97, y, faded, 0xF8, alpha);
      race::helper(kit, kBarSelected, kBarHelper, {asWord(step), 0, kit.colour(kBarColourSelected, 0xF0), 0xE1, asWord(y - 3)});
    } else {
      kit.colourFade(kRowDim, 0xFB, 0x40);
      race::helper(kit, kBar, kBarHelper, {asWord(step), 0, kit.colour(kBarColour, 0xF3), 0xE1, asWord(y - 3)});
    }
    kit.sprite(kMark, 0x88, 0x7B, y - 2, 0xFFFFFF, 1, kit.colour(kMarkColour, 0xFB));
    kit.colourRestore(kRowRestore, 1, 0xFB);
    kit.text(kLabel, 7, 0x97, y, label, kit.colour(kLabelColour, 0xFB));
    y += 0x19;
  }
  if (selection == kOutputRow) {
    const std::uint32_t faded = u1b::bufferText(frame, kOutputText);
    kit.textFaded(kOutputFaded, 7, 0x90, 0xFA, faded, 0xF8, toInt(127.0f - kit.gauge(kOutputGauge, timer, 0x12, 0x7F)));
  }
  kit.text(kOutputLabel, 7, 0x90, 0xFA, exeText(kOutputText), kit.colour(kOutputColour, 0xFB));
  const int mode = signedByte(record.sound_output_mode);
  kit.textFaded(kStereoFaded, 7, 0x106, 0xFA, u1b::bufferText(frame, kStereoText), 0xFB, mode == 0 ? 1 : 0x40);
  kit.textFaded(kMonoFaded, 7, 0x179, 0xFA, u1b::bufferText(frame, kMonoText), 0xFB, mode == 1 ? 1 : 0x40);
  kit.sprite(kFrameSprite, 0x5F, 0xDB, 0xD6, 0xFFFFFF, 1, kit.colour(kFrameColour, 0xFB));
  {
    const std::uint32_t c0 = kit.colour(kFrameLine0, 0xF3);
    const std::uint32_t c1 = kit.colour(kFrameLine1, 0xF3);
    gradientLine(kit, kFrameLine, 0xE6, 0xDC, 0x1BC, 0xDC, c0, c1, 0xFFFFFF);
  }
  kit.sprite(kFrameEnd, 0x87, 0x1BA, 0xD9, 0xFFFFFF, 1, kit.colour(kFrameEndColour, 0xFB));
  constexpr int kRuleY[3] = {0x78, 0xEF, 0x110};
  for (int i = 0; i < 3; ++i) {
    const std::uint32_t c0 = kit.colour(kRuleColours[i][0], 0xF3);
    const std::uint32_t c1 = kit.colour(kRuleColours[i][1], 0xF3);
    gradientLine(kit, kRules[i], 0, kRuleY[i], 0x280, kRuleY[i], c0, c1, 0xFFFFFF);
  }
  kit.text(kHelp, 7, 0x1D6, 0xD7, exeText(kHelpText), kit.colour(kHelpColour, 0xFB));
  kit.directPacket(kPacket, kPacketWriter, {0x14, 0, 0, 0});
}

}  // namespace

// The dispatcher's case 8: the information line's text for the row (the output row's by the output chosen), the logic, the drawing.
MenuResult stepSoundSetup(MenuKit& kit, std::size_t row) {
  const std::uint32_t selection = kit.word(word::kSelV);
  kit.word(word::kTextId) = selection == static_cast<std::uint32_t>(kOutputRow) ? asWord(signedByte(kit.record().sound_output_mode) + static_cast<int>(kTextOutput)) : selection + kTextFirst;
  stepPage(kit, kit.state().screen[row][kSaved]);
  drawPage(kit);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
