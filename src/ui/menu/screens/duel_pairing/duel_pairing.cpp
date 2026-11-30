#include "ui/menu/screens/duel_pairing/duel_pairing.h"

#include <algorithm>
#include <array>

#include "ui/menu/kit/ext/course_pictures.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;
namespace u1b = kit::ext::u1b;

namespace {

// ---- Sites (the jal's address plus 8, from the disassembly: not proved by a walk) --------------------------------------------------------------------------------------------------------------------------------------
// 0x27FEC8, the choice.
constexpr Site kFadeIn = 0x27FF64, kHintTwo = 0x27FFA4, kHintOne = 0x27FFB4, kLayoutEntry = 0x27FFC0, kListNav = 0x280014, kListConfirm = 0x280070, kFadeOutChoose = 0x280080;
constexpr Site kListCancel = 0x280154, kFadeOutBack = 0x280164, kLayoutBack = 0x28018C, kEnterMode = 0x28019C, kEnterStatus = 0x2801B4;
// 0x2801E0, the drawing.
constexpr Site kRuleColourA = 0x280368, kRuleColourB = 0x280374, kRuleTop = 0x280398, kRuleColourC = 0x2803A0, kRuleColourD = 0x2803AC, kRuleBottom = 0x2803D0, kLettersFixed = 0x28040C;
constexpr Site kNameASave = 0x280464, kNameAGauge = 0x28047C, kNameAFade = 0x28049C, kNameALetters = 0x2804BC, kNameARestore = 0x2804C8;
constexpr Site kNameBSave = 0x280520, kNameBGauge = 0x280540, kNameBFade = 0x280558, kNameBLetters = 0x280578, kNameBRestore = 0x280584;
constexpr Site kTitleColour = 0x28058C, kTitleText = 0x2805A4, kItemFormat = 0x280600, kItemWidth = 0x28060C, kItemColour = 0x280628, kItemText = 0x280640, kMarkColour = 0x280670, kMarkSprite = 0x280690;
constexpr Site kBarColour = 0x2806E0, kBarSprite = 0x280700, kSelSave = 0x28070C, kSelGaugeA = 0x28071C, kSelFade = 0x28073C, kSelWidth = 0x28075C, kSelGaugeB = 0x280774, kSelColourA = 0x28079C;
constexpr Site kSelSpriteWidth = 0x2807B4, kSelColourB = 0x2807C8, kSelSpriteEnd = 0x2807E8, kSelRestore = 0x2807F4, kCourseHeadColour = 0x2807FC, kCourseHeadText = 0x280814;
constexpr Site kCourseFormat = 0x280854, kCourseColour = 0x28085C, kCourseText = 0x280874, kTimeFormat = 0x280884, kTimeColour = 0x28088C, kTimeText = 0x2808A4;

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kRivalFlags = 0x1E2D1B8, kRivalCount = 0x1E2D1BD, kPrefixIntro = 0x1E2D144, kPrefixClass = 0x1E2D14A, kPrefixMode = 0x1E2D14C;
constexpr std::uint32_t kNames = 0x32E100, kNameStride = 0x10;       // the five rivals' names (a table copied to the stack)
constexpr std::uint32_t kTitle = 0x32E150, kCourseHead = 0x32E160, kCourseFormat1 = 0x32E170, kTimeFormat1 = 0x32E180, kNameFormat = 0x334168, kFixedLetters = 0x334160;
constexpr std::uint32_t kCourseByRival = 0x305530, kCourseNames = 0x305268, kCourseNameStride = 0x24;   // (course, time of day) per rival, 8 bytes; the course names
constexpr std::uint32_t kScaleNameA = 0x3337EC, kScaleNameARoyal = 0x3337F0, kScaleFixed = 0x3337F4, kScaleNameBRoyal = 0x3337F8, kScaleNameB = 0x3337FC;
constexpr int kRivals = 5, kRoyal = 4, kFadeSteps = 0x12, kReadyCounter = 0x11;
constexpr std::uint32_t kSubFadeIn = 0, kSubChoose = 1, kSubConfirm = 2, kSubCancel = 3;
constexpr int kOpponentHint = 2, kRoyalHint = 0xC;
constexpr std::size_t kSelB = word::kSelVPrev;   // the page keeps the second picture's rival in the word the list calls the previous selection (0x1E30838)

struct PairingPool {
  DuelChoice choice;
};

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

// The rivals the record has made available: the indices whose flag is 2 or 3, in order (zero for the unused places).
std::array<int, 6> availableRivals(MenuKit& kit) {
  std::array<int, 6> available{};
  int n = 0;
  for (int i = 0; i < kRivals; ++i)
    if (runner::slotByte(kit, kRivalFlags + static_cast<std::uint32_t>(i)) > 1) available[static_cast<std::size_t>(n++)] = i;
  return available;
}

std::uint32_t nameText(int rival) { return stackCopyOfExeText(kNames + static_cast<std::uint32_t>(rival) * kNameStride); }

void resetSelections(MenuKit& kit) {   // 0x24D368
  kit.word(word::kSelVPrev) = 0;
  kit.word(word::kSelH) = 0;
  kit.word(word::kSelV) = 0;
  kit.word(word::kSelHPrev) = 0;
}

// ---- 0x27FEC8: the choice ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void choose(MenuKit& kit, PairingPool& pool) {
  const std::array<int, 6> available = availableRivals(kit);
  const int count = static_cast<int>(runner::slotByte(kit, kRivalCount));
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& selection = kit.word(word::kSelV);
  if (subMode == kSubFadeIn) {
    counter = kFadeSteps;
    const int faded = kit.fadeInStep(kFadeIn);
    if (faded == 1) {
      subMode = kSubChoose;
    } else if (faded == 2) {
      if (count == 1) hintSet(kit, kHintTwo, kRoyalHint);
      else hintSet(kit, kHintOne, kOpponentHint);
      kit.layoutBlock(kLayoutEntry, kit.state().outside[outside_word::kLayoutDuel]);
      selection = 0;
      kit.word(word::kTextId) = asWord(available[0] + 2);
      kit.word(word::kSelVPrev) = 0;
    }
  }
  if (subMode == kSubChoose) {
    if (asInt(counter) > kReadyCounter && kit.listNav(kListNav, count, 0, 0, 0)) counter = 0;
    kit.word(word::kTextId) = asWord(available[std::min<std::size_t>(selection, 5)] + 2);
  }
  if (subMode == kSubConfirm || (asInt(counter) > kReadyCounter && subMode == kSubChoose && kit.listConfirm(kListConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutChoose)) {
      subMode = kSubConfirm;
    } else {
      const int rival = available[std::min<std::size_t>(selection, 5)];
      pool.choice.opponent = asWord(rival);
      runner::setPrefixHalf(kit, kPrefixClass, asWord(rival));
      pool.choice.course = kit.exeWord(kCourseByRival + static_cast<std::uint32_t>(rival) * 8u);
      pool.choice.timeOfDay = kit.exeWord(kCourseByRival + 4u + static_cast<std::uint32_t>(rival) * 8u);
      runner::setPrefixHalf(kit, kPrefixMode, 1);
      pool.choice.reverse = 0;
      std::uint32_t next = kit.word(word::kState) + 1;
      if (selection == kRoyal) {
        runner::setPrefixHalf(kit, kPrefixMode, 2);
        next = kit.word(word::kState) + 2;
      }
      kit.word(word::kState) = next;
      kit.word(word::kFlag) = 0;
      subMode = kSubFadeIn;
      resetSelections(kit);
      selection = 1;
    }
  }
  if (subMode == kSubCancel || (asInt(counter) > kReadyCounter && subMode == kSubChoose && kit.listCancel(kListCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutBack)) {
      subMode = kSubCancel;
    } else if (runner::prefixWord(kit, kPrefixIntro) == 0) {
      kit.word(word::kState) = 0;
      subMode = kSubFadeIn;
      kit.layoutBlock(kLayoutBack, kit.state().outside[outside_word::kLayoutPage]);
      kit.enterScreen(kEnterMode, 0x1A, 4, 1);
      kit.word(word::kSelH) = 1;
    } else {
      kit.enterScreen(kEnterStatus, 0x14, 3, 1);
      kit.word(word::kPrelude) = kPreludeHelpStrip;
    }
  }
}

