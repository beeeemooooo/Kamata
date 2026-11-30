#include "ui/menu/screens/trial99_champion/trial99_champion.h"

#include <array>
#include <string>

#include "ui/menu/kit/ext/course_pictures.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;
namespace race = kit::ext::race;
namespace u1b = kit::ext::u1b;

namespace {

// ---- Sites (the jal's address plus 8, from the disassembly: not proved by a walk) -----------------------------------------------------------------------------------------------------------------------------------
// 0x281550, the control.
constexpr Site kHint = 0x281580, kFadeIn = 0x281590, kListNav = 0x2815D8, kListConfirm = 0x281614, kFadeOutConfirm = 0x281624, kListCancel = 0x281684, kFadeOutCancel = 0x281694, kLayoutBack = 0x2816AC, kEnterMode = 0x2816BC;
// 0x2816F0, the drawing.
constexpr Site kRuleColourA = 0x281760, kRuleColourB = 0x28176C, kRuleTop = 0x281790, kRuleColourC = 0x281798, kRuleColourD = 0x2817A4, kRuleBottom = 0x2817C8, kPicGauge = 0x2817D8, kPicHelper = 0x281808, kPicSend = 0x281828;
constexpr Site kTitleWidth = 0x281850, kTitleColour = 0x28186C, kTitleText = 0x281884, kBarColour = 0x28188C, kBarSprite = 0x2818AC, kBarSave = 0x2818B8, kBarGaugeA = 0x2818C8, kBarFade = 0x2818E0, kBarWidth = 0x2818EC;
constexpr Site kBarGaugeB = 0x281904, kBarColourA = 0x281928, kBarSpriteWidth = 0x281944, kBarColourB = 0x28194C, kBarSpriteEnd = 0x28196C, kBarRestore = 0x281978, kSaveHot = 0x281984, kSaveCold = 0x281990;
constexpr Site kFadeA0 = 0x2819A8, kFadeA1 = 0x2819C0, kFadeA2 = 0x2819D0, kFadeA3 = 0x2819E8, kFadeB0 = 0x2819FC, kFadeB1 = 0x281A14, kFadeB2 = 0x281A24, kFadeB3 = 0x281A3C;
constexpr Site kHeadColour = 0x281A50, kHeadText = 0x281A70, kChampionWidth = 0x281A98, kChampionColour = 0x281AB4, kChampionText = 0x281ACC, kLapsColour = 0x281AE4, kLapsText = 0x281AFC;
constexpr Site kTimeColour = 0x281B5C, kTimeText = 0x281B74, kSpeedColour = 0x281BB8, kSpeedText = 0x281BD0, kRestoreHot = 0x281BDC, kRestoreCold = 0x281BE8;
constexpr Site kFadeC0 = 0x281C0C, kFadeC1 = 0x281C24, kFadeC2 = 0x281C34, kFadeC3 = 0x281C4C, kFadeD0 = 0x281C60, kFadeD1 = 0x281C78, kFadeD2 = 0x281C88, kFadeD3 = 0x281CA0;
constexpr Site kRankHeadColour = 0x281CB4, kRankHeadText = 0x281CD4, kRankNumColour = 0x281D14, kRankNumText = 0x281D2C, kRankNameWidth = 0x281D4C, kRankNameColour = 0x281D68, kRankNameText = 0x281D80;
constexpr Site kRankLapsColour = 0x281DA8, kRankLapsText = 0x281DC0, kRankTimeColour = 0x281E20, kRankTimeText = 0x281E38, kRankSpeedColour = 0x281E7C, kRankSpeedText = 0x281E94, kRankRestoreHot = 0x281EAC, kRankRestoreCold = 0x281EBC;
constexpr Site kBoxColourA = 0x281ED4, kBoxSpriteA = 0x281EFC, kBoxColourB = 0x281F08, kBoxSpriteB = 0x281F28, kBoxColourC = 0x281F30, kBoxColourD = 0x281F3C, kBoxLine = 0x281F60, kFootColour = 0x281F78, kFootText = 0x281F94;

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitle = 0x32E298, kHeadChampion = 0x32E2A8, kHeadRanks = 0x32E2E0, kNumFormat = 0x334170, kTimeFormat = 0x32E2C0, kSpeedFormat = 0x334178, kRankFormat = 0x334180, kRankSpeedFormat = 0x32E2F0, kFootString = 0x334188;
constexpr std::uint32_t kCourseLength = 0x30527E;   // the first course's length (a halfword): the average speed's factor
constexpr std::uint32_t kModeUnlockSecond = 0x1E2D1A1;
constexpr int kFadeSteps = 0x12, kRanks = 5;
constexpr std::uint32_t kSubFadeIn = 0, kSubChoose = 1, kSubConfirm = 2, kSubCancel = 3;

struct ChampionPool {
  std::uint32_t reverse = 0;     // 0x1DBFCF0
  std::uint32_t course = 0;      // 0x1DBFCF8
  std::uint32_t timeOfDay = 0;   // 0x1DBFCFC
};

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

std::string nameOf(const career::NameBytes& bytes) {
  std::string name;
  for (const std::uint8_t b : bytes) {
    if (b == 0) break;
    name.push_back(static_cast<char>(b));
  }
  return name;
}

// `(laps * length * 0x2A9) / time`: the game's 32-bit arithmetic; a zero time traps in the original (it is left as 0 here).
int averageSpeed(std::uint32_t laps, std::uint32_t length, std::uint32_t time) {
  if (time == 0) return 0;
  return static_cast<int>(static_cast<std::int32_t>(laps * length * 0x2A9u) / static_cast<std::int32_t>(time));
}

std::uint32_t timeText(MenuKit& kit, std::uint32_t milliseconds) {
  const int seconds = static_cast<std::int32_t>(milliseconds) / 1000;
  return u1b::bufferText(kit.context().frame, kTimeFormat,
                         {u1b::FormatArg::number(seconds / 0xE10), u1b::FormatArg::number((seconds / 0x3C) % 0x3C), u1b::FormatArg::number(seconds % 0x3C), u1b::FormatArg::number(static_cast<std::int32_t>(milliseconds) % 1000)});
}

// The two fades at the head of a block: `lit` fades its colours in by the counter `0x1E30820`, the other fades them out.
// The game has two code paths: the lit block's calls (gauge, fade, gauge, fade) are at `litSites`, the dim block's at `dimSites` (the first walk of the 99 Trial runner found the dim path's sites are its own).
void blockFades(MenuKit& kit, bool lit, const std::array<Site, 4>& litSites, const std::array<Site, 4>& dimSites) {
  const int timer = asInt(kit.word(word::kTimer20));
  if (lit) {
    kit.colourFade(litSites[1], 0xF8, static_cast<int>(127.0f - kit.gauge(litSites[0], timer, kFadeSteps, 0x7F)));
    kit.colourFade(litSites[3], 0xFB, static_cast<int>(127.0f - kit.gauge(litSites[2], timer, kFadeSteps, 0x7F)));
  } else {
    kit.colourFade(dimSites[1], 0xF8, static_cast<int>(kit.gauge(dimSites[0], timer, kFadeSteps, 0x7F)));
    kit.colourFade(dimSites[3], 0xFB, static_cast<int>(kit.gauge(dimSites[2], timer, kFadeSteps, 0x7F)));
  }
}

// ---- 0x281550: the control --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void control(MenuKit& kit, ChampionPool& pool) {
  std::uint32_t& subMode = kit.word(word::kSubMode);
  if (subMode == kSubFadeIn) {
    hintSet(kit, kHint, 0xC);
    kit.word(word::kTimer20) = kFadeSteps;
    kit.word(word::kCounter) = kFadeSteps;
    if (kit.fadeInStep(kFadeIn) == 1) subMode = kSubChoose;
    kit.word(word::kTextId) = 1;
  }
  if (subMode == kSubChoose && asInt(kit.word(word::kTimer20)) > 0x11 && kit.listNav(kListNav, 2, 1, 0, 10)) {
    kit.word(word::kTimer20) = 0;
    kit.word(word::kTextId) = kit.word(word::kSelH) + 1;
  }
  if (subMode == kSubConfirm || (subMode == kSubChoose && kit.listConfirm(kListConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutConfirm)) {
      subMode = kSubConfirm;
    } else {
      subMode = kSubFadeIn;
      pool.reverse = 0;
      ++kit.word(word::kState);
      pool.course = 0;
      pool.timeOfDay = 0;
      kit.word(word::kFlag) = 0;
      kit.word(word::kSelVPrev) = 0;   // 0x24D368
      kit.word(word::kSelH) = 0;
      kit.word(word::kSelV) = 0;
      kit.word(word::kSelHPrev) = 0;
    }
  }
  if (subMode == kSubCancel || (subMode == kSubChoose && kit.listCancel(kListCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutCancel)) {
      subMode = kSubCancel;
    } else {
      kit.word(word::kState) = 0;
      subMode = kSubFadeIn;
      kit.layoutBlock(kLayoutBack, kit.state().outside[outside_word::kLayoutPage]);
      kit.enterScreen(kEnterMode, 0x1A, 4, 1);
      kit.word(word::kSelH) = runner::slotByte(kit, kModeUnlockSecond) == 0 ? 3u : 4u;
    }
  }
}

