#pragma once
// Screen S-CAR, select your car (docs/behaviour/menus/select_car.md): the runner's state 2, entry `0x2694D0` with the drawing `0x266F40` (the car list, the colour choice, the gearbox choice) and the engine
// viewer `0x268BD8`. The runner owns the state word and calls the registry's step each tick; this screen keeps its own machine in the flag word `0x1E30808` (the game's states 0 to 10, 0xB the hand-over).
#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

// What the runner hands to the screen when it enters state 2 (the words of the loading block `0x1DBFCxx` the original reads). A runner that did not call `enterSelectCar` (a walk row that starts inside the
// screen) leaves them at their defaults, and the screen derives them from the record and the game's tables, which is what the Grand Prix runner would have written (docs/behaviour/menus/select_car.md).
struct SelectCarArgs {
  std::uint32_t mode = 0;       // 0x1DBFCE0: the mode (0 the Grand Prix; the list of cars shown depends on it)
  std::uint32_t course = 0;     // 0x1DBFCF8: the course the loader reads the data of
  std::uint32_t reverse = 0;    // 0x1DBFCF0: 1 when the course runs backwards
};

namespace select_car {
// The site of the screen's last load (`0x2694D0` case 6, the resource 0x2F4 before the list): the host's car gate holds its answer until the scene's set of the screen's plan is built (playtest 2.3), as the garage's
// car loads wait (`garage::kCarModelSite`).
inline constexpr Site kListLoadSite = 0x269C9C;
// The floor's tiles a tick (`0x258CD8`: its loop is `for i in 0..15`, one request each): the renderer's room for the menus' floor transforms is bounded by it (`render::kMaxMenuFloorTiles`).
inline constexpr int kFloorTilesPerTick = 15;
}  // namespace select_car

// Clears the screen's own state and stores the hand-over (the pool).
void enterSelectCar(MenuKit& kit, std::size_t row, const SelectCarArgs& args);

// The registry's step: one tick of `0x2694D0`. The screen hands over by writing the flag word `0x1E30808 = 0xB` and the state word of the runner is moved by the runner (state 3 follows).
MenuResult stepSelectCar(MenuKit& kit, std::size_t row);

}  // namespace kamata::ui::menu
