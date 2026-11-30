#include "ui/menu/screens/rankings/rankings.h"

#include <array>
#include <cstring>
#include <string>

#include "career/codec.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;
namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;

namespace {

// ---- Sites (the jal's address plus 8, from the disassembly: not proved by a walk) -----------------------------------------------------------------------------------------------------------------------------------
constexpr Site kTabColourA = 0x2782F4, kTabSpriteA = 0x27831C, kTabColourB = 0x278328, kTabSpriteB = 0x278348, kTabColourC = 0x278350, kTabColourD = 0x27835C, kTabLine = 0x278380, kFootColour = 0x278398, kFootText = 0x2783C4;

// A page's saves and fades: the saves of the entries, then a (gauge, fade) pair for each.
struct PageFades {
  Site saveHot[4];
  Site pairHot[4][2];
  Site saveCold[4];
  Site pairCold[4][2];
};
constexpr PageFades kPage0 = {{0x278428, 0x278434, 0x278440, 0x27844C}, {{0x27845C, 0x278474}, {0x278484, 0x27849C}, {0x2784AC, 0x2784C4}, {0x2784D4, 0x2784EC}},
                              {0x27850C, 0x278518, 0x278524, 0x278530}, {{0x278540, 0x278558}, {0x278568, 0x278580}, {0x278590, 0x2785A8}, {0x2785B8, 0x2785D0}}};
constexpr PageFades kPage1 = {{0x278A5C, 0x278A68, 0x278A74, 0}, {{0x278A84, 0x278A9C}, {0x278AAC, 0x278AC4}, {0x278AD4, 0x278AEC}, {0, 0}},
                              {0x278B0C, 0x278B18, 0x278B24, 0}, {{0x278B34, 0x278B4C}, {0x278B5C, 0x278B74}, {0x278B84, 0x278B9C}, {0, 0}}};
constexpr PageFades kPage2 = {{0x278E5C, 0x278E68, 0, 0}, {{0x278E78, 0x278E90}, {0x278EA0, 0x278EB8}, {0, 0}, {0, 0}},
                              {0x278ED8, 0x278EE4, 0, 0}, {{0x278EF4, 0x278F0C}, {0x278F1C, 0x278F34}, {0, 0}, {0, 0}}};
constexpr PageFades kPage3 = {{0x2791AC, 0x2791B8, 0, 0}, {{0x2791C8, 0x2791E0}, {0x2791F0, 0x279208}, {0, 0}, {0, 0}},
                              {0x279228, 0x279234, 0, 0}, {{0x279244, 0x27925C}, {0x27926C, 0x279284}, {0, 0}, {0, 0}}};
constexpr Site kRestoreHot = 0x278A34, kRestoreShared[3] = {0x278E1C, 0x278E28, 0x278E34}, kRestorePage2[2] = {0x27917C, 0x279188}, kRestorePage3[2] = {0x279674, 0x279680};

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kCourseFlags = 0x1E2D1A8, kRivals = 0x1E2D1C0, kSlotBase = 0x1E2D160;
constexpr std::uint32_t kClassBase = 0x2AC, kClassStride = 0x96C, kTableA = 4, kTableB = 4 + 0x460, kSectors = 4 + 0x8C0, kRowStride = 0x50;
constexpr std::uint32_t kLengthTable = 0x30527E, kSectorLengths = 0x305280, kCourseStride = 0x24;
constexpr std::uint32_t kLengthFormat = 0x32D970, kHeadLength = 0x32D990, kHeadTotal = 0x32D9A0, kHeadLap = 0x32D9C0, kSpeedFormat = 0x32D9B0, kPageTwoHead = 0x32D9D0, kPageThreeHead = 0x32D9E8, kPageFourHead = 0x32DA00;
constexpr std::uint32_t kRankFormat = 0x3340D0, kBlankFormat = 0x3340D8, kSectorFormat = 0x32DA20, kTimeFormat = 0x32D920, kMoreText = 0x3340C8;
constexpr std::uint32_t kScale[6] = {0x333724, 0x333728, 0x33372C, 0x333730, 0x333734, 0x333738};   // the speed constants (gp-relative floats)
constexpr std::size_t kToggleWord = blockIndex(0x1E30864);

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t u32(const std::array<std::uint8_t, career::kSlotSize>& slot, std::size_t at) {
  return static_cast<std::uint32_t>(slot[at]) | static_cast<std::uint32_t>(slot[at + 1]) << 8 | static_cast<std::uint32_t>(slot[at + 2]) << 16 | static_cast<std::uint32_t>(slot[at + 3]) << 24;
}
std::string nameAt(const std::array<std::uint8_t, career::kSlotSize>& slot, std::size_t at) {
  std::string name;
  for (std::size_t i = 0; i < 12 && slot[at + i] != 0; ++i) name.push_back(static_cast<char>(slot[at + i]));
  return name;
}

std::uint32_t timeText(MenuKit& kit, Site site, std::int32_t milliseconds) {
  timeFormat(kit, site, milliseconds);
  const std::int32_t whole = milliseconds / 1000, rest = milliseconds % 1000;
  return u1b::bufferText(kit.context().frame, kTimeFormat, {Arg::number(whole / 60), Arg::number(whole % 60), Arg::number(rest)});
}

// The average speed text: the course's length times the page's constant, over the time, over 5280 (single precision, printed as a double); a time of 0 gives an infinity as in the game.
std::uint32_t speedText(MenuKit& kit, std::int32_t length, int scale, std::int32_t time) {
  const float speed = static_cast<float>(length) * kit.exeReal(kScale[scale]) / static_cast<float>(time) / 5280.0f;
  return u1b::bufferText(kit.context().frame, kSpeedFormat, {Arg::real(speed)});
}

struct Page {
  MenuKit& kit;
  const std::array<std::uint8_t, career::kSlotSize>& slot;
  std::size_t classBase;
  int course;   // the page's course index (0 to 13)
  std::int32_t length;
  bool hasRival;   // a rival of the mode's pair races on this course
};

std::size_t entry(const Page& p, std::uint32_t table, int rank) { return p.classBase + table + static_cast<std::size_t>(p.course) * kRowStride + static_cast<std::size_t>(rank) * 16u; }

// The saves and fades at the head of a page: the page's own entries are faded by the counter `0x1E30820`.
void fades(MenuKit& kit, const PageFades& sites, const int* ids, int count, bool lit) {
  const int timer = asInt(kit.word(word::kTimer20));
  const Site* saves = lit ? sites.saveHot : sites.saveCold;
  for (int i = 0; i < count; ++i) kit.colourSave(saves[i], count == 4 ? i : i + 1, ids[i]);
  for (int i = 0; i < count; ++i) {
    const Site* pair = lit ? sites.pairHot[i] : sites.pairCold[i];
    const float g = kit.gauge(pair[0], timer, 0x12, 0x7F);
    kit.colourFade(pair[1], ids[i], static_cast<int>(lit ? 127.0f - g : g));
  }
}

void colourText(MenuKit& kit, Site colourSite, Site textSite, int font, int x, int y, std::uint32_t text, int colourId) {
  const std::uint32_t colour = kit.colour(colourSite, colourId);
  kit.text(textSite, font, x, y, text, colour);
}

// The two tabs and the footer.
void drawTabsAndFooter(MenuKit& kit) {
  int ruleY = 0x120, tabX = 0x10C;
  for (int tab = 0; tab < 2; ++tab, tabX += 0x105, ruleY += 0x16) {
    std::uint32_t colour = kit.colour(kTabColourA, 0xFB);
    kit.sprite(kTabSpriteA, tab + 0x3A, tabX, 0x126, 0xFFFFFF, 1, colour);
    colour = kit.colour(kTabColourB, 0xFB);
    kit.sprite(kTabSpriteB, 0x39, tabX - 6, 0x120, 0xFFFFFF, 1, colour);
    const std::uint32_t a = kit.colour(kTabColourC, 0xF3);
    const std::uint32_t b = kit.colour(kTabColourD, 0xF3);
    gradientLine(kit, kTabLine, 0x113, ruleY, 0x218, ruleY, a, b, 0xFFFFFF);
  }
  colourText(kit, kFootColour, kFootText, 5, 0x17C, 0x126, exeText(kMoreText), 0xFB);
}

// Page 0: the track length, then the best total and the best lap of the course.
void drawPageLengthAndBests(const Page& page, bool lit) {
  MenuKit& kit = page.kit;
  auto& frame = kit.context().frame;
  const auto& slot = page.slot;
  const std::int32_t length = page.length;
  static constexpr int ids[4] = {0xFC, 0xF8, 0xFB, 0xFA};
  fades(kit, kPage0, ids, 4, lit);
  colourText(kit, 0x278650, 0x278668, 6, 0x129, 0x98, u1b::bufferText(frame, kLengthFormat, {Arg::number(length / 1000), Arg::number(length % 1000)}), 0xFC);
  colourText(kit, 0x278670, 0x278688, 6, 0x169, 0xAA, exeText(kHeadLength), 0xFC);
  if (page.hasRival) {
    const std::uint32_t colour = kit.colour(0x2786A0, 0xFA);
    kit.sprite(0x2786C0, 0x46, 600, 0xD8, 0xFFFFFF, 1, colour);
  }
  colourText(kit, 0x2786CC, 0x2786EC, 5, 0xD1, 0xC6, exeText(kHeadTotal), 0xF8);
  const std::int32_t totalTime = asInt(u32(slot, entry(page, kTableB, 0)));
  colourText(kit, 0x278738, 0x278750, 6, 0xDE, 0xD8, runtimeText(frame, nameAt(slot, entry(page, kTableB, 0) + 4)), 0xFB);
  colourText(kit, 0x27879C, 0x2787B4, 6, 0x16F, 0xD8, timeText(kit, 0x278794, totalTime), 0xFB);
  colourText(kit, 0x278864, 0x27887C, 6, 0x1D3, 0xD8, speedText(kit, length, 0, totalTime), 0xFB);
  colourText(kit, 0x278884, 0x27889C, 5, 0xD1, 0xEE, exeText(kHeadLap), 0xF8);
  const std::int32_t lapTime = asInt(u32(slot, entry(page, kTableA, 0)));
  colourText(kit, 0x2788E4, 0x2788FC, 6, 0xDE, 0x102, runtimeText(frame, nameAt(slot, entry(page, kTableA, 0) + 4)), 0xFB);
  colourText(kit, 0x278948, 0x278960, 6, 0x16F, 0x102, timeText(kit, 0x278940, lapTime), 0xFB);
  colourText(kit, 0x278A10, 0x278A28, 6, 0x1D3, 0x102, speedText(kit, length, 1, lapTime), 0xFB);
  kit.colourRestore(kRestoreHot, 0, 0xFC);
  kit.colourRestore(kRestoreShared[0], 1, 0xF8);
  kit.colourRestore(kRestoreShared[1], 2, 0xFB);
  kit.colourRestore(kRestoreShared[2], 3, 0xFA);
}

// Page 1: the five best totals.
void drawPageBestTotals(const Page& page, bool lit) {
  MenuKit& kit = page.kit;
  auto& frame = kit.context().frame;
  const auto& slot = page.slot;
  static constexpr int ids[3] = {0xF8, 0xFB, 0xFA};
  fades(kit, kPage1, ids, 3, lit);
  colourText(kit, 0x278BA8, 0x278BC0, 6, 0xCC, 0xA4, exeText(kPageTwoHead), 0xF8);
  if (page.hasRival) {
    const std::uint32_t colour = kit.colour(0x278BD8, 0xFA);
    kit.sprite(0x278BF8, 0x46, 0x264, 0xC4, 0xFFFFFF, 1, colour);
  }
  for (int i = 0; i < 5; ++i) {
    const int y = 0xC4 + i * 16;
    colourText(kit, 0x278C50, 0x278C68, 6, 0xE1, y, u1b::bufferText(frame, kRankFormat, {Arg::number(i + 1)}), 0xFB);
    const std::uint32_t name = runtimeText(frame, nameAt(slot, entry(page, kTableB, i) + 4));
    const int width = kit.textWidth(0x278CB0, 6, name);
    colourText(kit, 0x278CCC, 0x278CE4, 6, 0x13C - width / 2, y, name, 0xFB);
    const std::int32_t time = asInt(u32(slot, entry(page, kTableB, i)));
    colourText(kit, 0x278D24, 0x278D3C, 6, 0x186, y, timeText(kit, 0x278D1C, time), 0xFB);
    colourText(kit, 0x278DEC, 0x278E04, 6, 0x1DE, y, speedText(kit, page.length, 2, time), 0xFB);
  }
  kit.colourRestore(kRestoreShared[0], 1, 0xF8);
  kit.colourRestore(kRestoreShared[1], 2, 0xFB);
  kit.colourRestore(kRestoreShared[2], 3, 0xFA);
}

// Page 2: the five best laps.
void drawPageBestLaps(const Page& page, bool lit) {
  MenuKit& kit = page.kit;
  auto& frame = kit.context().frame;
  const auto& slot = page.slot;
  static constexpr int ids[2] = {0xF8, 0xFB};
  fades(kit, kPage2, ids, 2, lit);
  colourText(kit, 0x278F40, 0x278F60, 6, 0xCC, 0xA4, exeText(kPageThreeHead), 0xF8);
  for (int i = 0; i < 5; ++i) {
    const int y = 0xC4 + i * 16;
    colourText(kit, 0x278FB0, 0x278FC8, 6, 0xE1, y, u1b::bufferText(frame, kRankFormat, {Arg::number(i + 1)}), 0xFB);
    const std::uint32_t name = runtimeText(frame, nameAt(slot, entry(page, kTableA, i) + 4));
    const int width = kit.textWidth(0x279010, 6, name);
    colourText(kit, 0x27902C, 0x279044, 6, 0x13C - width / 2, y, name, 0xFB);
    const std::int32_t time = asInt(u32(slot, entry(page, kTableA, i)));
    colourText(kit, 0x279084, 0x27909C, 6, 0x186, y, timeText(kit, 0x27907C, time), 0xFB);
    colourText(kit, 0x27914C, 0x279164, 6, 0x1DE, y, speedText(kit, page.length, 3, time), 0xFB);
  }
  kit.colourRestore(kRestorePage2[0], 1, 0xF8);
  kit.colourRestore(kRestorePage2[1], 2, 0xFB);
}

// Page 3: the best lap's summary and the three sector times.
void drawPageSectors(const Page& page, bool lit) {
  MenuKit& kit = page.kit;
  auto& frame = kit.context().frame;
  const auto& slot = page.slot;
  static constexpr int ids[2] = {0xF8, 0xFB};
  fades(kit, kPage3, ids, 2, lit);
  colourText(kit, 0x279290, 0x2792B0, 6, 0xCC, 0xA4, exeText(kPageFourHead), 0xF8);
  colourText(kit, 0x2792DC, 0x2792F4, 6, 0xE1, 0xC4, u1b::bufferText(frame, kBlankFormat), 0xFB);
  const std::uint32_t name = runtimeText(frame, nameAt(slot, entry(page, kTableA, 0) + 4));
  const int width = kit.textWidth(0x279350, 6, name);
  colourText(kit, 0x27936C, 0x279384, 6, 0x13C - width / 2, 0xC4, name, 0xFB);
  const std::int32_t lap = asInt(u32(slot, entry(page, kTableA, 0)));
  colourText(kit, 0x2793D8, 0x2793F0, 6, 0x186, 0xC4, timeText(kit, 0x2793D0, lap), 0xFB);
  colourText(kit, 0x2794B8, 0x2794D0, 6, 0x1DE, 0xC4, speedText(kit, page.length, 4, lap), 0xFB);
  for (int j = 0; j < 3; ++j) {
    const int y = 0xE6 + j * 16;
    colourText(kit, 0x279510, 0x279528, 6, 0xF3, y, u1b::bufferText(frame, kSectorFormat, {Arg::number(j + 1)}), 0xFB);
    const std::int32_t time = asInt(u32(slot, page.classBase + kSectors + static_cast<std::size_t>(page.course) * 12u + static_cast<std::size_t>(j) * 4u));
    colourText(kit, 0x279568, 0x279580, 6, 0x15A, y, timeText(kit, 0x279560, time), 0xFB);
    const std::int32_t sectorLength = static_cast<std::int16_t>(kit.exeHalf(kSectorLengths + static_cast<std::uint32_t>(((page.course / 7) * 3 + j) * 2) + static_cast<std::uint32_t>(page.course % 7) * kCourseStride));
    colourText(kit, 0x279644, 0x27965C, 6, 0x1B8, y, speedText(kit, sectorLength, 5, time), 0xFB);
  }
  kit.colourRestore(kRestorePage3[0], 1, 0xF8);
  kit.colourRestore(kRestorePage3[1], 2, 0xFB);
}

}  // namespace

