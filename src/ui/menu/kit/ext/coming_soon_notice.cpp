#include "ui/menu/kit/ext/coming_soon_notice.h"

#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace {

// Sites: Kamata's own calls have no address in the game's code; they are numbered in a block no game address can reach.
constexpr Site kWidthA = 0x7F000002, kTextA = 0x7F000003, kWidthB = 0x7F000004, kTextB = 0x7F000005, kConfirm = 0x7F000006, kCancel = 0x7F000007, kColourA = 0x7F000008, kColourB = 0x7F000009;

constexpr int kScreenWidth = 0x280;
constexpr int kFont = 2, kLineA = 0xA8, kLineB = 0xD0;   // the font of the main menu's header line; the two lines' rows

}  // namespace

void stepComingSoon(MenuKit& kit, ComingSoonNotice& notice, std::string_view title, int colourId) {
  view::MenuCallFrame& frame = kit.context().frame;
  const std::uint32_t first = runtimeText(frame, title);
  const std::uint32_t second = runtimeText(frame, "COMING SOON");
  kit.text(kTextA, kFont, (kScreenWidth - kit.textWidth(kWidthA, kFont, first)) / 2, kLineA, first, kit.colour(kColourA, colourId));
  kit.text(kTextB, kFont, (kScreenWidth - kit.textWidth(kWidthB, kFont, second)) / 2, kLineB, second, kit.colour(kColourB, colourId));

  if (notice.ticks++ == 0) return;
  if (kit.listConfirm(kConfirm, 0) != 0 || kit.listCancel(kCancel, 0) != 0 || notice.ticks > kComingSoonTimeout) {
    notice.open = 0;
    kit.word(word::kTimer24) = 0;
  }
}

}  // namespace kamata::ui::menu
