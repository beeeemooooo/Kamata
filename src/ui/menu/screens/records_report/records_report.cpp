// Screen 18, records and report: the machine `0x28B440` (docs/behaviour/menus/records_report.md). Written from the decompile; sites are the return addresses of the original's calls (checked against walk W17).
#include "ui/menu/screens/records_report/records_report.h"

#include <algorithm>

#include "career/codec.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/records_report/records_report_internal.h"

namespace kamata::ui::menu {

namespace {

using namespace records_report;
namespace u1b = kit::ext::u1b;

// ---- Sites ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kFadeIn = 0x28B5F8, kLayout = 0x28B638, kHintExit = 0x28B668, kHintOther = 0x28B678;
constexpr Site kNavList = 0x28B6C4, kNavPage = 0x28B714, kCancel = 0x28B7C8, kConfirm = 0x28B7F0, kFadeOut = 0x28B800, kLeave = 0x28B818, kLeaveLayout = 0x28B824;
constexpr Site kBadgeSave = 0x28B888, kBadgeGauge = 0x28B898, kBadgeFade = 0x28B8B8, kBadgeWidth = 0x28B900, kBadgeColourA = 0x28B910, kBadgeColourB = 0x28B91C, kBadgeText = 0x28B938, kBadgeRestore = 0x28B944;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kSubFadeIn = 0, kSubChoose = 1, kSubLeave = 3;
constexpr int kHintExitSet = 2, kHintOtherSet = 0xF;
constexpr int kCarouselScreen = 0x15, kCarouselItem = 3;
constexpr std::int32_t kSettled = 0x12;                 // the timers' value at which the ring has opened
constexpr std::uint32_t kPageCountFormat = 0x32EC40;     // "%d/%d"
constexpr std::int32_t kBadgeFont = 5, kBadgeRight = 600, kBadgeY = 0x8A;
constexpr int kColourText = 0xFB, kColourBack = 0xF6;

// The ring's categories: an id is shown when its count is above 0 (`aiStack_d0`, `aiStack_a0`).
Ring makeRing(const SlotBytes& slot) {
  Ring ring;
  const std::int32_t races = std::min(static_cast<std::int32_t>(slot.u32(0x24)), kMaxRaces);
  const std::int32_t courses = slot.u8(0x56);
  const std::int32_t challenges = slot.u8(0x5D);
  const std::int32_t sevenToTen = slot.u8(0x7A) + slot.u8(0x7B) + slot.u8(0x7C) + slot.u8(0x7D);
  ring.counts = {1, races, 1, challenges, courses, slot.s8(0x1E) > 1 ? courses : 0, sevenToTen > 0 ? courses : 0, slot.u8(0x45), slot.u8(0x46), 1};
  for (std::size_t id = 0; id < kCategoryCount; ++id) {
    if (ring.counts[id] > 0) ring.ids[static_cast<std::size_t>(ring.count++)] = static_cast<int>(id);
  }
  return ring;
}

// 0x2D6430(buffer, "%d/%d", the page, the count) then the text at the right: shown when the selection's count is above one.
void drawBadge(MenuKit& kit, std::int32_t counter, std::int32_t page, std::int32_t count) {
  kit.colourSave(kBadgeSave, 2, kColourText);
  const float g = kit.gauge(kBadgeGauge, counter, 0x12, 0x7F);
  kit.colourFade(kBadgeFade, kColourText, fadeStep(127.0f - g));
  const std::uint32_t text = u1b::bufferText(kit.context().frame, kPageCountFormat, {u1b::FormatArg::number(page), u1b::FormatArg::number(count)});
  const std::int32_t width = kit.textWidth(kBadgeWidth, kBadgeFont, text);
  const std::uint32_t front = kit.colour(kBadgeColourA, kColourText);
  const std::uint32_t back = kit.colour(kBadgeColourB, kColourBack);
  kit.textShadow(kBadgeText, kBadgeFont, kBadgeRight - width, kBadgeY, text, front, back);
  kit.colourRestore(kBadgeRestore, 2, kColourText);
}

}  // namespace

// 0x28B440
MenuResult stepRecordsReport(MenuKit& kit, std::size_t row) {
  (void)row;   // the screen keeps no pool of its own: every word it uses is in the menu block
  const auto bytes = career::encode_record(kit.record());
  const SlotBytes slot(bytes);
  const Ring ring = makeRing(slot);
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& timer20 = kit.word(word::kTimer20);
  std::uint32_t& selV = kit.word(word::kSelV);
  if (selV >= static_cast<std::uint32_t>(ring.count)) return unportedScreen(3, 24, 1);   // a selection the ring does not hold (never reached by the game's own machine)
  if (subMode == kSubFadeIn) {
    const int fade = kit.fadeInStep(kFadeIn);
    if (fade == 1) {
      subMode = kSubChoose;
    } else if (fade == 2) {
      timer20 = kSettled;
      counter = kSettled;
      kit.layoutBlock(kLayout, kit.state().outside[outside_word::kLayoutRecords]);
      kit.word(word::kTextId) = 3;
    }
  }
  if (ring.ids[selV] == kExit) hintSet(kit, kHintExit, kHintExitSet);
  else hintSet(kit, kHintOther, kHintOtherSet);
  kit.word(word::kTextId) = static_cast<std::uint32_t>(ring.ids[selV] + 3);
  if (subMode == kSubChoose) {
    if (asInt(counter) < kSettled || !kit.listNav(kNavList, ring.count, 0, 0, 0)) {
      if (asInt(timer20) > kSettled - 1 && kit.listNav(kNavPage, ring.counts[static_cast<std::size_t>(ring.ids[selV])], 1, 0, 0)) timer20 = 0;
    } else {
      kit.word(word::kSelH) = 0;
      counter = 0;
    }
    kit.word(word::kTimer18) += 1;
  }
  const bool leaving = subMode == kSubLeave ||
                       (asInt(counter) > kSettled - 1 && subMode == kSubChoose &&
                        (kit.listCancel(kCancel, 0) != 0 || (ring.ids[selV] == kExit && kit.listConfirm(kConfirm, 0) != 0)));
  if (leaving) {
    if (!kit.fadeOutStep(kFadeOut)) {
      subMode = kSubLeave;
    } else {
      kit.enterScreen(kLeave, kCarouselScreen, -1, 1);
      kit.layoutBlock(kLeaveLayout, kit.state().outside[outside_word::kLayoutPage]);
      subMode = 0;
      kit.word(word::kSelVPrev) = 0;   // 0x24D368: the selections go back to 0, the carousel's item is RECORDS
      kit.word(word::kSelH) = 0;
      selV = 0;
      kit.word(word::kSelHPrev) = 0;
      kit.word(word::kSelH) = kCarouselItem;
    }
  }
  drawRing(kit, ring);
  const int shown = ring.ids[kit.word(word::kSelV) < static_cast<std::uint32_t>(ring.count) ? kit.word(word::kSelV) : 0];
  if (ring.counts[static_cast<std::size_t>(shown)] > 1) drawBadge(kit, asInt(counter), asInt(kit.word(word::kSelH)) + 1, ring.counts[static_cast<std::size_t>(shown)]);
  switch (shown) {
    case kReport: drawReportPage(kit, slot); break;
    case kGrandPrix: drawGrandPrixPage(kit, slot); break;
    case kHistory:
      if (!drawHistoryPage(kit, slot)) return unportedScreen(3, 24, static_cast<std::uint32_t>(shown) + 0x10);   // a race of a kind above 5, which the game never writes
      break;
    case kDuel: drawDuelPage(kit, slot); break;
    case kTaStandard: case kTaExtra: case kTaDuel: drawTaPage(kit, slot, shown - kTaStandard); break;
    case kTrial: drawTrialPage(kit, slot); break;
    case kPacMan: drawPacManPage(kit, slot); break;
    case kExit: drawExitPage(kit); break;
    default: return unportedScreen(3, 24, static_cast<std::uint32_t>(shown) + 0x10);   // an id the ring never holds
  }
  return MenuResult{};
}

}  // namespace kamata::ui::menu