// 0x2781A8: the course's ranking pages (the track length, the best totals, the best laps and the sector times), the page being the selection `0x1E3082C`. The caller (the Time Attack runner, free run) runs the list's control
// first; this page also writes the byte `0x1E2F400` and the text id the hint line shows.
MenuResult stepRankings(MenuKit& kit, std::size_t row) {
  (void)row;
  std::array<int, 16> list{};
  int listed = 0;
  for (int k = 0; k < 14; ++k)
    if (runner::slotByte(kit, kCourseFlags + static_cast<std::uint32_t>(k)) != 0) list[static_cast<std::size_t>(listed++)] = k;
  const std::uint32_t selection = kit.word(word::kSelV) < 16 ? kit.word(word::kSelV) : 0;
  const int course = list[selection];
  const std::uint32_t modeHalf = runner::prefixHalf(kit, 0x1E2D14C);
  const auto slot = career::encode_record(kit.record());
  bool hasRival = false;
  if (modeHalf < 2) {
    for (std::uint32_t i = 0; i < 4; ++i)
      if (static_cast<int>(runner::slotByte(kit, kRivals + modeHalf + i * 2)) == course) hasRival = true;
  }
  kit.word(word::kTextId) = (hasRival ? 2u : 0u) + kit.word(kToggleWord) + 9;
  // (The game also writes the course's index to the byte `0x1E2F400`, outside the menu's block: no screen of the port reads it.)

  const std::size_t classBase = kClassBase + static_cast<std::size_t>(modeHalf & 3) * kClassStride;
  const std::int32_t length = static_cast<std::int16_t>(kit.exeHalf(kLengthTable + static_cast<std::uint32_t>(course % 7) * kCourseStride));
  const Page page{kit, slot, classBase, course, length, hasRival};

  drawTabsAndFooter(kit);

  const std::uint32_t selH = kit.word(word::kSelH), selHPrev = kit.word(word::kSelHPrev);
  const auto active = [&](std::uint32_t p, bool& lit) {
    lit = selH == p;
    return lit || selHPrev == p;
  };
  bool lit = false;

  if (active(0, lit)) drawPageLengthAndBests(page, lit);
  if (active(1, lit)) drawPageBestTotals(page, lit);
  if (active(2, lit)) drawPageBestLaps(page, lit);
  if (active(3, lit)) drawPageSectors(page, lit);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
