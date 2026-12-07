#pragma once
// What the car page's two files share (vs_player_car.cpp the page's steps `0x2B4458`, vs_player_car_draw.cpp its drawing from the label 0x2B48F4 on). Private to them (docs/behaviour/menus/vs_state_05.md).
#include <cstdint>

#include "ui/menu/kit/ext/vs_frame_words.h"
#include "ui/menu/kit/ext/vs_machine.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::vs::car_page {

// The car model load's states (the pool's `player_word::kModelLoad`): shown, loading, waiting for the card's driver (`LoaderFn::CardBusy`) before the load.
inline constexpr std::uint32_t kShown = 0, kLoading = 1, kWaitCard = 2;

// The loader's heap mark 0x335004 (`frame_word::kHeapMark`) moved: by the loader's own allocation (the scene entry's load, the model's load) or by the page's stores of a kept copy (0x2B46B0, 0x2B4750,
// 0x2B486C from 0x1E49824; 0x2B48C8 from 0x1E49820). The heap is the loader's: the handle stands for every value (the walks compare it as set).
inline void markHeap(Pool& pool) { frameWord(pool, frame_word::kHeapMark) = pointer_word::kLoaderHandle; }

// `0x2B4370(player, car)` and `0x2B43E0(player, car)`: the profile's next and previous owned car after `car`, wrapping over the 27 rows, skipping the third car of each class (the rows 0 to 17 with row % 3 == 2).
std::int32_t nextCar(const Pool& pool, std::uint32_t player, std::int32_t car);
std::int32_t previousCar(const Pool& pool, std::uint32_t player, std::int32_t car);

// The page's drawing (0x2B48F4 to the end): the bands, the car's model load and its scene, the heading, the arrows and the neighbours' names, CHANGE COLOR, the bars, OK and its underline; then the counter.
void drawPage(MenuKit& kit, Pool& pool, std::uint32_t player);

}  // namespace kamata::ui::menu::kit::ext::vs::car_page
