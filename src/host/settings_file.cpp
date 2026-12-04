#include "host/settings_file.h"

#include <system_error>

#include "host/file_bytes.h"
#include "host/ini_document.h"
#include "host/path_text.h"
#include "host/settings_schema.h"

namespace kamata::host {

namespace fs = std::filesystem;

namespace {

std::string describe(const fs::path& file, const IniProblem& problem) { return utf8Of(file.filename()) + " line " + std::to_string(problem.line) + ": " + problem.message; }

// Makes a missing file from the defaults; says in `notes` when it could not.
bool createDefaults(const fs::path& file, std::vector<std::string>& notes) {
  const core::Outcome<bool> made = createFileOnly(file, defaultSettingsText());
  if (!made.ok()) notes.push_back(made.error + ": the defaults are used");
  return made.ok() && made.value;
}

}  // namespace

SettingsLoad loadSettingsFile(const fs::path& file, SettingsWrites writes) {
  SettingsLoad out;
  std::error_code ec;
  if (!fs::exists(file, ec)) {
    if (!writes.createMissing) return out;
    out.created = createDefaults(file, out.notes);
    if (!fs::exists(file, ec)) return out;
  }
  const core::Outcome<std::string> text = readFileText(file);
  if (!text.ok()) {
    out.problem = text.error;
    out.unreadable = true;
    return out;
  }
  std::vector<IniProblem> problems;
  IniDocument doc = IniDocument::parse(text.value, problems);
  SettingsRead read = readPlayerSettings(doc);
  for (const IniProblem& warning : read.warnings) out.notes.push_back(describe(file, warning));
  problems.insert(problems.end(), read.problems.begin(), read.problems.end());
  if (problems.empty()) {
    out.settings = std::move(read.settings);
    if (writes.addMissingKeys) {   // the added keys are at their defaults: the settings read are already what the completed file says
      std::vector<std::string> added = addMissingSettings(doc);
      if (!added.empty()) {
        std::string names;
        for (const std::string& key : added) names += (names.empty() ? "" : ", ") + key;
        if (const core::Status written = replaceFileText(file, doc.text()); written.ok()) {
          out.notes.push_back(utf8Of(file.filename()) + ": added the settings this version has at their defaults: " + names);
          out.added = std::move(added);
        } else {
          out.notes.push_back(written.error + ": the settings " + names + " were not added to the file (their defaults are used)");
        }
      }
    }
    return out;
  }
  const IniProblem* first = &problems.front();
  for (const IniProblem& p : problems) {
    if (p.line < first->line) first = &p;
  }
  out.problem = describe(file, *first);
  return out;   // the defaults; the file is left as it is
}

core::Outcome<PlayerSettings> repairSettingsFile(const fs::path& file) {
  using Result = core::Outcome<PlayerSettings>;
  const core::Outcome<std::string> text = readFileText(file);
  if (!text.ok()) return Result::failure(text.error);
  const IniDocument repaired = repairedSettings(text.value);
  SettingsRead read = readPlayerSettings(repaired);   // checked before anything is written: a repair that would not read writes nothing, and the old `.bad` stays
  if (!read.problems.empty()) return Result::failure(describe(file, read.problems.front()) + " (the repair would not read; nothing was written)");
  fs::path bad = file;
  bad += ".bad";
  if (const core::Status kept = replaceFileText(bad, text.value); !kept.ok()) return Result::failure(kept.error);
  if (const core::Status written = replaceFileText(file, repaired.text()); !written.ok()) return Result::failure(written.error);
  return Result::success(std::move(read.settings));
}

SettingsSettled settleSettings(const fs::path& file, bool createMissing, const RepairQuestion& ask) {
  SettingsSettled out;
  SettingsLoad load = loadSettingsFile(file, {.createMissing = createMissing, .addMissingKeys = createMissing});
  out.settings = load.settings;
  out.created = load.created;
  out.notes = std::move(load.notes);
  if (!load.problem) return out;
  if (!ask || load.unreadable) {   // a run that may not repair, or a file that cannot be read at all: the defaults, the file left alone
    out.notes.push_back(*load.problem + ": the defaults are used and the file is left as it is");
    return out;
  }
  if (!ask(*load.problem)) {
    out.end = SettleEnd::Declined;
    out.message = "kamata.ini was left as it is: " + *load.problem;
    return out;
  }
  const core::Outcome<PlayerSettings> repaired = repairSettingsFile(file);
  if (!repaired.ok()) {
    out.end = SettleEnd::RepairFailed;
    out.message = repaired.error;
    return out;
  }
  out.settings = repaired.value;
  out.repaired = true;
  return out;
}

core::Status writeSettings(const fs::path& file, const std::vector<SettingWrite>& writes) {
  std::error_code ec;
  if (!fs::exists(file, ec)) {
    if (const core::Outcome<bool> made = createFileOnly(file, defaultSettingsText()); !made.ok()) return core::failed(made.error);
  }
  const core::Outcome<std::string> text = readFileText(file);
  if (!text.ok()) return core::failed(text.error);
  std::vector<IniProblem> problems;
  IniDocument doc = IniDocument::parse(text.value, problems);
  for (const SettingWrite& write : writes) doc.set(write.section, write.key, write.value);
  return replaceFileText(file, doc.text());
}

core::Status writeSetting(const fs::path& file, std::string_view section, std::string_view key, std::string_view value) {
  return writeSettings(file, {{std::string(section), std::string(key), std::string(value)}});
}

fs::path resolveSettingPath(const fs::path& base, const std::string& path) {
  if (path.empty()) return {};
  const fs::path p = pathFromUtf8(path);
  return p.is_absolute() ? p : base / p;
}

}  // namespace kamata::host
