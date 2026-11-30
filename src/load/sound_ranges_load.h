#pragma once
// The table of ranges of course positions a sound asks for (sim::SoundData::ranges): the original makes it at start by a function that is a fixed run of stores of immediates
// (0x29BDB8; docs/formats/EXECUTABLE.md 4), so the loader reads the numbers from the user's executable instead of keeping them. It does not run the code: the function has no
// branch, and each pair's two numbers are the immediate of one `addiu` from zero that one `sw` through the table's base register stores, at places the US release fixes (a template
// of word offsets, one per stored word). Every place is checked word for word against the template's instruction (the opcode, the registers, the offset), and any other word is a
// refusal that names the place. Lead's decision (K4 Q2, D618): no evaluator of the game's code in `src`, only a template of the kind `course_redraw_texture` reads.
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "core/outcome.h"
#include "sim/sim_data.h"

namespace kamata::load {

using SoundRanges = std::array<sim::SoundRange, sim::kSoundRangeSelectors * sim::kSoundRangeDirections>;

// A word of the table the function does not store is zero (the table lies in memory the boot code clears). The first word is stored by a load of the word 0x40 bytes on, which
// the template checks by its places too.
core::Outcome<SoundRanges> loadSoundRanges(const assets::ExecutableImage& image);

}  // namespace kamata::load
