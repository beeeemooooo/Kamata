#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// scenery-facts <disc> <replay.krpl> --tick T [--threads N]: runs the replay's race to tick T (T + 1 ticks) and prints the scenery objects of that tick's facts (type, slot, generation, each part's place) and the scenery
// passes' draws of the frame built for it, each with the first triangle of its mesh projected into the game's own picture (640 columns by 448 lines), so that they can be laid beside a capture of the original's
// graphics chip stream (tools/study/scenery_compare.py). Exit 0, 2 usage, a load that fails, a replay shorter than T or a tick the race refuses.
int runSceneryFacts(std::span<const std::string_view> args);

}  // namespace kamata::tool
