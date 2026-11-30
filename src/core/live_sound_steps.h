#pragma once
// The options' three volume settings as the game keeps them: the bytes at `0x334380` + 0, 1, 2 (effects, voice, music), each a step of the 16 of its ramp's table. `0x2993E0` writes one (and sets the ramp's level at once);
// the readers are `0x299388` (the ramps' raising and the cars' sound) and `0x2A0590` (`followMusicLevel`, which reads the voice's byte at 0x334381 directly). The menus' sound page writes them and the races read them in
// place; the one name for the settings that the menus, the race starts and loads, the replay file and the stage pass about.
#include <array>
#include <cstdint>

namespace kamata::core {

using LiveSoundSteps = std::array<std::uint8_t, 3>;

// What the executable holds at boot (13 on all four bytes, the options' default) and what a race with no menus, a replay file without steps and the tools play at.
inline constexpr LiveSoundSteps kDefaultSoundSteps{13, 13, 13};

}  // namespace kamata::core
