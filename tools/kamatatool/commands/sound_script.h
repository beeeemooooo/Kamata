#pragma once
// The text script of `kamatatool sound-render`: timed mixer commands, one per line. The script's syntax is the tool's; `src/audio` knows only the commands.
//
//   # a comment
//   ticks 120                                  the length of the render in ticks (default: the last command's tick and 60 more)
//   tick 0 start voice=0 bank=909 sample=3 pitch=0x1000 left=0x3fff right=0x3fff
//        (or, in place of pitch=, note=<word> centre=<word>: the game's note and fine tune words, and the tone's centre, each note*256+fine)
//        [reverb=1] [words=0x80ff:0x5fc9]      (the tone's two envelope words) or any of
//        [attack=N attackcurve=lin|exp decay=N sustain=N sustaincurve=lin|exp sustaindir=rise|fall sustainrate=N release=N releasecurve=lin|exp]
//   tick 30 change voice=0 [pitch=0x800 | note=.. centre=..] [left=..] [right=..]
//   tick 60 release voice=0
//   tick 61 stop voice=0
//   tick 0 master left=0x3fff right=0x3fff
//   tick 0 reverb [mode=2] left=0 right=0 [half=0]      the reverb of a half of the voices (0: voices 0 to 23, 1: 24 to 47): its depths (-0x8000 to 0x7FFF) and, when given, the driver's mode (the render starts with
//                                                        the game's modes, 2 and 3, as 0x295AF8 sets them; a mode empties the reverb)
//   tick 0 voicereverb voice=0 on=1
//   tick 0 stream slot=0 entry=5 [channels=2] [pair=0] [pitch=0xeb3] [left=..] [right=..] [reverb=1]      a stream or clip of the disc in a slot (0 to 2)
//   tick 90 streamlevel slot=0 left=0x1fff right=0x1fff
//   tick 100 streamstop slot=0
//
// Numbers are decimal or 0x hex; a level may be negative. Commands of one tick run in the order written; a tick with none is silent time.
#include <cstdint>
#include <map>
#include <set>
#include <string_view>
#include <vector>

#include "audio/command.h"
#include "core/outcome.h"

namespace kamata::tool {

struct SoundScript {
  std::uint32_t ticks = 0;
  std::map<std::uint32_t, std::vector<audio::Command>> commandsByTick;
  std::set<std::uint32_t> banks;  // the banks the start commands name
};

// Fails, saying the line, for a command or a key it does not know, a missing or malformed value and a tick that is not a number, a key given twice, and a pitch given both ways.
core::Outcome<SoundScript> parseSoundScript(std::string_view text);

}  // namespace kamata::tool
