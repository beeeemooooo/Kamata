#pragma once
// What the records pages draw alike: the shadowed text, the scan lines over a page, the layers' fades, the two arrows with "more", the time, class, course and duel names. Sites are the return addresses of the
// original's calls (jal address plus 8); each page passes its own, since every page of the game carries its own copy of the code.
#include "ui/menu/screens/records_report/records_report_internal.h"

namespace kamata::ui::menu::records_report {

inline constexpr int kFont = 6;
inline constexpr int kColourShadowFront = 0xFB, kColourShadowBack = 0xF6;
inline constexpr std::uint32_t kItemFormat = 0x3341F8, kNumberFormat = 0x334208, kByteFormat = 0x334200;
inline constexpr std::uint32_t kClassNames = 0x3055B8;   // fifteen pointers to the class names, five per difficulty (the sixteenth is read when the difficulty is 2: the "- Maximum" line)
inline constexpr std::uint32_t kClassFormat = 0x334220, kCourseNames = 0x305268, kCourseTable = 0x305530, kSuffixFormat = 0x334228, kMoreFormat = 0x334218;
inline constexpr std::uint32_t kRankFormat = 0x3342A8;        // the rank of a table's row
inline constexpr std::uint32_t kWinsFormat = 0x32EAE0, kBestHeaderA = 0x32EAF0, kBestHeaderB = 0x32EB00, kCourseLineFormat = 0x3342A0;   // the DUEL and PAC-MAN pages' wins, two time headings and course line
inline constexpr std::uint32_t kTitleLineFormat = 0x32E9B0;   // one "%s" line: the Time Attack table's name and HISTORY's mark or class line

// The fade the pages take: the smaller of the ring's second timer and the frame counter.
std::int32_t pageFade(MenuKit& kit);

// The text with its shadow: the two colour fetches (the front's entry is `frontColour`, the back's 0xF6) and the text call.
void shadowText(MenuKit& kit, int font, Site colourA, Site colourB, Site text, int x, int y, std::uint32_t ref, int frontColour = kColourShadowFront);

// 0x277860(-1, -1, -1, -1, 0): the oval, the scan lines and the wash, and with a course the course's picture at the lower left. The results page has the same drawing (screens/results_gp_round); this copy is register row D1920.
void scanLines(MenuKit& kit, std::int32_t course = -1);

// The colour entries a page saves, fades and restores, in the slots from `firstSlot`, and the sites of each (one per layer).
struct LayerSites {
  int firstSlot;
  std::span<const int> colours;
  std::span<const Site> save, gauge, fade, restore;
};
void layersSave(MenuKit& kit, const LayerSites& layers);
void layersRestore(MenuKit& kit, const LayerSites& layers);
void layersFade(MenuKit& kit, const LayerSites& layers, std::int32_t fade);   // every layer by one value
void fadeLayer(MenuKit& kit, Site fadeSite, Site gaugeSite, int colour, std::int32_t fade);   // one layer by its own

// The two arrows with their rules and "more" under a page. The colour sites of each copy of the game's code.
struct ArrowSites {
  Site save[2], gauge[2], fade[2];                                  // the two colour saves (entries 0xF3, 0xFB), then each one's gauge and fade
  Site first, firstSprite, second, secondSprite, ruleA, ruleB, rule;   // per arrow: two colours and sprites, the rule's two colours and its gradient line
  Site more, moreText, restore[2];
};
void arrowsFade(MenuKit& kit, const ArrowSites& sites);   // the saves and fades; a page may draw between this and arrowsDraw
void arrowsDraw(MenuKit& kit, const ArrowSites& sites);   // the arrows, the rules, "more", and the restores

// 0x276920(milliseconds): the logged call, then minutes, seconds and the rest as the game's signed divides give them, into the shared text buffer.
std::uint32_t timeText(MenuKit& kit, Site site, std::int32_t milliseconds);

// The class name of an index of the table at kClassNames (the difficulty's five, or a record's class nibble).
std::uint32_t className(MenuKit& kit, std::uint32_t index);

// The course's name from the table at kCourseNames (the caller takes the course modulo 7 where the page does).
std::uint32_t courseName(MenuKit& kit, std::uint32_t course);

// The name of a DUEL challenge from the stack table at 0x32EA00; the fifth has its own format. Both the DUEL page and HISTORY's duel page build it.
std::uint32_t duelName(MenuKit& kit, std::uint32_t id);

}  // namespace kamata::ui::menu::records_report