// ---- 0x2816F0: the drawing --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void draw(MenuKit& kit) {
  const career::Record& record = kit.record();
  std::uint32_t& counter = kit.word(word::kCounter);
  ++counter;
  ++kit.word(word::kTimer20);
  const int step = asInt(counter);
  std::uint32_t a = kit.colour(kRuleColourA, 0xF3);
  std::uint32_t b = kit.colour(kRuleColourB, 0xF3);
  gradientLine(kit, kRuleTop, 200, 0x62, 600, 0x62, a, b, 0xFFFFFF);
  a = kit.colour(kRuleColourC, 0xF3);
  b = kit.colour(kRuleColourD, 0xF3);
  gradientLine(kit, kRuleBottom, 200, 0x88, 600, 0x88, a, b, 0xFFFFFF);
  runner::spriteFaded(kit, kPicHelper, 0x2F, 0xD0, 0x6B, 0xFFFFFF, 1, 0xFB, static_cast<int>(127.0f - kit.gauge(kPicGauge, step, kFadeSteps, 0x7F)));
  race::send(kit, kPicSend, 0x1E30798);
  std::uint32_t text = u1b::bufferText(kit.context().frame, kTitle);
  int width = kit.textWidth(kTitleWidth, 6, text);
  std::uint32_t colour = kit.colour(kTitleColour, 0xF8);
  kit.text(kTitleText, 6, 0x66 - width / 2, 0x90, text, colour);
  colour = kit.colour(kBarColour, 0xFB);
  kit.sprite(kBarSprite, 0x5F, 8, 0x90, 0xFFFFFF, 1, colour);
  kit.colourSave(kBarSave, 0, 0xFB);
  kit.colourFade(kBarFade, 0xFB, static_cast<int>(127.0f - kit.gauge(kBarGaugeA, step, kFadeSteps, 0x7F)));
  width = kit.textWidth(kBarWidth, 6, exeText(kTitle));
  const int grow = static_cast<int>(kit.gauge(kBarGaugeB, step, kFadeSteps, width / 2));
  colour = kit.colour(kBarColourA, 0xFB);
  kit.spriteWidth(kBarSpriteWidth, 0x52, 0x5A - grow, 0x8C, grow * 2 + 0xC, colour);
  colour = kit.colour(kBarColourB, 0xFB);
  kit.sprite(kBarSpriteEnd, 0x56, grow + 0x66, 0x8C, 0xFFFFFF, 1, colour);
  kit.colourRestore(kBarRestore, 0, 0xFB);

  // The champion's line (the first rank), faded in when the page's selection is 0.
  kit.colourSave(kSaveHot, 1, 0xF8);
  kit.colourSave(kSaveCold, 2, 0xFB);
  blockFades(kit, kit.word(word::kSelH) == 0, {kFadeA0, kFadeA1, kFadeA2, kFadeA3}, {kFadeB0, kFadeB1, kFadeB2, kFadeB3});
  colour = kit.colour(kHeadColour, 0xF8);
  kit.text(kHeadText, 6, 0xCA, 0xA4, exeText(kHeadChampion), colour);
  const career::NamedValue& first = record.trial_rank[0];
  const career::TimeAndDistance& firstExt = record.trial_rank_ext[0];
  text = runtimeText(kit.context().frame, nameOf(first.name));
  width = kit.textWidth(kChampionWidth, 0x12, text);
  colour = kit.colour(kChampionColour, 0xFB);
  kit.text(kChampionText, 6, 0x118 - width / 2, 0xD8, text, colour);
  text = u1b::bufferText(kit.context().frame, kNumFormat, {u1b::FormatArg::number(static_cast<std::int32_t>(first.value))});
  colour = kit.colour(kLapsColour, 0xFB);
  kit.text(kLapsText, 6, 0x168, 0xD8, text, colour);
  text = timeText(kit, firstExt.time);
  colour = kit.colour(kTimeColour, 0xFB);
  kit.text(kTimeText, 6, 0x1A6, 0xD8, text, colour);
  text = u1b::bufferText(kit.context().frame, kSpeedFormat, {u1b::FormatArg::number(averageSpeed(first.value, kit.exeHalf(kCourseLength), firstExt.time))});
  colour = kit.colour(kSpeedColour, 0xFB);
  kit.text(kSpeedText, 6, 0x228, 0xD8, text, colour);
  kit.colourRestore(kRestoreHot, 1, 0xF8);
  kit.colourRestore(kRestoreCold, 2, 0xFB);

  // The five ranks, faded in when the selection is 1.
  blockFades(kit, kit.word(word::kSelH) == 1, {kFadeC0, kFadeC1, kFadeC2, kFadeC3}, {kFadeD0, kFadeD1, kFadeD2, kFadeD3});
  colour = kit.colour(kRankHeadColour, 0xF8);
  kit.text(kRankHeadText, 6, 0xCA, 0xA4, exeText(kHeadRanks), colour);
  for (int i = 0; i < kRanks; ++i) {
    const career::NamedValue& rank = record.trial_rank[static_cast<std::size_t>(i)];
    const career::TimeAndDistance& ext = record.trial_rank_ext[static_cast<std::size_t>(i)];
    const int y = i * 0x12 + 0xB6;
    text = u1b::bufferText(kit.context().frame, kRankFormat, {u1b::FormatArg::number(i + 1)});
    colour = kit.colour(kRankNumColour, 0xFB);
    kit.text(kRankNumText, 6, 0xB6, y, text, colour);
    text = runtimeText(kit.context().frame, nameOf(rank.name));
    width = kit.textWidth(kRankNameWidth, 0x12, text);
    colour = kit.colour(kRankNameColour, 0xFB);
    kit.text(kRankNameText, 6, 0x118 - width / 2, y, text, colour);
    text = u1b::bufferText(kit.context().frame, kNumFormat, {u1b::FormatArg::number(static_cast<std::int32_t>(rank.value))});
    colour = kit.colour(kRankLapsColour, 0xFB);
    kit.text(kRankLapsText, 6, 0x168, y, text, colour);
    text = timeText(kit, ext.time);
    colour = kit.colour(kRankTimeColour, 0xFB);
    kit.text(kRankTimeText, 6, 0x1A6, y, text, colour);
    text = u1b::bufferText(kit.context().frame, kRankSpeedFormat, {u1b::FormatArg::number(ext.time == 0 ? 0 : static_cast<std::int32_t>(ext.distance * 0x2A9u) / static_cast<std::int32_t>(ext.time))});
    colour = kit.colour(kRankSpeedColour, 0xFB);
    kit.text(kRankSpeedText, 6, 0x21F, y, text, colour);
  }
  kit.colourRestore(kRankRestoreHot, 1, 0xF8);
  kit.colourRestore(kRankRestoreCold, 2, 0xFB);
  // The two tabs' frames and rules.
  int ruleY = 0x120, spriteX = 0x10D;
  for (int tab = 0; tab < 2; ++tab) {
    colour = kit.colour(kBoxColourA, 0xFB);
    kit.sprite(kBoxSpriteA, tab + 0x3A, spriteX, 0x126, 0xFFFFFF, 1, colour);
    colour = kit.colour(kBoxColourB, 0xFB);
    kit.sprite(kBoxSpriteB, 0x39, spriteX - 7, 0x120, 0xFFFFFF, 1, colour);
    a = kit.colour(kBoxColourC, 0xF3);
    b = kit.colour(kBoxColourD, 0xF3);
    gradientLine(kit, kBoxLine, 0x113, ruleY, 0x218, ruleY, a, b, 0xFFFFFF);
    spriteX += 0x105;
    ruleY += 0x16;
  }
  colour = kit.colour(kFootColour, 0xFB);
  kit.text(kFootText, 5, 0x17C, 0x126, exeText(kFootString), colour);
  kit::ext::coursePictures(kit, 0, -1, 0, -1, 0);
}

}  // namespace

MenuResult stepTrial99Champion(MenuKit& kit, std::size_t row) {
  ChampionPool pool = readPool<ChampionPool>(kit.state(), row);
  control(kit, pool);
  writePool(kit.state(), row, pool);
  draw(kit);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
