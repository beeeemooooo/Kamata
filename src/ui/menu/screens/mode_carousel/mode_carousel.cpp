#include "ui/menu/screens/mode_carousel/mode_carousel.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/race_mode_list/race_mode_list.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace u1b = kit::ext::u1b;

namespace {

// ---- Sites (the trace's `ra`, or, marked, the jal address plus 8 from the disassembly) -------------------------------------------------------------------------------------------------------------------------------
// The dispatcher's inline case 0x15 (0x24FF70 to 0x250210).
constexpr Site kHintSet = 0x24FF88;
constexpr Site kFadeIn = 0x24FF98;
constexpr Site kListNav = 0x24FFE0;       // not reached by W1 (disassembly)
constexpr Site kListConfirm = 0x250024;
constexpr Site kEnterRaceModes = 0x250070;
constexpr Site kEnterFactory = 0x250150;   // not reached (disassembly)
constexpr Site kEnterViewer = 0x250178;    // items 2 to 4 share one call (disassembly)
constexpr Site kEnterOptions = 0x250190;   // (disassembly)
constexpr Site kEnterTitleFromBack = 0x2501B0;
constexpr Site kListCancel = 0x2501CC;     // (disassembly)
constexpr Site kEnterTitleFromCancel = 0x250208;

// 0x274BB0: the picture, the title and the three text lines.
constexpr Site kArrowLeft = 0x274E28, kArrowRight = 0x274E48;
constexpr Site kTitleWidth = 0x274E7C, kTitleColour = 0x274E94, kTitleText = 0x274EAC;
constexpr Site kRuleColourA = 0x274EB4, kRuleColourB = 0x274EC0, kRuleLine = 0x274EE4;
constexpr Site kNameWidth = 0x274F08, kNameColour = 0x274F20, kNameText = 0x274F38;
constexpr Site kLineAWidth = 0x274F60, kLineAColour = 0x274F78, kLineAText = 0x274F90;
constexpr Site kLineBWidth = 0x274FB8, kLineBColour = 0x274FD0, kLineBText = 0x274FE8;
constexpr Site kPacketKick = 0x275020;      // the packet the function writes inline: stores, not a call (assumed address)
constexpr Site kPictureSprite = 0x275040;
constexpr Site kPicture = 0x275060;         // 0x274428, not logged: a scene request

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleFormat = 0x32D068;        // "SELECT GAME MODE" is itself the format
constexpr std::uint32_t kQuotedFormat = 0x3340A8;       // "\"%s\""
constexpr std::uint32_t kLabelTable = 0x32CD70;         // 7 entries of 8 bytes (RACE, DESIGN, GARAGE, ...)
constexpr std::uint32_t kLineATable = 0x32CDA8;         // 7 entries of 56 bytes
constexpr std::uint32_t kLineBTable = 0x32CF30;         // 7 entries of 44 bytes
constexpr int kItemCount = 7;
constexpr int kBackItem = 6;
constexpr int kNavDelay = 0x13;                         // the cursor answers after the picture has run 20 ticks
constexpr std::uint32_t kCounterLimit = 0x77;
constexpr std::uint32_t kSubModeFadeIn = 0, kSubModeWait = 1, kSubModeLeaving = 2;
constexpr std::uint32_t kSelectedBack = 0x26;           // the text id of the back item
constexpr std::uint32_t kTextIdBase = 0x20;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// One centred line: the width, the colour, the text (the shared buffer holds the formatted text, so the kit gets a format record).
void centredLine(MenuKit& kit, int font, int y, std::uint32_t textRef, Site widthSite, Site colourSite, Site textSite) {
  const int width = kit.textWidth(widthSite, font, textRef);
  kit.text(textSite, font, 0x140 - width / 2, y, textRef, kit.colour(colourSite, 0xFB));
}

// 0x274BB0.
void drawCarousel(MenuKit& kit) {
  const int selection = asInt(kit.word(word::kSelH));
  arrow(kit, kArrowLeft, 0x56, 0xC2, 0x1C, 2, 0x80000000u);
  arrow(kit, kArrowRight, 0x237, 0xC2, 0x1C, 3, 0x80000000u);
  std::uint32_t& counter = kit.word(word::kCounter);
  counter += counter != kCounterLimit ? 1u : 0u;

  // A format without arguments or "%s" copies the executable's text into the shared buffer, so the text word is the source's (the harness accepts the buffer's address for it).
  centredLine(kit, 1, 0x56, exeText(kTitleFormat), kTitleWidth, kTitleColour, kTitleText);
  const std::uint32_t rule0 = kit.colour(kRuleColourA, 0xF3);
  const std::uint32_t rule1 = kit.colour(kRuleColourB, 0xF3);
  gradientLine(kit, kRuleLine, 0x80, 0x67, 0x200, 0x67, rule0, rule1, 0xFFFFFF);

  const std::uint32_t sel = static_cast<std::uint32_t>(selection);
  using Arg = u1b::FormatArg;
  centredLine(kit, 7, 0x120, u1b::bufferText(kit.context().frame, kQuotedFormat, {Arg::text(exeText(kLabelTable + sel * 8))}), kNameWidth, kNameColour, kNameText);
  centredLine(kit, 5, 0x134, exeText(kLineATable + sel * 56), kLineAWidth, kLineAColour, kLineAText);
  centredLine(kit, 5, 0x142, exeText(kLineBTable + sel * 44), kLineBWidth, kLineBColour, kLineBText);

  kit.directPacket(kPacketKick, 2, {0xE, 1, 0x3F, 0});
  kit.sprite(kPictureSprite, 0x2A, 0, 0x70, 0xFFFFFF, 1, 0x80808080u);
  // 0x220100 (a wait on the GPU, no draw) is not modelled. 0x274428 decodes the picture of this item, frame counter / 2, into the texture buffer: a scene request.
  u1b::pictureRequest(kit, u1b::kScenePicture, kPicture, sel, counter / 2);
  u1b::menuBackdrop(kit);
}

}  // namespace