// ---- 0x2801E0: the drawing --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void draw(MenuKit& kit) {
  const std::array<int, 6> available = availableRivals(kit);
  const int count = static_cast<int>(runner::slotByte(kit, kRivalCount));
  const int selA = asInt(kit.word(word::kSelV));
  const int selB = asInt(kit.word(kSelB));
  const int rivalA = available[static_cast<std::size_t>(std::min(selA, 5))];
  const int rivalB = available[static_cast<std::size_t>(std::min(selB, 5))];
  std::uint32_t& counter = kit.word(word::kCounter);
  ++counter;
  const int step = asInt(counter);

  std::uint32_t a = kit.colour(kRuleColourA, 0xF3);
  std::uint32_t b = kit.colour(kRuleColourB, 0xF3);
  gradientLine(kit, kRuleTop, 200, 0x62, 600, 0x62, a, b, 0xFFFFFF);
  a = kit.colour(kRuleColourC, 0xF3);
  b = kit.colour(kRuleColourD, 0xF3);
  gradientLine(kit, kRuleBottom, 200, 0x88, 600, 0x88, a, b, 0xFFFFFF);

  // The two names in 3D letters. A player's place and size depend on whether the entry is the fifth (the royal), whose name is wider.
  float x, y, scale;
  if (selA != kRoyal) {
    letters3d(kit, kLettersFixed, exeText(kFixedLetters), 0xB300, 242.0f, 131.0f, kit.exeReal(kScaleNameA));
    x = 314.0f;
    y = 131.0f;
    scale = kit.exeReal(kScaleFixed);
  } else {
    x = 217.0f;
    y = 129.0f;
    scale = kit.exeReal(kScaleNameARoyal);
  }
  kit.colourSave(kNameASave, 0, 0xF3);
  kit.colourFade(kNameAFade, 0xF3, static_cast<int>(127.0f - kit.gauge(kNameAGauge, step, kFadeSteps, 0x7F)));
  letters3d(kit, kNameALetters, nameText(rivalA), 0xB300, x, y, scale);
  kit.colourRestore(kNameARestore, 0, 0xF3);
  if (selB == kRoyal) {
    x = 217.0f;
    y = 129.0f;
    scale = kit.exeReal(kScaleNameBRoyal);
  } else {
    x = 314.0f;
    y = 131.0f;
    scale = kit.exeReal(kScaleNameB);
  }
  kit.colourSave(kNameBSave, 0, 0xF3);
  kit.colourFade(kNameBFade, 0xF3, static_cast<int>(kit.gauge(kNameBGauge, step, kFadeSteps, 0x7F)));
  letters3d(kit, kNameBLetters, nameText(rivalB), 0xB300, x, y, scale);
  kit.colourRestore(kNameBRestore, 0, 0xF3);

  std::uint32_t colour = kit.colour(kTitleColour, 0xFB);
  kit.text(kTitleText, 0, 0xE, 0x46, exeText(kTitle), colour);
  if (count != 0) {
    int y2 = 0x8A;
    for (int i = 0; i < count; ++i, y2 += 0x1C) {
      const int rival = available[static_cast<std::size_t>(std::min(i, 5))];
      if (runner::slotByte(kit, kRivalFlags + static_cast<std::uint32_t>(rival)) < 2) continue;
      const std::uint32_t label = u1b::bufferText(kit.context().frame, kNameFormat, {u1b::FormatArg::text(nameText(rival))});
      const int width = kit.textWidth(kItemWidth, 6, label);
      colour = kit.colour(kItemColour, i == selA ? 0xF8 : 0xFB);
      kit.text(kItemText, 6, 0x2B, y2, label, colour);
      if (selA == i && runner::slotByte(kit, kRivalFlags + static_cast<std::uint32_t>(rival)) == 3) {
        colour = kit.colour(kMarkColour, 0xFB);
        kit.sprite(kMarkSprite, 0x45, width + 0x39, y2 - 4, 0xFFFFFF, 1, colour);
      }
    }
  }
  const int barY = selA * 0x1C;
  colour = kit.colour(kBarColour, 0xFB);
  kit.sprite(kBarSprite, 0x5F, 0xC, barY + 0x88, 0xFFFFFF, 1, colour);
  kit.colourSave(kSelSave, 0, 0xFB);
  kit.colourFade(kSelFade, 0xFB, static_cast<int>(127.0f - kit.gauge(kSelGaugeA, step, kFadeSteps, 0x7F)));
  const int nameWidth = kit.textWidth(kSelWidth, 6, nameText(rivalA));
  const int grow = static_cast<int>(kit.gauge(kSelGaugeB, step, kFadeSteps, nameWidth / 2));
  colour = kit.colour(kSelColourA, 0xFB);
  kit.spriteWidth(kSelSpriteWidth, 0x52, 0x20, barY + 0x86, grow * 2 + 0xC, colour);
  colour = kit.colour(kSelColourB, 0xFB);
  kit.sprite(kSelSpriteEnd, 0x56, grow * 2 + 0x2C, barY + 0x86, 0xFFFFFF, 1, colour);
  kit.colourRestore(kSelRestore, 0, 0xFB);

  colour = kit.colour(kCourseHeadColour, 0xF8);
  kit.text(kCourseHeadText, 6, 0xCA, 0xA4, exeText(kCourseHead), colour);
  const std::uint32_t courseA = kit.exeWord(kCourseByRival + static_cast<std::uint32_t>(rivalA) * 8u);
  const std::uint32_t courseB = kit.exeWord(kCourseByRival + static_cast<std::uint32_t>(rivalB) * 8u);
  std::uint32_t text = u1b::bufferText(kit.context().frame, kCourseFormat1, {u1b::FormatArg::text(exeText(kCourseNames + courseA * kCourseNameStride))});
  colour = kit.colour(kCourseColour, 0xFB);
  kit.text(kCourseText, 6, 0x12A, 0xBE, text, colour);
  text = u1b::bufferText(kit.context().frame, kTimeFormat1);
  colour = kit.colour(kTimeColour, 0xFB);
  kit.text(kTimeText, 6, 0x144, 0xD0, text, colour);
  kit::ext::coursePictures(kit, asInt(courseA), asInt(courseB), asInt(courseA), asInt(courseB), 0);
}

}  // namespace

DuelChoice duelChoice(const MenuState& state, std::size_t row) { return readPool<PairingPool>(state, row).choice; }

MenuResult stepDuelPairing(MenuKit& kit, std::size_t row) {
  PairingPool pool = readPool<PairingPool>(kit.state(), row);
  choose(kit, pool);
  writePool(kit.state(), row, pool);
  draw(kit);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
