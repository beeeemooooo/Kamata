// The pages of screen 18 about the two extra modes: 99 TRIAL (`0x28AD88`) and PAC-MAN (`0x28B0F0`). Sites are the return addresses of the original's calls (jal address plus 8; checked against walk W21).
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/records_report/records_page_parts.h"

namespace kamata::ui::menu::records_report {

namespace {

namespace u1b = kit::ext::u1b;
using Arg = u1b::FormatArg;

// 99 TRIAL (`0x28AD88`): five rows of the best results. Slot offsets are the game's address minus 0x1E2D160: a row is a score (u32 at 0x2148 + 16 * row) and the 12-byte name that follows it, and a time in
// milliseconds with a count (two u32 at 0x2198 + 8 * row). Shown: the rank, the name centred at 0x118, the score, the time as hours, minutes, seconds and rest, and the count's rate over the time.
constexpr std::size_t kTrialScores = 0x2148, kTrialTimes = 0x2198;
constexpr std::uint32_t kScoreFormat = 0x32EB88, kLongTimeFormat = 0x32EB98, kRateFormat = 0x32EBB8, kTrialTitle = 0x32EB70;
constexpr int kTrialColours[2] = {0xFB, 0xF6};
constexpr Site kTrialSave[2] = {0x28ADEC, 0x28ADF8}, kTrialGauge[2] = {0x28AE08, 0x28AE30}, kTrialFade[2] = {0x28AE20, 0x28AE48}, kTrialRestore[2] = {0x28B098, 0x28B0A4};
constexpr int kTrialCourse = 0, kPacManCourse = 2;   // the courses whose pictures the two pages' scan lines show

// The sites of one column of a row: its two colour fetches and the text call.
struct Column {
  Site front, back, text;
};
constexpr Column kTrialRank = {0x28AEC0, 0x28AED0, 0x28AEEC}, kTrialName = {0x28AF20, 0x28AF2C, 0x28AF48}, kTrialScore = {0x28AF68, 0x28AF74, 0x28AF90}, kTrialTime = {0x28AFEC, 0x28AFF8, 0x28B014},
                 kTrialRate = {0x28B058, 0x28B064, 0x28B080};
constexpr Site kTrialNameWidth = 0x28AF04;

// The count times 681 over the time in milliseconds, as the game's signed 32-bit steps give it: the product wraps, a divisor of -1 negates (and leaves the smallest number as it is, as the hardware's divide does). The game
// tests only for a zero divisor and traps (`break`); a record the game wrote never holds one, so 0 is shown here.
std::int32_t trialRate(std::uint32_t count, std::int32_t milliseconds) {
  const std::uint32_t product = count * 681u;
  if (milliseconds == 0) return 0;
  if (milliseconds == -1) return asInt(0u - product);
  return asInt(product) / milliseconds;
}

void trialRow(MenuKit& kit, const SlotBytes& slot, std::int32_t row) {
  auto& frame = kit.context().frame;
  const int y = row * 16 + 0xB1;
  const std::size_t scoreAt = kTrialScores + static_cast<std::size_t>(row) * 16, timeAt = kTrialTimes + static_cast<std::size_t>(row) * 8;
  shadowText(kit, kFont, kTrialRank.front, kTrialRank.back, kTrialRank.text, 0xB6, y, u1b::bufferText(frame, kRankFormat, {Arg::number(row + 1)}));
  const std::uint32_t name = runtimeText(frame, slot.text(scoreAt + 4, 12));
  const std::int32_t nameWidth = kit.textWidth(kTrialNameWidth, kFont, name);
  shadowText(kit, kFont, kTrialName.front, kTrialName.back, kTrialName.text, 0x118 - nameWidth / 2, y, name);
  shadowText(kit, kFont, kTrialScore.front, kTrialScore.back, kTrialScore.text, 0x168, y, u1b::bufferText(frame, kScoreFormat, {Arg::number(asInt(slot.u32(scoreAt)))}));
  // The time: the game's signed divides give the whole seconds, then the seconds, minutes and hours from them.
  const std::int32_t milliseconds = asInt(slot.u32(timeAt));
  const std::int32_t seconds = milliseconds / 1000, rest = milliseconds % 1000;
  const std::uint32_t timeRef = u1b::bufferText(frame, kLongTimeFormat, {Arg::number(seconds / 3600), Arg::number(seconds / 60 % 60), Arg::number(seconds % 60), Arg::number(rest)});
  shadowText(kit, kFont, kTrialTime.front, kTrialTime.back, kTrialTime.text, 0x1A6, y, timeRef);
  const std::int32_t rate = trialRate(slot.u32(timeAt + 4), milliseconds);
  shadowText(kit, kFont, kTrialRate.front, kTrialRate.back, kTrialRate.text, 0x21F, y, u1b::bufferText(frame, kRateFormat, {Arg::number(rate)}));
}

}  // namespace

void drawTrialPage(MenuKit& kit, const SlotBytes& slot) {
  const LayerSites layers{2, kTrialColours, kTrialSave, kTrialGauge, kTrialFade, kTrialRestore};
  layersSave(kit, layers);
  layersFade(kit, layers, pageFade(kit));
  shadowText(kit, 5, 0x28AE58, 0x28AE64, 0x28AE80, 0xCC, 0x9D, exeText(kTrialTitle));
  for (std::int32_t row = 0; row < 5; ++row) trialRow(kit, slot, row);
  layersRestore(kit, layers);
  scanLines(kit, kTrialCourse);   // the page's tail call: 0x277860(0, -1, -1, -1, 0)
}

// PAC-MAN (`0x28B0F0`): the wins (slot 0x3F), the two best times (u32 at 0x21C4 and 0x21C0) and the course's name (course 2).
void drawPacManPage(MenuKit& kit, const SlotBytes& slot) {
  auto& frame = kit.context().frame;
  kit.colourSave(0x28B12C, 2, kColourShadowFront);
  fadeLayer(kit, 0x28B15C, 0x28B13C, kColourShadowFront, pageFade(kit));
  shadowText(kit, 8, 0x28B188, 0x28B194, 0x28B1B0, 0x14A, 0xAA, u1b::bufferText(frame, kWinsFormat, {Arg::number(slot.u8(0x3F))}));
  shadowText(kit, kFont, 0x28B1C0, 0x28B1CC, 0x28B1E8, 0x11C, 0xDD, exeText(kBestHeaderA));
  shadowText(kit, kFont, 0x28B1F8, 0x28B204, 0x28B220, 0x1B3, 0xDD, timeText(kit, 0x28B1F0, asInt(slot.u32(0x21C4))));
  shadowText(kit, kFont, 0x28B230, 0x28B23C, 0x28B258, 0x133, 0xEB, exeText(kBestHeaderB));
  shadowText(kit, kFont, 0x28B268, 0x28B274, 0x28B290, 0x1B3, 0xEB, timeText(kit, 0x28B260, asInt(slot.u32(0x21C0))));
  const std::uint32_t course = u1b::bufferText(frame, kCourseLineFormat, {Arg::text(exeText(kCourseNames + kPacManCourse * 0x24))});
  const std::int32_t width = kit.textWidth(0x28B2B4, 5, course);
  shadowText(kit, 5, 0x28B2D0, 0x28B2DC, 0x28B2F8, 0x194 - width / 2, 0x10C, course);
  kit.colourRestore(0x28B304, 2, kColourShadowFront);
  scanLines(kit, kPacManCourse);   // the page's tail call: 0x277860(2, -1, -1, -1, 0)
}

}  // namespace kamata::ui::menu::records_report
