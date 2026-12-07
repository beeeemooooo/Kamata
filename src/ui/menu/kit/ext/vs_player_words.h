#pragma once
// D2009, the VS menu: the game's single words (outside the VS block) that the player pages change: the profile page `0x2B4248` / `0x2B3838` (VS04, VS08), the car page `0x2B4458` (VS05, VS09), the engine page
// `0x2B5040` (VS06, VS10), the gearbox page `0x2B5AF8` (VS07, VS11). The player lane owns this file; add a word by appending its address here (the frame lane's words are in `vs_frame_words.h`). gp is 0x33A670.
// The pages' constant tables in the executable's small data (the camera's angles 0x333A3C to 0x333A48, the x tables 0x334800 and 0x334830, the text tables 0x334818 and 0x334858) are read from the executable,
// not kept here. The card flow `0x2B03A8`'s own words are the load machine's (`card_load.h`).
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::ui::menu::kit::ext::vs {

// The loader's heap mark 0x335004 is the frame's (`vs_frame_words.h`, frame_word::kHeapMark); the car page's copies of it, the VS block's 0x1E49820 and 0x1E49824, are the loader's.
inline constexpr std::array<std::uint32_t, 14> kPlayerWordAddresses = {
    0x3347A8, 0x3347AC, 0x3347B0, 0x3347B4, 0x3347B8, 0x3347BC, 0x3347C0, 0x3347D4, 0x334D14,   // the car page
    0x3347E0, 0x3347E4,   // the engine page
    0x334828,             // the gearbox page (gp - 0x5E48)
    0x334770,             // the profile page: its cursor byte (gp - 0x5F00) and whether the profile owns a car (gp - 0x5EFF)
    0x334D10,             // the profile page: the four counts by kind (gp - 0x5960 to gp - 0x595D)
};

// Each word's index in the list (`playerWord(pool, index)`).
namespace player_word {
inline constexpr std::size_t kCar = 0;          // 0x3347A8: the carousel's car (a row of the car table, 0 to 26)
inline constexpr std::size_t kColourGroup = 1; // 0x3347AC: the colour set shown (0 to 2; the area's `player_byte::kColourGroup` when the page is decided)
inline constexpr std::size_t kPulse = 2;        // 0x3347B0: ticks since the last move (the name's underline grows with it)
inline constexpr std::size_t kModelLoad = 3;    // 0x3347B4: the car's model load: 2 wait for the card's driver (`CardBusy`), 1 loading, 0 shown
inline constexpr std::size_t kPaintRow = 4;     // 0x3347B8: the paint's row (the area's byte 2), the load's third argument
inline constexpr std::size_t kPaintColumn = 5;  // 0x3347BC: the paint's column (the area's byte 3), the load's second argument
inline constexpr std::size_t kLoadWait = 6;     // 0x3347C0: the ticks waited for the card's driver not busy (at most 0x78)
inline constexpr std::size_t kYaw = 7;          // 0x3347D4: the car's turn about y (float bits)
inline constexpr std::size_t kSavedPoints = 8;  // 0x334D14: the record's byte 0x1E2D1E3, kept while the page shows the profile's own
inline constexpr std::size_t kEngine = 9;       // 0x3347E0: the engine choice (0 standard, 1 extra, 2 oval)
inline constexpr std::size_t kEngineKind = 10;  // 0x3347E4: 0 the class's first car (standard only), 1 a choice of two, 2 a special car
inline constexpr std::size_t kGearbox = 11;     // 0x334828: 0 AT, 1 MT
inline constexpr std::size_t kProfileCursor = 12;   // 0x334770: byte 0 the cursor (0 OK, 1 LOAD, 2 DEFAULT), byte 1 the profile's car count (0: OK is not offered)
inline constexpr std::size_t kCounts = 13;      // 0x334D10: four bytes, the profile's standard cars, extra cars, oval engines and duel cars
}  // namespace player_word

}  // namespace kamata::ui::menu::kit::ext::vs
