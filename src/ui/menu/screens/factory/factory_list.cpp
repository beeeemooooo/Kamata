// The factory's main page `0x28BAF8` (docs/behaviour/menus/factory.md). Sites are the return addresses of the original's calls (jal address plus 8; checked against walk W5).
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/selection_bar.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/factory/factory_internal.h"

namespace kamata::ui::menu::factory {

namespace {

namespace u1b = kit::ext::u1b;

constexpr std::uint32_t kItemTable = 0x32ED10;     // the five words of the item list
constexpr std::uint32_t kLabels = 0x32EC60;        // TEAM NAME, CAR DESIGN, CAR NUMBER, EXIT: 16 bytes each (the function copies them onto its stack)
constexpr std::uint32_t kHints = 0x32ECA0;         // "change your team name." and the three others: 28 bytes each (copied onto the stack too)
constexpr std::uint32_t kTitleText = 0x32ED28;   // the page's title
constexpr int kTextColour = 0xFB, kShadowColour = 0xF6;
constexpr Site kTitleColour = 0x28BCF4, kTitle = 0x28BD10, kLabelColour = 0x28BD68, kLabelShadowColour = 0x28BD74, kLabel = 0x28BD90, kSelectedWidth = 0x28BDC8, kHintGauge = 0x28BE3C, kHint = 0x28BE68, kBarWidth = 0x28BE88;

// The y of an item: 0x1C a row, and 0x12 more from the fourth (the item 3 and on: EXIT).
int rowY(std::int32_t item) { return item * 0x1C + (item / 3) * 0x12 + 0x79; }

// The labels and the hints are copied onto the function's stack: the labels from its start (16 bytes each), the hints from 0x40 (28 bytes each). A label is a slot text, so that a width can be taken of it; a hint is
// only an argument of the format that draws it.
std::uint32_t label(std::int32_t item) { return stackSlotText(kLabels + static_cast<std::uint32_t>(item) * 16, static_cast<std::uint32_t>(item) * 16); }
std::uint32_t hintText(std::int32_t item) { return stackCopyOfExeText(kHints + static_cast<std::uint32_t>(item) * 28); }

}  // namespace

Items readItems(MenuKit& kit) {
  Items items;
  for (std::uint32_t i = 0; i < 5; ++i) items.ids[i] = static_cast<std::int32_t>(kit.exeWord(kItemTable + 4 * i));
  if (kit.record().points_unlock_done == 0) {
    items.ids[2] = 3;
    items.ids[4] -= 1;
  }
  return items;
}

void drawMainPage(MenuKit& kit, const Items& items) {
  auto& frame = kit.context().frame;
  kit.word(word::kCounter) += 1;
  kit.text(kTitle, 0, 10, 0x46, exeText(kTitleText), kit.colour(kTitleColour, kTextColour));
  for (std::int32_t position = 0; position < items.count(); ++position) {
    const std::int32_t item = items.ids[static_cast<std::size_t>(position)];
    const std::uint32_t front = kit.colour(kLabelColour, kTextColour);
    const std::uint32_t back = kit.colour(kLabelShadowColour, kShadowColour);
    kit.textShadow(kLabel, 7, 0x58, rowY(item), label(item), front, back);
  }
  const std::int32_t item = items.at(kit.word(word::kSelV));   // the selected item
  const int y = rowY(item);
  const int width = kit.textWidth(kSelectedWidth, 7, label(item));
  const std::uint32_t hint = u1b::bufferText(frame, kStringFormat, {u1b::FormatArg::text(hintText(item))});
  const float faded = kit.gauge(kHintGauge, static_cast<std::int32_t>(kit.word(word::kTimer20)) - 0x12, 0x18, 0x7F);
  kit::ext::runner::textFaded(kit, kHint, 5, width + 0x74, y + 1, kShadowColour, static_cast<int>(127.0f - faded), hint);
  kit::ext::bar::selectionBar(kit, y, kit.textWidth(kBarWidth, 7, label(item)));
  kit::ext::runner::classBackdrop(kit, -1, 0);
}

}  // namespace kamata::ui::menu::factory
