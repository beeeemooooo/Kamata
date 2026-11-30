#pragma once
// Three career records for the screen browser (K8 plan 3.6): a new career, one part-way through, and one with everything unlocked. Ours, not the game's:
// the values are round numbers that exercise the screens' branches. The fixed fields of a new entry come from `RecordDefaults` (read from the user's executable
// by the host or the tool); empty defaults are refused, since every field the game's initialiser writes would be zero (playtest 3: the music list's size, so the course card offered no track). The music list's
// size follows the preset's career distance as the game's odometer rule raises it.
#include <string>
#include <vector>

#include "career/new_record.h"
#include "core/outcome.h"
#include "host/career_file.h"

namespace kamata::host {

// `BeforeEnding` (K8, the ending): one class short of the ending, made by the career's own class-clear steps for classes 0 to 3 (docs/status/k8/ending.md).
enum class CareerPreset { New, MidCareer, EverythingUnlocked, BeforeEnding };

core::Outcome<career::Record> makePresetRecord(CareerPreset preset, const career::RecordDefaults& defaults);

// The preset's name for file names and tools: "new", "mid", "all", "ending".
std::string presetName(CareerPreset preset);

// The four presets, in order.
std::vector<CareerPreset> allPresets();

}  // namespace kamata::host
