#pragma once
// What the player states VS04 to VS11 share (docs/behaviour/menus/vs_state_04.md): each is the game's eight-instruction trampoline that calls one player page (`kit/ext/vs_player.h`) with the player's index, on the
// VS machine's words in the VS entry's pool, and returns the page's handler return as the machine's contract says (`kit/ext/vs_machine.h`).
#include <cstddef>
#include <cstdint>
#include <optional>

#include "ui/menu/kit/ext/vs_machine.h"
#include "ui/menu/kit/ext/vs_player.h"
#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/vs_entry/vs_player_card.h"
#include "ui/menu/screens/vs_entry/vs_pool.h"

namespace kamata::ui::menu::vs_player_state {

// The handler's return as a tick's result: `Stay` with the return in `code`.
inline MenuResult handlerResult(kit::ext::vs::Handler handler) {
  MenuResult result;
  result.code = handler;
  return result;
}

using Page = kit::ext::vs::Handler (*)(MenuKit& kit, kit::ext::vs::Pool& pool, std::uint32_t player);

// One tick of a car, engine or gearbox state.
inline MenuResult step(MenuKit& kit, Page page, std::uint32_t player) { return handlerResult(page(kit, kit::ext::vs::poolOf(kit.state()), player)); }

// One tick of a profile state (VS04 player 0, VS08 player 1), with the card flow (`vs_player_card.h`). A branch of the flow that is not ported (the card's errors) reports the state as unported.
inline MenuResult profileStep(MenuKit& kit, std::uint32_t player, std::uint32_t state) {
  const std::optional<kit::ext::vs::Handler> handler = kit::ext::vs::profilePage(kit, kit::ext::vs::poolOf(kit.state()), player, &vs_player_card::cardFlow);
  return handler ? handlerResult(*handler) : unportedScreen(2, 13, state);
}

}  // namespace kamata::ui::menu::vs_player_state
