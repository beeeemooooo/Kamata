#pragma once
// The reverb the game's sound starts with (docs/behaviour/audio-mixer.md 8.1): the game's sound start (0x29C1D8, called once at boot) calls 0x295AF8, which sets the driver's reverb mode 2 on
// the first core (the first half of the voices) and mode 3 on the second, each with the driver's clear bit and a depth of 0, and turns both on. The game never sets a mode again (0x295C58
// passes -1, depths only), so these two are the modes of the whole game, in the menus, the race, the demo and the results alike.
//
// Every sound instance starts as the game's does: `AudioEngine`, which every sound of the host plays through, gives its mixer `soundStartReverb()` before anything else. The adapter's depth
// events carry no mode, so they leave these modes and their tails alone. This is the one place the two numbers are written; the mixer (src/audio) knows nothing of the game's function.
#include <array>
#include <cstdint>

#include "audio/command.h"

namespace kamata::host {

inline constexpr std::array<std::uint32_t, audio::kHalfCount> kSoundStartReverbModes = {2, 3};

// The commands of 0x295AF8's reverb part, for the mixer to apply once, before its first block.
inline std::array<audio::Command, audio::kHalfCount> soundStartReverb() {
  return {audio::SetReverb{kSoundStartReverbModes[0], 0, 0, 0}, audio::SetReverb{kSoundStartReverbModes[1], 0, 0, 1}};
}

}  // namespace kamata::host
