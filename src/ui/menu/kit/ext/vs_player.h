#pragma once
// D2009, the VS menu's player pages (docs/behaviour/menus/vs_state_04.md to vs_state_11.md): the four functions the states VS04 to VS11 call with the player's index (VS04 to VS07 player 0, VS08 to VS11
// player 1, each state an eight-instruction trampoline). Player p reads pad record p (`0x24D460`, `0x24D3C0` and `0x24D410` take it; the cancel also answers to pad 0) and writes its own area of the VS block
// (`vs_player_area.h`). Each returns the handler's return of the machine's contract (`vs_machine.h`): `kStay`, or `kNext` with the next state in the block's byte `kNextState`.
#include <cstdint>
#include <optional>

#include "ui/menu/kit/ext/vs_machine.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::vs {

// The card flow `0x2B03A8(slot)` the driver page hands its card item to (slot 1 for player 0, 2 for player 1; slot 2 reads card port 1). 0 while it runs, 1 when a profile was read (the player's profile is then
// the card's: the area's profile byte is cleared), 2 when the player backed out; nothing when the flow reached a branch that is not ported. The flow's state is the load screen's pool, which the state lends it
// (kit/ext/card_load.h).
using CardFlow = std::optional<std::uint32_t> (*)(MenuKit& kit, std::uint32_t slot);

// `0x2B4248(player)`: the profile page (VS04, VS08). Steps 5 and 6 of the state's step byte run the card flow; every other step is the shared player step `0x2B3838`: the profile's car counts by kind, the
// three items OK (on to the car), LOAD (the card flow) and DEFAULT (the default profile `0x2B36D8`), and the page's drawing. Returns nothing when the card flow answers nothing: the caller reports it as not
// ported.
std::optional<Handler> profilePage(MenuKit& kit, Pool& pool, std::uint32_t player, CardFlow cardFlow);

// `0x2B4458(player)`: the car page (VS05, VS09): the carousel of the profile's cars with its 3D scene (the car's model load `0x274240`, the camera and the car), the colour variant (CHANGE COLOR), the car's
// name with its two neighbours' and its three bars.
Handler carPage(MenuKit& kit, Pool& pool, std::uint32_t player);

// `0x2B5040(player)`: the engine page (VS06, VS10): the choice of the car's engine where its class has two (EXTRA or OVAL), else the one it has shown (STANDARD or SPECIAL), with its top speed.
Handler enginePage(MenuKit& kit, Pool& pool, std::uint32_t player);

// `0x2B5AF8(player)`: the gearbox page (VS07, VS11): AT or MT, drawn in 3D letters, before the next player or the race.
Handler gearboxPage(MenuKit& kit, Pool& pool, std::uint32_t player);

}  // namespace kamata::ui::menu::kit::ext::vs
