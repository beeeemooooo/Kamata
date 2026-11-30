#pragma once
// The new record's defaults the menus make a fresh career from (`career::RecordDefaults`, `ExeTables::recordDefaults`): the template the menus' first tick and the difficulty screen's exit use (K8 C3; register rows
// D1444, D1530 to D1539, docs/status/k8/c3.md). The game builds it by running its initialiser `0x27A3E8`; Kamata ports that function (`career::initialise_slot`) and reads its tables and value constants from the
// user's executable (`assets::readRecordInitialiserSource`), so `made` holds the whole record the game makes for each difficulty, with the mask of the bytes it stores (the others keep the record the menus held, as in
// the game, where New Entry runs the function over the previous record).
//
// With `--save <file>` the template is that save's record instead: the menus start from the career the developer chose (what a preset save is for), the mask stays empty and `fresh_record` takes the whole template.
#include <filesystem>
#include <memory>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "career/new_record.h"
#include "core/outcome.h"

namespace kamata::host {

// The new record's defaults of an executable: its initialiser `0x27A3E8` ported over its tables and constants (`assets::readRecordInitialiserSource`, `career::make_record_defaults`). Fails for an executable the release
// row does not describe.
core::Outcome<career::RecordDefaults> gameRecordDefaults(const assets::ExecutableImage& image, const assets::ReleaseInfo& release);
// The same for the game on `disc` (opened for this alone): what `kamatatool save-presets` and the tests that make a career file read.
core::Outcome<career::RecordDefaults> gameRecordDefaultsOf(const std::filesystem::path& disc);

// `made` is `career::make_record_defaults` over the executable's data; `fromSave` is the record of `--save`, or null.
std::shared_ptr<const career::RecordDefaults> menuRecordDefaults(const career::RecordDefaults& made, const career::Record* fromSave);

}  // namespace kamata::host
