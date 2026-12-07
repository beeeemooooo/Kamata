#pragma once
// The VS players' card flow (docs/behaviour/menus/vs_state_04.md): the profile page's LOAD runs the card menu's load machine `0x2B03A8(slot)` (kit/ext/card_load.h) in its other mode. The machine's state is
// the load screen's pool (`card_load::kPoolScreen`), which this state lends it; the VS block's two halves the machine counts (`0x1E49832`, `0x1E49834`) and its player-two word `0x335064` (a frame word) are
// copied in and out round each tick, and the VS machine's own pieces of the other mode (the profile copy `0x2B0F38`, the title strip `0x2B1368`) are given to it as the caller's.
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/contract.h"
#include "ui/menu/kit/ext/card_load.h"
#include "ui/menu/kit/ext/vs_frame_words.h"
#include "ui/menu/kit/ext/vs_machine.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/ext/vs_panel.h"
#include "ui/menu/kit/ext/vs_player_area.h"
#include "ui/menu/kit/ext/vs_profile.h"
#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/vs_entry/vs_pool.h"

namespace kamata::ui::menu::vs_player_card {

namespace vs = kit::ext::vs;
namespace card_load = kit::ext::card_load;

inline constexpr std::uint32_t kTitle = 0x334638, kTitleDetail = 0x334640;   // the card panel's title strip: "GARAGE" and the empty detail

// `0x2B0F38(port, slot)`: the chosen file's career as the player's profile (the port is the player).
inline void takeProfile(MenuKit& kit, std::uint32_t port, const career::Record& record) { vs::copyProfile(vs::poolOf(kit.state()), static_cast<int>(port), record); }

// `0x2B1368(0x334638, 0xFB, 0x334640, 0xFB)`: the panel's title strip.
inline void titleStrip(MenuKit& kit) { vs::slotPanel(kit, vs::poolOf(kit.state()), kTitle, 0xFB, kTitleDetail, 0xFB); }

// One tick of the flow (`vs::CardFlow`). Nothing when the machine reached a branch that is not ported. A registry with no load screen to hold the machine's state is a contract violation, as a registry with no
// VS entry is for the VS pool (`vs::poolOf`): never a write into another row's pool.
inline std::optional<std::uint32_t> cardFlow(MenuKit& kit, std::uint32_t slot) {
  const int found = findScreenByName(card_load::kPoolScreen);
  if (found < 0) core::contractViolation("the registry has no load screen: the VS players' card flow has no pool");
  const std::size_t row = static_cast<std::size_t>(found);
  card_load::Local local = readPool<card_load::Local>(kit.state(), row);
  vs::Pool& pool = vs::poolOf(kit.state());
  local.panelA = vs::halfAt(pool, vs::kPageCounter2);
  local.panelB = vs::halfAt(pool, vs::kCardPanel);
  bool unported = false;
  const int result = card_load::machine(kit, local, card_load::Caller{slot, &takeProfile, &titleStrip}, unported);
  vs::setHalf(pool, vs::kPageCounter2, static_cast<std::uint16_t>(local.panelA));
  vs::setHalf(pool, vs::kCardPanel, static_cast<std::uint16_t>(local.panelB));
  vs::frameWord(pool, vs::frame_word::kCardPlayer) = local.otherMode;
  writePool(kit.state(), row, local);
  if (unported) return std::nullopt;
  return static_cast<std::uint32_t>(result);
}

}  // namespace kamata::ui::menu::vs_player_card
