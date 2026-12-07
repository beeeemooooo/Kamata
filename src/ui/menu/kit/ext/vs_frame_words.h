#pragma once
// D2009, the VS menu: the game's single words (outside the VS block) that the frame of the machine uses: the dispatcher `0x2B2088`, the next-state step `0x2B1BF0`, the set-up VS00 `0x2B1C88`, the rule pages VS01 to
// VS03 (`0x2B1DA8`, `0x2B2250`, `0x2B2E30`) and their helpers (`0x2B1058`, `0x2B12C8`, `0x2B1368`, `0x2B18C8`), the default and card profiles (`0x2B36D8`, `0x2B0F38`). The frame lane owns this file;
// add a word by appending its address here (the player lane's words are in `vs_player_words.h`). gp is 0x33A670 (gp - 0x5824 = 0x334E4C), so `iGpffffa018` is 0x334688.
// Only words the game writes are here; the pages' read-only words (strings, tables, the letters' scale) are read from the executable.
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::ui::menu::kit::ext::vs {

// The words in the order they sit in the pool after the VS block (`vs_machine.h`); an index constant names each one.
inline constexpr std::array<std::uint32_t, 17> kFrameWordAddresses = {
    0x3346B0,   // the machine word: 0 first tick, 1 running, 2 leave to the race, 3 leave to the main menu
    0x334680,   // gp - 0x5FF0: the rule list's step (`0x2B18C8`: 0 asking, 1 the list)
    0x334684,   // gp - 0x5FEC: the rule list's cursor (`0x2B18C8`)
    0x334688,   // gp - 0x5FE8: VS00's step (0 the set-up, 1 its second half); no code of the game clears it
    0x3346F0,   // gp - 0x5F80 to gp - 0x5F70: VS03's words (`0x2B2E30`: the laps, the time of day, the class, the row, the page counter)
    0x3346F4, 0x3346F8, 0x3346FC, 0x334700,
    0x3346B8,   // VS02 (`0x2B2250`): the picture's drop
    0x3346D4,   // VS02: the information line's counter
    0x334D04,   // VS02: the course and its direction (0 to 13)
    0x334D08,   // VS02: the time of day
    0x335064,   // gp - 0x560C: the card flow's player-2 word, which VS12 and VS13 clear
    0x334120,   // gp - 0x6550: the step of the course data's loader `0x27DA68` (the entry's state 4)
    0x333B78,   // the library loader's pending count (`0x222258`)
    0x335004,   // the loader's heap mark: the entry's first state copies it and state 4 moves it (stored as `pointer_word::kLoaderHandle`; the walks compare it as set)
};

namespace frame_word {
inline constexpr std::size_t kMachine = 0;
inline constexpr std::size_t kListStep = 1, kListCursor = 2;
inline constexpr std::size_t kSetUpStep = 3;
inline constexpr std::size_t kLaps = 4, kSecondChoice = 5, kClass = 6, kRow = 7, kPage = 8;   // VS03 (kSecondChoice: the second row's choice, the rubber band)
inline constexpr std::size_t kDrop = 9, kInfoTimer = 10, kCourse = 11, kTime = 12;          // VS02
inline constexpr std::size_t kCardPlayer = 13;
inline constexpr std::size_t kCourseStep = 14, kLibraryPending = 15, kHeapMark = 16;   // the entry's state 4
}  // namespace frame_word

}  // namespace kamata::ui::menu::kit::ext::vs
