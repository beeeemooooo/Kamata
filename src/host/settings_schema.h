#pragma once
// kamata.ini's schema (ours, the portable launch: docs/status/k8/portable-launch.md 2): which keys there are, how each value reads into `PlayerSettings`, and the text of a fresh file with a comment on
// every key. No file is opened here (host/settings_file.h does that).
#include <string>
#include <vector>

#include "host/ini_document.h"
#include "host/player_settings.h"

namespace kamata::host {

// The settings `doc` gives: a missing key keeps its default. A value that does not read is a problem with its line; a key no setting has is a warning (it is ignored).
struct SettingsRead {
  PlayerSettings settings;
  std::vector<IniProblem> problems;
  std::vector<IniProblem> warnings;
};
SettingsRead readPlayerSettings(const IniDocument& doc);

// `doc` with every line that does not read made good: a bad value set back to its key's default, a line that is not a setting made a comment; the good lines kept as they were. What a bad file
// is repaired to, once the player agreed.
IniDocument repairedSettings(std::string_view text);

// Adds to `doc` every key it lacks, at its default with its comment above it, at the end of its section (the section made at the end of the file when missing); the other lines stay as they were. A
// file an older Kamata made so shows the settings added since. Returns the keys added, in the schema's order.
std::vector<std::string> addMissingSettings(IniDocument& doc);

// The schema's keys, in its order (the one list of settings: the settings menu's rows are made from it, host/settings_rows.h), each with the value a fresh file writes.
struct SchemaKey {
  std::string_view section, key, defaultValue;
};
std::vector<SchemaKey> schemaKeys();

// Reads `value` as [section] `key` does into `into`: false with `why` set when the value does not read, or when the schema has no such key.
bool readSettingValue(std::string_view section, std::string_view key, const std::string& value, PlayerSettings& into, std::string& why);

// The text of a fresh `kamata.ini`: every key at its default, each with a comment saying what it does and which command-line switch wins over it.
std::string defaultSettingsText();

}  // namespace kamata::host
