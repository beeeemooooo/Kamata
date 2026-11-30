#include "ui/menu/kit/ext/results_name_entry.h"

#include "career/rules/trial_rank.h"
#include "ui/menu/kit/ext/draw_primitives.h"

namespace kamata::ui::menu::kit::ext::results {

namespace {

constexpr std::uint32_t kPlaces = 8;           // the eight characters of the name; the cursor on the ninth place is OK
constexpr std::uint32_t kLetters = 0x5F;       // the letters from the space up
constexpr std::int32_t kFirstLetter = 0x20;

}  // namespace

bool stepNameEntry(MenuKit& kit, std::uint32_t textId, const NameEntrySites& sites) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selH = kit.word(word::kSelH);
  std::uint32_t& selV = kit.word(word::kSelV);
  career::Record& record = kit.record();
  kit.word(word::kTextId) = textId;
  hintSet(kit, sites.hint, 0x10);
  if (sub == 0) {
    selV = 0;
    sub = 1;
    selH = 0;
  }
  kit.listNav(sites.cursorNav, static_cast<int>(kPlaces + 1), 3, 0, 0);
  if (selH < kPlaces) {   // [the cursor only wraps between 0 and 8, so the game's signed compare is this one]
    std::uint8_t& letter = record.name_short[selH];
    if (letter == 0) letter = ' ';
    selV = static_cast<std::uint32_t>(static_cast<std::int8_t>(letter) - kFirstLetter);
    if (kit.listNav(sites.letterNav, static_cast<int>(kLetters), 0, 0, 0)) {
      if (selH == 0 && selV == 0) selV = kLetters - kit.word(word::kSelVPrev);
      letter = static_cast<std::uint8_t>(selV + static_cast<std::uint32_t>(kFirstLetter));
    }
  }
  if (kit.listConfirm(sites.confirm, 0) == 0) return false;
  if (selH < kPlaces) {
    selH = kPlaces;
    return false;
  }
  career::trimTypedName(record);
  return true;
}

}  // namespace kamata::ui::menu::kit::ext::results
