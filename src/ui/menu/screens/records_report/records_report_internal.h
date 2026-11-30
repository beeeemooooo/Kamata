#pragma once
// What the records screen's files share (records_report.cpp the machine, records_ring.cpp the ring's drawing `0x2861D8`, records_pages.cpp REPORT, GRAND PRIX and EXIT, records_duel_ta_pages.cpp DUEL and the Time Attack pages,
// records_history_pages.cpp HISTORY, records_mode_pages.cpp 99 TRIAL and PAC-MAN, records_page_parts.cpp what the pages draw alike).
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/screens/records_report/records_report.h"

namespace kamata::ui::menu::records_report {

inline constexpr std::size_t kCategoryCount = 10;   // the ids 0 to 9, the order of the titles at 0x32E750: REPORT SUMMARY, HISTORY, GRAND PRIX, DUEL, TA:STANDARD, TA:EXTRA, TA:DUEL, 99 TRIAL, PAC-MAN, EXIT
inline constexpr int kReport = 0, kHistory = 1, kGrandPrix = 2, kDuel = 3, kTaStandard = 4, kTaExtra = 5, kTaDuel = 6, kTrial = 7, kPacMan = 8, kExit = 9;
inline constexpr std::int32_t kMaxRaces = 0x1E;   // the history holds the last thirty races

// The ring's categories as the machine builds them (`aiStack_a0`): the ids whose count is above 0, in order, and how many.
struct Ring {
  std::array<int, kCategoryCount> ids{};
  int count = 0;
  std::array<int, kCategoryCount> counts{};   // `aiStack_d0`: the count of every id (a page with more than one entry shows "n/m")
};

// The record's bytes as the game's slot (the machine and the pages read it by the game's addresses: slot offset = address - 0x1E2D160). Reads are checked in debug builds.
class SlotBytes {
 public:
  explicit SlotBytes(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
  std::uint8_t u8(std::size_t offset) const {
    assert(offset < bytes_.size());
    return bytes_[offset];
  }
  std::int8_t s8(std::size_t offset) const { return static_cast<std::int8_t>(u8(offset)); }
  std::uint32_t u32(std::size_t offset) const {
    assert(offset + 3 < bytes_.size());
    return static_cast<std::uint32_t>(bytes_[offset]) | static_cast<std::uint32_t>(bytes_[offset + 1]) << 8 | static_cast<std::uint32_t>(bytes_[offset + 2]) << 16 |
           static_cast<std::uint32_t>(bytes_[offset + 3]) << 24;
  }
  // A text of at most `length` bytes ending at the first zero (a name in the record); the part past the slot is not read.
  std::string_view text(std::size_t offset, std::size_t length) const {
    if (offset >= bytes_.size()) return {};
    const char* start = reinterpret_cast<const char*>(bytes_.data()) + offset;
    const std::size_t room = std::min(length, bytes_.size() - offset);
    return std::string_view(start, strnlen(start, room));
  }

 private:
  std::span<const std::uint8_t> bytes_;
};

inline std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// The game's float-to-integer step (`0x2D2C40`), then the signed byte the fades take.
inline std::int32_t truncated(float value) { return static_cast<std::int32_t>(value); }
inline std::int32_t fadeStep(float value) { return static_cast<std::int8_t>(truncated(value)); }

// 0x2861D8(ring): the title in 3D letters, the two rules, the seven category names that scroll round and the selection's frame. It steps the two timers (`0x1E30820`, `0x1E3081C`).
void drawRing(MenuKit& kit, const Ring& ring);

// 0x287220: REPORT SUMMARY (the team's name, car number, difficulty, distance, TA record, cars, engines, trophies and medals), then the scan lines over the page.
void drawReportPage(MenuKit& kit, const SlotBytes& slot);

// 0x2896E8: GRAND PRIX (the class names of the difficulty with their counts and "perfect" marks), then the scan lines.
void drawGrandPrixPage(MenuKit& kit, const SlotBytes& slot);

// 0x289C40: DUEL (the challenge's name, wins, two times and course, the arrows, the course's picture under the scan lines).
void drawDuelPage(MenuKit& kit, const SlotBytes& slot);

// 0x28A318(kind): TA:STANDARD (0), TA:EXTRA (1) and TA:DUEL (2): the course's five best times, who set them and the speed, the table's name and the course's picture.
void drawTaPage(MenuKit& kit, const SlotBytes& slot, std::int32_t kind);

// 0x28AD88: 99 TRIAL (the five best results: rank, name, score, time and rate), then the scan lines with course 0's picture.
void drawTrialPage(MenuKit& kit, const SlotBytes& slot);

// 0x28B0F0: PAC-MAN (the wins, the two best times and the course's name), then the scan lines with course 2's picture.
void drawPacManPage(MenuKit& kit, const SlotBytes& slot);

// 0x287AB0: HISTORY, one of the last races with the kind's page. Returns false (drawing nothing) for a kind above 5, which the game never writes.
bool drawHistoryPage(MenuKit& kit, const SlotBytes& slot);

// 0x28B338: the EXIT page's two prompt lines.
void drawExitPage(MenuKit& kit);

}  // namespace kamata::ui::menu::records_report
