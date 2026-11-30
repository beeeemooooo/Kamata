#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// cinematic-survey <disc> [--threads N] [--expect key=value]...: reads the opening cinematic's script, shot tables, city pack and camera tracks (docs/formats/CINEMATIC.md), plays the script into its timeline and
// checks the nine anchors the study measured on the running game (docs/behaviour/cinematic.md 1.3). Exit 0, 1 an anchor or an expectation differs or a part fails, 2 usage or file error.
int runCinematicSurvey(std::span<const std::string_view> args);

}  // namespace kamata::tool
