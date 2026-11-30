#pragma once
// The opening cinematic's script (docs/formats/CINEMATIC.md 2): a stream of 16-bit words in the executable's data section that the game's step `0x23E3C8` reads one tick at a time, an opcode and for most of them
// one argument. Read once at load and converted to steps; nothing of the stream is kept as words.
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

// The game's opcodes, by the switch of `0x23E3C8` (CINEMATIC.md 2.1).
enum class CinematicOp : std::uint8_t {
  SendChain = 0,   // send a transfer chain of the city pack to the first picture target (`0x21FD58`): `arg` is a pack word (CINEMATIC.md 3.1)
  SendChainAlt = 1,  // the same to a second target (`0x21FD98`); the disc's script has none
  SelectScene = 2,   // choose one of the ten scene chunks: its model and its sky (`arg` 0 to 9)
  SetFlags = 3,      // what the next shots do each tick: bit 0 or 1 the 3D shot's tick (`0x233240`), bit 1 the cars, bit 2 `0x23E668` (not followed), bit 3 the card counter (`arg` the word)
  Shot = 4,          // start a shot (`0x234300`): `arg` its number
  Wait = 5,          // end the tick's run of steps; the script goes on when the shot has ended
  End = 6,           // leave the cinematic (to the title, or by `0x334F00` non-zero to mode `0x60001`: CINEMATIC.md 2)
};

struct CinematicStep {
  CinematicOp op = CinematicOp::End;
  std::uint16_t arg = 0;  // zero for Wait and End
};

struct CinematicScript {
  std::vector<CinematicStep> steps;  // the last is End
};

// Reads the script at the release's address up to its End. Refuses an opcode above 6 (the game's switch has no default and would spin), a negative argument where the game uses it as an index, a script that
// does not end within a bound, and an image that does not hold the words.
core::Outcome<CinematicScript> readCinematicScript(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
