#include "commands/save_dump_command.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <utility>

#include "career/codec.h"
#include "command.h"
#include "file_io.h"
#include "host/career_file.h"
#include "host/career_presets.h"
#include "host/menu_record_defaults.h"

namespace kamata::tool {
namespace {

void printSlot(std::size_t n, const career::Record* r) {
  if (r == nullptr) {
    std::printf("slot %zu: empty\n", n);
    return;
  }
  std::size_t history = 0;
  for (const auto& h : r->history)
    if (h.kind_and_code != 0 || h.time != 0) ++history;
  std::printf("slot %zu: used, difficulty %d, gp_progress %d, distance %u, races %u, modes unlocked %u, courses unlocked %u, history entries %zu, event log %u\n", n,
              r->difficulty, r->gp_progress, r->career_distance, unsigned{r->race_count}, unsigned{r->mode_unlocked_count}, unsigned{r->course_unlocked_count}, history,
              r->event_log_count);
}

}  // namespace

int runSaveDump(std::span<const std::string_view> args) {
  if (args.size() != 1) {
    std::fprintf(stderr, "usage: kamatatool save-dump <file>\n");
    return kExitError;
  }
  const auto file = readFile(std::string(args[0]));
  if (!file.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", file.error.c_str());
    return kExitError;
  }
  if (file.value.size() == career::kFileSize) {
    const auto decoded = career::decode(file.value);
    if (!decoded.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", decoded.error.c_str());
      return kExitError;
    }
    const auto again = career::encode(decoded.value);
    std::printf("the game's save, %zu bytes, checksum good, icon flag %u; round trip through the codec: %s\n", file.value.size(), unsigned{decoded.value.icon_set_flag},
                again.ok() && again.value == file.value ? "byte-equal" : "DIFFERS");
    for (std::size_t n = 0; n < career::kSlotCount; ++n) printSlot(n, decoded.value.slots[n].record ? &*decoded.value.slots[n].record : nullptr);
    return again.ok() && again.value == file.value ? kExitOk : kExitDiffers;
  }
  const auto careers = host::decodeCareerFile(file.value);
  if (!careers.ok()) {
    std::fprintf(stderr, "kamatatool: not the game's save (%zu bytes) and not Kamata's career file: %s\n", file.value.size(), careers.error.c_str());
    return kExitError;
  }
  std::printf("Kamata's career file, version %u, %zu bytes\n", host::kCareerFileVersion, file.value.size());
  for (std::size_t n = 0; n < career::kSlotCount; ++n) printSlot(n, careers.value.slots[n] ? &*careers.value.slots[n] : nullptr);
  return kExitOk;
}

int runSaveImport(std::span<const std::string_view> args) {
  if (args.size() != 2) {
    std::fprintf(stderr, "usage: kamatatool save-import <game save> <career file>\n");
    return kExitError;
  }
  const std::string out(args[1]);
  if (std::filesystem::exists(out)) {
    std::fprintf(stderr, "kamatatool: %s exists: not written over\n", out.c_str());
    return kExitError;
  }
  const auto file = readFile(std::string(args[0]));
  if (!file.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", file.error.c_str());
    return kExitError;
  }
  const auto careers = host::importGameSave(file.value);
  if (!careers.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", careers.error.c_str());
    return kExitError;
  }
  const auto written = writeFile(out, host::encodeCareerFile(careers.value));
  if (!written.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
    return kExitError;
  }
  std::printf("wrote %s (%zu bytes)\n", out.c_str(), written.value);
  return kExitOk;
}

int runSavePresets(std::span<const std::string_view> args) {
  if (args.size() != 2) {
    std::fprintf(stderr, "usage: kamatatool save-presets <disc> <folder>\n");
    return kExitError;
  }
  const auto defaults = host::gameRecordDefaultsOf(std::filesystem::path(std::string(args[0])));
  if (!defaults.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", defaults.error.c_str());
    return kExitError;
  }
  const std::string folder(args[1]);
  std::error_code problem;
  std::filesystem::create_directories(folder, problem);
  if (problem) {
    std::fprintf(stderr, "kamatatool: cannot make %s: %s\n", folder.c_str(), problem.message().c_str());
    return kExitError;
  }
  for (const host::CareerPreset preset : host::allPresets()) {
    const auto record = host::makePresetRecord(preset, defaults.value);
    if (!record.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", record.error.c_str());
      return kExitError;
    }
    host::Careers careers;
    careers.slots[0] = record.value;
    careers.icon_set_flag = record.value.gp_progress >= 5 ? 1 : 0;  // as the game's save path sets it
    const auto game = host::exportGameSave(careers);
    if (!game.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
      return kExitError;
    }
    const std::string base = folder + "/preset-" + host::presetName(preset);
    for (const auto& [path, bytes] : {std::pair{base + ".sav", game.value}, std::pair{base + ".kcar", host::encodeCareerFile(careers)}}) {
      const auto written = writeFile(path, bytes);
      if (!written.ok()) {
        std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
        return kExitError;
      }
      std::printf("wrote %s (%zu bytes)\n", path.c_str(), written.value);
    }
  }
  return kExitOk;
}

}  // namespace kamata::tool