MenuResult stepModeCarousel(MenuKit& kit, std::size_t row) {
  (void)row;   // the screen keeps no state of its own: its words are the block's
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& selection = kit.word(word::kSelH);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& textId = kit.word(word::kTextId);

  if (subMode == kSubModeFadeIn) {
    hintSet(kit, kHintSet, 1);
    textId = selection + kTextIdBase;
    if (kit.fadeInStep(kFadeIn) == 1) subMode = kSubModeWait;
    counter = 0;
  }
  if (subMode == kSubModeWait && asInt(counter) > kNavDelay && kit.listNav(kListNav, kItemCount, 1, 0, 0)) {
    counter = 0;
    textId = selection + kTextIdBase;
    kit.word(word::kFlag) = 0;
  }
  drawCarousel(kit);

  bool decided = subMode == kSubModeLeaving;
  if (!decided) {
    if (subMode != kSubModeWait) return MenuResult{};
    decided = kit.listConfirm(kListConfirm, 0) != 0;
  }
  if (!decided) {
    if (kit.listCancel(kListCancel, 0) != 0) {
      if (selection == static_cast<std::uint32_t>(kBackItem)) {
        kit.enterScreen(kEnterTitleFromCancel, 4, 2, 1);
        subMode = 0;
        kit.word(word::kPrelude) = kPreludeNone;
      } else {
        kit.word(word::kFlag) = subMode;
        textId = kSelectedBack;
        kit.word(word::kSelHPrev) = selection;
        selection = kBackItem;
        counter = 0;
      }
    }
    return MenuResult{};
  }

  switch (selection) {
    case 0:
      kit.word(word::kSelHPrev) = 0;
      counter = 0;
      kit.enterScreen(kEnterRaceModes, 0x1A, 4, 1);
      textId = 0x28;
      break;
    case 1:
      // The factory takes a copy of the record's class table (0x1E2D1C8, 0x4C bytes) to 0x1E30BE0 first: state outside the block, not modelled (docs/behaviour/menus/mode_carousel.md).
      kit.enterScreen(kEnterFactory, 0x16, -1, 1);
      break;
    case 2:
      kit.enterScreen(kEnterViewer, 0x17, -1, 1);
      break;
    case 3:
      kit.enterScreen(kEnterViewer, 0x18, -1, 1);
      break;
    case 4:
      kit.enterScreen(kEnterViewer, 0x19, -1, 1);
      break;
    case 5:
      kit.enterScreen(kEnterOptions, 5, 2, 1);
      kit.word(word::kReturnFlag) = 1;
      break;
    case 6:
      kit.enterScreen(kEnterTitleFromBack, 4, 2, 1);
      kit.word(word::kPrelude) = kPreludeNone;
      break;
    default:
      break;
  }

  // The dispatcher's tail (`0x250318`): whatever screen is current when the case ends and is 0x1A is stepped in the same tick.
  if (kit.word(word::kScreen) == kRaceModeListScreen) return tailRaceModeList(kit);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
