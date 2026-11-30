#include "ui/menu/screens/race_mode_list/race_mode_list.h"

#include <array>

#include "career/rules/mode_gate.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/mode_carousel/mode_carousel.h"

namespace kamata::ui::menu {

namespace u1b = kit::ext::u1b;

namespace {

// ---- Sites ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// 0x275678 (the trace's `ra`; the ones marked were read from the disassembly, jal address plus 8).
constexpr Site kHintSet = 0x275750;
constexpr Site kModeSound = 0x275758;         // 0x2A0898 without arguments
constexpr Site kListNav = 0x2757BC;
constexpr Site kGateCueA = 0x275890, kGateCueB = 0x2758A0;   // group 0 shut (disassembly)
constexpr Site kGateCueC = 0x2758F4, kGateCueD = 0x275904;   // group 1 shut (disassembly)
constexpr Site kEnterCarouselFromExit = 0x275958;            // (disassembly)
constexpr Site kExitCue = 0x275968;                          // (disassembly)
constexpr Site kFadeOut = 0x275988;
constexpr Site kEnterRunner = 0x2759B8;
constexpr Site kSelectSound = 0x2759E0;
constexpr Site kSelectCue = 0x2759F8;
constexpr Site kListCancel = 0x275A28;                       // (disassembly)
constexpr Site kEnterCarouselFromCancel = 0x275A74;          // (disassembly)

// 0x2750B0.
constexpr Site kArrowLeft = 0x27530C, kArrowRight = 0x275324;
constexpr Site kTitleWidth = 0x2753DC, kTitleColour = 0x2753F4, kTitleText = 0x27540C;
constexpr Site kRuleColourA = 0x275414, kRuleColourB = 0x275420, kRuleLine = 0x275444;
constexpr Site kNameWidth = 0x27547C, kNameColour = 0x275494, kNameText = 0x2754AC;
constexpr Site kLineAWidth = 0x2754E4, kLineAColour = 0x2754FC, kLineAText = 0x275514;
constexpr Site kLineBWidth = 0x27554C, kLineBColour = 0x275564, kLineBText = 0x27557C;
constexpr Site kPacketKick = 0x2755A0;                       // stores, not a call (assumed address)
constexpr Site kPictureSprite = 0x2755D4;
constexpr Site kPicture = 0x275604;                          // 0x274428, a scene request
constexpr Site kPictureSwizzle = 0x275628;                   // 0x274528, only for the exit row

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleFormat = 0x32D420;             // "SELECT RACE MODE"
constexpr std::uint32_t kQuotedFormat = 0x3340A8;
constexpr std::uint32_t kNameTable = 0x32D080;               // 8 entries of 16 bytes: EXIT, then the seven modes
constexpr std::uint32_t kLineATable = 0x32D100;              // 8 entries of 56 bytes
constexpr std::uint32_t kLineBTable = 0x32D2C0;              // 8 entries of 44 bytes
constexpr int kModes = 7;
constexpr int kNavDelay = 0x14;
constexpr std::uint32_t kCounterLimit = 0x77;
constexpr std::uint32_t kExitItem = 0x20;
constexpr std::int32_t kShutTimer = -0xD2;                   // the notice's display time
constexpr std::uint32_t kSubModeFadeIn = 0, kSubModeWait = 1, kSubModeLeaving = 2;
constexpr std::size_t kWord54 = blockIndex(0x1E30854);       // "the select cue was made"
constexpr std::size_t kWord58 = blockIndex(0x1E30858);       // cleared every tick (a tick counter of the loader's)

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// 0x2750B0: the unlocked modes in order (the row's mode), the title, the mode's name and two lines, the picture, the backdrop.
void drawModeList(MenuKit& kit) {
  const career::Record& record = kit.record();
  std::array<int, 8> modes;
  modes.fill(-1);
  int found = 0;
  for (int i = 0; i < kModes; ++i)
    if (record.mode_unlocked[static_cast<std::size_t>(i)] != 0) modes[static_cast<std::size_t>(found++)] = i;
  const int entry = modes[static_cast<std::size_t>(kit.word(word::kSelH)) & 7];   // -1: the exit row

  arrow(kit, kArrowLeft, 0x56, 0xC2, 0x1C, 2, 0x80000000u);
  arrow(kit, kArrowRight, 0x237, 0xC2, 0x1C, 3, 0x80000000u);
  std::uint32_t& counter = kit.word(word::kCounter);
  counter += counter != kCounterLimit ? 1u : 0u;

  const auto line = [&](int font, int y, std::uint32_t ref, Site widthSite, Site colourSite, Site textSite) {
    const int width = kit.textWidth(widthSite, font, ref);
    kit.text(textSite, font, 0x140 - width / 2, y, ref, kit.colour(colourSite, 0xFB));
  };
  using Arg = u1b::FormatArg;
  view::MenuCallFrame& frame = kit.context().frame;
  line(1, 0x56, exeText(kTitleFormat), kTitleWidth, kTitleColour, kTitleText);
  const std::uint32_t rule0 = kit.colour(kRuleColourA, 0xF3);
  const std::uint32_t rule1 = kit.colour(kRuleColourB, 0xF3);
  gradientLine(kit, kRuleLine, 0x80, 0x67, 0x200, 0x67, rule0, rule1, 0xFFFFFF);

  const std::uint32_t slot = static_cast<std::uint32_t>(entry + 1);   // entry -1 reads the first table entry
  line(7, 0x120, u1b::bufferText(frame, kQuotedFormat, {Arg::text(exeText(kNameTable + slot * 16))}), kNameWidth, kNameColour, kNameText);
  line(5, 0x134, exeText(kLineATable + slot * 56), kLineAWidth, kLineAColour, kLineAText);
  line(5, 0x142, exeText(kLineBTable + slot * 44), kLineBWidth, kLineBColour, kLineBText);

  kit.directPacket(kPacketKick, 2, {0xE, 1, 0x3F, 0});
  kit.sprite(kPictureSprite, 0x2A, 0, 0x70, 0xFFFFFF, 1, 0x80808080u);
  // 0x220100 (a wait on the GPU) is not modelled; 0x274428 decodes picture set entry + 7 (the exit row's is set 6), frame counter / 2.
  u1b::pictureRequest(kit, u1b::kScenePicture, kPicture, static_cast<std::uint32_t>(entry + 7), counter / 2);
  if (entry == -1) u1b::pictureRequest(kit, u1b::kScenePictureSwizzle, kPictureSwizzle, 0, 0);
  u1b::menuBackdrop(kit);
}

}  // namespace

MenuResult stepRaceModeList(MenuKit& kit, std::size_t row) {
  (void)row;   // the screen keeps no state of its own: its words are the block's
  const career::Record& record = kit.record();
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& selection = kit.word(word::kSelH);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& timer = kit.word(word::kTimer18);
  std::uint32_t& textId = kit.word(word::kTextId);
  std::uint32_t& flag = kit.word(word::kFlag);
  const int count = record.mode_unlocked_count;

  hintSet(kit, kHintSet, 1);
  kit.sound(kModeSound, SoundFn::Fn2A0898, {});
  kit.word(kWord58) = 0;
  if (subMode == kSubModeFadeIn && counter == static_cast<std::uint32_t>(kNavDelay)) subMode = kSubModeWait;
  if (subMode == kSubModeWait && asInt(counter) >= kNavDelay && kit.listNav(kListNav, count, 1, 0, 0)) {
    timer = 0;
    flag = 0;
    counter = 0;
  }
  timer += 1;
  if (asInt(timer) > 0) textId = career::mode_list_item(record, asInt(selection));

  const bool confirmed = subMode == kSubModeLeaving || (subMode == kSubModeWait && kit.pads().pad[0].decision != 0);
  if (confirmed) {
    const career::ModeGateResult gate = career::mode_list_gate(record, textId);
    if (gate.gate != career::ModeGate::Open) {
      const bool first = gate.gate == career::ModeGate::ShutByGroup0;
      kit.sound(first ? kGateCueA : kGateCueC, SoundFn::Cue, {0x235, 0xFFFF, 3});
      kit.sound(first ? kGateCueB : kGateCueD, SoundFn::Cue, {2, 0xFFFF, 3});
      timer = static_cast<std::uint32_t>(kShutTimer);
      textId = gate.item;
      drawModeList(kit);
    } else if (selection == static_cast<std::uint32_t>(count - 1)) {
      drawModeList(kit);
      kit.word(word::kSelHPrev) = 7;
      kit.enterScreen(kEnterCarouselFromExit, 0x15, 3, 1);
      kit.sound(kExitCue, SoundFn::Cue, {2, 0xFFFF, 3});
      flag = 1;
      textId = kExitItem;
      subMode = kSubModeWait;
    } else if (kit.fadeOutStep(kFadeOut)) {
      drawModeList(kit);
      flag = 0;
      subMode = kSubModeFadeIn;
      kit.word(kWord54) = 0;
      kit.enterScreen(kEnterRunner, asInt(textId) - 0xD, 5, 1);
    } else {
      drawModeList(kit);
      if (kit.word(kWord54) == 0) {
        kit.word(kWord54) = 1;
        kit.sound(kSelectSound, SoundFn::Fn2A0898, {});
        kit.sound(kSelectCue, SoundFn::Cue, {asInt(textId) * 2 + 0x1D6, 0xFFFF, 3});
      }
      subMode = kSubModeLeaving;
    }
  } else {
    kit.word(kWord54) = 0;
    drawModeList(kit);
  }

  if (subMode == kSubModeWait && kit.listCancel(kListCancel, 0) != 0) {
    if (selection == static_cast<std::uint32_t>(count - 1)) {
      kit.word(word::kSelHPrev) = 7;
      kit.enterScreen(kEnterCarouselFromCancel, 0x15, 3, 1);
      textId = kExitItem;
      subMode = kSubModeWait;
    } else {
      kit.word(word::kSelHPrev) = selection;
      timer = 0;
      selection = static_cast<std::uint32_t>(count - 1);
    }
    flag = 1;
    counter = 0;
  }
  return MenuResult{};
}

MenuResult tailRaceModeList(MenuKit& kit) { return stepRaceModeList(kit, static_cast<std::size_t>(findScreenByName("race_mode_list"))); }

}  // namespace kamata::ui::menu
