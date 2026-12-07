#include "menu/walk_table.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace kamata::menutest {

bool loadWalk(const std::string& path, WalkFile& out, std::string& error, bool rowsOnly) {
  std::ifstream file(path);
  if (!file) {
    error = "cannot open " + path;
    return false;
  }
  out = WalkFile{};
  std::string line;
  int number = 0;
  bool recordOn = false;
  std::vector<std::uint32_t> pollSites;
  std::string cardFile;
  std::string card1File;
  std::string cardWritten;
  WalkRow::Scope scope;
  std::vector<std::uint32_t> helpers;
  bool raceAround = false;
  WalkRow::MenusReload menusReload;
  std::vector<WalkRow::UnloggedPoll> unloggedPolls;
  std::vector<std::uint32_t> librarySounds;
  WalkRow::RaceLoad raceLoad;
  while (std::getline(file, line)) {
    ++number;
    const std::size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    std::istringstream words(line);
    std::string key;
    if (!(words >> key)) continue;
    const std::string where = path + ":" + std::to_string(number) + ": ";
    if (key == "trace") {
      if (!(words >> out.trace)) {
        error = where + "trace needs a file name";
        return false;
      }
    } else if (key == "oracle-extra") {
      OracleExtra extra;
      std::string site;
      if (!(words >> extra.function >> site >> extra.keep)) {
        error = where + "oracle-extra needs a function, a site and a count";
        return false;
      }
      extra.site = static_cast<std::uint32_t>(std::strtoul(site.c_str(), nullptr, 16));
      out.extras.push_back(extra);
    } else if (key == "record") {
      std::string value;
      if (!(words >> value) || (value != "on" && value != "off")) {
        error = where + "record needs on or off";
        return false;
      }
      recordOn = value == "on";
    } else if (key == "polls") {
      pollSites.clear();
      std::string site;
      while (words >> site)
        if (site != "off") pollSites.push_back(static_cast<std::uint32_t>(std::strtoul(site.c_str(), nullptr, 16)));
    } else if (key == "scope") {
      std::string value;
      if (!(words >> value)) {
        error = where + "scope needs the entry, the end function and its site, or off";
        return false;
      }
      scope = WalkRow::Scope{};
      if (value != "off") {
        std::string endFunction, endSite;
        if (!(words >> endFunction >> endSite)) {
          error = where + "scope needs the entry, the end function and its site, or off";
          return false;
        }
        scope.entry = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 16));
        scope.endFunction = static_cast<std::uint32_t>(std::strtoul(endFunction.c_str(), nullptr, 16));
        scope.endSite = static_cast<std::uint32_t>(std::strtoul(endSite.c_str(), nullptr, 16));
        std::string tail;
        while (words >> tail) scope.tailSites.push_back(static_cast<std::uint32_t>(std::strtoul(tail.c_str(), nullptr, 16)));
      }
    } else if (key == "race-around") {   // K8 RP (walk_table.h)
      std::string value;
      if (!(words >> value) || (value != "on" && value != "off")) {
        error = where + "race-around needs on or off";
        return false;
      }
      raceAround = value == "on";
    } else if (key == "menus-reload") {   // K8 ending (walk_table.h)
      std::string value;
      menusReload = WalkRow::MenusReload{};
      if (!(words >> value)) {
        error = where + "menus-reload needs three ticks (the models' word, the line, the card status) or off";
        return false;
      }
      if (value != "off") {
        menusReload.models = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
        if (!(words >> menusReload.line >> menusReload.card) || !menusReload.on()) {
          error = where + "menus-reload needs three ticks (the models' word, the line, the card status) or off";
          return false;
        }
        if (menusReload.models > menusReload.line || menusReload.line > menusReload.card) {
          error = where + "menus-reload ticks must be ordered: models <= line <= card";
          return false;
        }
      }
    } else if (key == "unlogged-poll") {   // K8 ending (walk_table.h)
      unloggedPolls.clear();
      std::string pair;
      bool any = false;
      while (words >> pair) {
        any = true;
        if (pair == "off") continue;
        const std::size_t at = pair.find('@');
        if (at == std::string::npos || at == 0 || at + 1 >= pair.size()) {
          error = where + "unlogged-poll needs function@site pairs (hex) or off";
          return false;
        }
        WalkRow::UnloggedPoll poll;
        poll.function = static_cast<std::uint32_t>(std::strtoul(pair.substr(0, at).c_str(), nullptr, 16));
        poll.site = static_cast<std::uint32_t>(std::strtoul(pair.substr(at + 1).c_str(), nullptr, 16));
        if (poll.function == 0 || poll.site == 0) {
          error = where + "unlogged-poll needs function@site pairs (hex) or off";
          return false;
        }
        unloggedPolls.push_back(poll);
      }
      if (!any) {
        error = where + "unlogged-poll needs function@site pairs (hex) or off";
        return false;
      }
    } else if (key == "library-sound") {   // D1773 (walk_table.h)
      librarySounds.clear();
      std::string site;
      while (words >> site)
        if (site != "off") librarySounds.push_back(static_cast<std::uint32_t>(std::strtoul(site.c_str(), nullptr, 16)));
    } else if (key == "race-load") {   // D1773 (walk_table.h)
      raceLoad = WalkRow::RaceLoad{};
      std::string value;
      if (!(words >> value)) {
        error = where + "race-load needs the poll's site, the screen's first and end addresses and the kept sites, or off";
        return false;
      }
      if (value != "off") {
        std::string first, end;
        if (!(words >> first >> end)) {
          error = where + "race-load needs the poll's site, the screen's first and end addresses and the kept sites, or off";
          return false;
        }
        raceLoad.site = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 16));
        raceLoad.first = static_cast<std::uint32_t>(std::strtoul(first.c_str(), nullptr, 16));
        raceLoad.end = static_cast<std::uint32_t>(std::strtoul(end.c_str(), nullptr, 16));
        std::string keep;
        while (words >> keep) raceLoad.keepSites.push_back(static_cast<std::uint32_t>(std::strtoul(keep.c_str(), nullptr, 16)));
        if (!raceLoad.on() || raceLoad.end <= raceLoad.first) {
          error = where + "race-load needs a site and first < end";
          return false;
        }
      }
    } else if (key == "race-load-writes") {   // D1773 (walk_table.h): after the `race-load` line
      std::string value;
      if (!(words >> value)) {
        error = where + "race-load-writes needs three ticks (the colour table's, the models' word's, the line's) or off";
        return false;
      }
      if (value == "off") {
        raceLoad.coloursFrom = raceLoad.modelsFrom = raceLoad.lineFrom = 0;
      } else {
        raceLoad.coloursFrom = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
        if (!(words >> raceLoad.modelsFrom >> raceLoad.lineFrom) || !raceLoad.on()) {
          error = where + "race-load-writes needs three ticks after a race-load line";
          return false;
        }
      }
    } else if (key == "helpers") {
      helpers.clear();
      std::string site;
      while (words >> site)
        if (site != "off") helpers.push_back(static_cast<std::uint32_t>(std::strtoul(site.c_str(), nullptr, 16)));
    } else if (key == "card") {
      std::string value;
      if (!(words >> value)) {
        error = where + "card needs a file or off";
        return false;
      }
      cardFile = value == "off" ? std::string() : value;
    } else if (key == "card1") {   // D2009: port 1's card (walk_table.h)
      std::string value;
      if (!(words >> value)) {
        error = where + "card1 needs a file, empty or off";
        return false;
      }
      card1File = value == "off" ? std::string() : value;
    } else if (key == "card-written") {   // K8 U3a: the oracle's card data file at the walk's end, under KAMATA_MENU_TRACES (walk_table.h)
      std::string value;
      if (!(words >> value)) {
        error = where + "card-written needs a file or off";
        return false;
      }
      cardWritten = value == "off" ? std::string() : value;
    } else if (key == "row") {
      WalkRow row;
      if (!(words >> row.screen >> row.from >> row.to) || row.to < row.from) {
        error = where + "row needs a screen and a first and a last tick";
        return false;
      }
      row.record = recordOn;
      row.pollSites = pollSites;
      row.card = cardFile;
      row.card1 = card1File;
      row.cardWritten = cardWritten;
      row.scope = scope;
      row.helpers = helpers;
      row.raceAround = raceAround;
      row.menusReload = menusReload;
      row.unloggedPolls = unloggedPolls;
      row.librarySounds = librarySounds;
      row.raceLoad = raceLoad;
      out.rows.push_back(row);
    } else {
      error = where + "unknown key " + key;
      return false;
    }
  }
  if (!rowsOnly && out.trace.empty()) {
    error = path + ": no trace line";
    return false;
  }
  return true;
}

bool loadWalkTable(const std::string& walksDir, const std::string& walk, WalkFile& out, std::string& error) {
  if (!loadWalk(walksDir + "/" + walk + ".txt", out, error, false)) return false;
  // One file of rows per screen in `<walk>.d/`, so two screen writers never edit neighbouring lines of one file.
  const std::filesystem::path folder = std::filesystem::path(walksDir) / (walk + ".d");
  std::error_code ignored;
  if (!std::filesystem::is_directory(folder, ignored)) return true;
  std::vector<std::filesystem::path> files;
  for (const auto& entry : std::filesystem::directory_iterator(folder, ignored))
    if (entry.path().extension() == ".txt") files.push_back(entry.path());
  std::sort(files.begin(), files.end());
  for (const std::filesystem::path& file : files) {
    WalkFile part;
    if (!loadWalk(file.string(), part, error, true)) return false;
    if (!part.extras.empty() || !part.trace.empty()) {
      error = file.string() + ": a rows file holds rows only";
      return false;
    }
    out.rows.insert(out.rows.end(), part.rows.begin(), part.rows.end());
  }
  return true;
}

}  // namespace kamata::menutest
