#pragma once
// The settings menu's state machine (ours, docs/SETTINGS_PLAN.md 2.2, piece S3): which page and row the cursor is on, which value each row has, what the player has changed, and the page as plain data for the drawing
// (`ui::pc_settings::PageView`). It reads presses (`OverlayKey`) and nothing else: no window, no file, no run. What a change does to the running game and to kamata.ini is the overlay's (host/settings_overlay.h), which
// tells this machine how each change ended (`setApplied`).
//
// The rows are S2's (`settingsRows`); the value each row starts with is the text kamata.ini holds for its key, matched to the values the row offers (a text that matches none is shown as written until the player changes it).
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "host/ini_document.h"
#include "host/options.h"
#include "host/overlay_keys.h"
#include "host/settings_file.h"
#include "host/settings_rows.h"
#include "ui/pc_settings/page.h"

namespace kamata::host {

// How a change ended: it is in force now (`Now`), or it waits for Kamata to be started again (`AfterRestart`).
enum class Applied : std::uint8_t { Now, AfterRestart };

// "section.key", the name the menu keeps a setting by.
std::string settingName(std::string_view section, std::string_view key);

// The ini's text of every schema key: what `doc` holds, else the key's default.
std::map<std::string, std::string> writtenValuesOf(const IniDocument& doc);
// The same with every key at its default (a run with no file).
std::map<std::string, std::string> defaultWrittenValues();
// The settings (by `settingName`) that the command line gave in this run: the switch wins over the file for the run.
std::vector<std::string> settingsGivenOnCommandLine(const GivenOnCommandLine& given);

// The menu's launch in a run played by hand: the file `iniFile` read (a file that does not read gives the defaults; the entry point has repaired or refused it by then), `settingsShown` from it, the command line's switches
// from `given`. The entry point puts the result in `RaceOptions::settingsMenu`.
RaceOptions::SettingsMenuSetup settingsMenuSetupOf(const std::filesystem::path& iniFile, bool settingsShown, const GivenOnCommandLine& given);

struct SettingsMenuInit {
  SuppliedValues supplied;                       // the display's modes and the adapters, when the run knows them
  bool rayQueries = true;                        // the graphics card has ray queries: the rows that need them are grey without
  std::map<std::string, std::string> written;    // `settingName` -> the text kamata.ini holds (a key not here has its default)
  std::vector<std::string> byCommandLine;        // `settingName`s a command-line switch sets in this run
};

class SettingsMenu {
 public:
  explicit SettingsMenu(SettingsMenuInit init);

  enum class Action : std::uint8_t { None, Changed, Close };
  struct Step {
    Action action = Action::None;
    std::size_t row = 0;   // `Changed`: the row, as `rowAt` numbers it
  };
  // One press. Select and Back (the menu's top level has nothing under it) close; Up and Down move over the page's rows, PagePrevious and PageNext turn the page, Left, Right and Confirm change the row's value.
  Step press(OverlayKey key);

  // The rows in the order of `settingsRows()`, each with the text of its chosen value (as kamata.ini would hold it) and whether it is set by the command line.
  std::size_t rowCount() const { return rows_.size(); }
  const SettingsRow& rowAt(std::size_t row) const { return *rows_[row].row; }
  const std::string& textOf(std::size_t row) const { return rows_[row].text; }
  bool setByCommandLine(std::size_t row) const { return rows_[row].commandLine; }

  // How the change of `row` ended (called after a `Changed`).
  void setApplied(std::size_t row, Applied applied) {
    if (applied == Applied::Now) rows_[row].runChosen = rows_[row].chosen;   // the run has the value now; otherwise the row says "after restart" while it differs from the run's
    ++revision_;
  }

  // A bindable row (a wheel button) is waiting for a press: Confirm on it started the wait, the view says so, and
  // `bindWheelButton` sets the index. Back or Select cancels it.
  bool binding() const { return binding_ >= 0; }
  // The wheel button `index` (0..127) as the waiting row's value; the row it changed, or none.
  Step bindWheelButton(int index);

  // The page on the screen.
  ui::pc_settings::PageView view() const;
  // Counts every change of what `view()` shows; the drawing builds its picture again when it moved.
  std::uint64_t revision() const { return revision_; }

  // The values the player changed, as kamata.ini is to hold them; empty when nothing differs from what the menu opened with.
  std::vector<SettingWrite> changes() const;
  // What is shown is what the file now holds: changes are counted from here.
  void commit();

  // The cursor to the first row of the first page, as when the menu is opened.
  void home();

 private:
  struct RowState {
    const SettingsRow* row = nullptr;
    std::vector<SettingsValue> values;
    int chosen = -1, initialChosen = -1;   // the index of the chosen value (-1: the text matches none), and the one the file holds (the baseline of `changes`)
    int runChosen = -1;                   // the one the running game has: it differs from `chosen` while a change waits for a restart
    std::string text, initialText;        // the chosen value as written, or the file's own text while nothing is chosen
    bool commandLine = false;
    bool disabled = false;                // needs ray queries and the card has none
  };

  std::vector<std::size_t> rowsOfPage(std::size_t page) const;
  Step change(std::size_t row, int by, bool wrap);
  void turnPage(int by);
  void moveCursor(int by);
  ui::pc_settings::PageRow pageRow(const RowState& state) const;

  std::vector<RowState> rows_;
  std::size_t page_ = 0, cursor_ = 0;   // the page, and the cursor's place among its rows
  int binding_ = -1;                    // the row waiting for a wheel button, -1 none
  std::uint64_t revision_ = 1;
};

}  // namespace kamata::host
