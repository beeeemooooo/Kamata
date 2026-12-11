#pragma once
// The settings menu's rows as data (S2 of docs/SETTINGS_PLAN.md): for each setting the menu shows, its page, label, one-line description, the values it offers (as written in kamata.ini, with the label of
// each), when a change takes effect, and whether it needs ray queries. No drawing and no file here. The rows are tied to host/settings_schema.h: every row names a schema key, every value a row offers
// is one that key reads, and `rowProblems` says where that is not so (a test runs it), so the menu and the file never disagree (rule R-3).
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kamata::host {

enum class SettingsPage : std::uint8_t { Display, Graphics, Controls, Wheel, Ffb, WheelButtons, Other };

// When a changed value takes effect.
enum class SettingWhen : std::uint8_t {
  Now,        // on the next picture
  NextRace,   // when the next race is made
  NextLoad,   // at the next load (a race or the menus)
  Restart,    // when Kamata is started again
};

// What the live run can do that it could not at S2's start. A row that is `Restart` today names the capability that would make it `Now`; the run says which it has (`LiveCapabilities`).
enum class LiveCapability : std::uint8_t { None, FullScreenMode, DisplayPacing, RumbleSwitch };
struct LiveCapabilities {
  bool fullScreenMode = false;   // `Window::setFullScreenMode` (S1): the full-screen resolution changes while running
  bool displayPacing = false;    // the rate and VRR change through `settleDisplayChange` (S1)
  bool rumbleSwitch = false;     // `rumbleSink` has a switch (S1)
};

// One value a row offers: `written` is the text kamata.ini holds, `label` what the menu shows.
struct SettingsValue {
  std::string written, label;
  bool onlyNvidia = false;   // offered, but not usable on another make of graphics card (DLAA)
};

// How a row's values come: a fixed list, a whole-number range, or a list only the running machine knows (`SuppliedValues`).
enum class SettingsValueKind : std::uint8_t { List, Range, Supplied };

enum class SettingsSupplier : std::uint8_t { None, FullScreenModes, Adapters };

struct SettingsRow {
  SettingsPage page = SettingsPage::Display;
  std::string_view section, key;   // the schema's
  std::string_view label;          // short, in plain ASCII ("Anti-aliasing")
  std::string_view description;    // one line for the information panel
  SettingsValueKind kind = SettingsValueKind::List;
  std::vector<SettingsValue> values;   // List
  // Range: whole numbers from `lowest` to `highest`, each written as its digits; `lowestLabel` (when not empty) is the label of `lowest`; `automaticWord` (when not empty) is one more value, written and
  // labelled as that word (threads: "auto").
  unsigned lowest = 0, highest = 0;
  std::string_view lowestLabel, automaticWord;
  SettingsSupplier supplier = SettingsSupplier::None;   // Supplied
  SettingWhen when = SettingWhen::Restart;               // today, with none of the live capabilities
  LiveCapability madeNowBy = LiveCapability::None;       // `when` becomes Now when the run has this
  bool needsRayQueries = false;                          // grey on a graphics card without them
  bool bindable = false;                                 // Confirm waits for a wheel button and binds its index (Buttons page)
};

// What only the running machine knows: the display's full-screen modes and the graphics adapters, in the order to show.
struct SuppliedValues {
  std::vector<std::pair<std::uint32_t, std::uint32_t>> fullScreenModes;   // width and height; "Desktop" is always offered first
  std::vector<std::string> adapterNames;                                  // "Automatic" is always offered first
  bool vendorUpscalers = true;                                            // DLAA and FSR exist in this build (the D3D12 one); false on the Mac: the Anti-aliasing row offers Off and TAA only
  bool tearing = true;                                                    // the swap chain can tear (D3D12 with a driver that allows it); false on the Mac: the VRR row offers Off, the Refresh row no Uncapped
};

// The menu's rows, in the order they are shown, page by page.
const std::vector<SettingsRow>& settingsRows();

// The values `row` offers on this machine: its list, its range written out, or the supplied ones. The first value of a supplied row is the schema's default.
std::vector<SettingsValue> settingsValues(const SettingsRow& row, const SuppliedValues& supplied);

// When a change to `row` takes effect with `live` as the run has it.
SettingWhen effectiveWhen(const SettingsRow& row, const LiveCapabilities& live);

// The keys that are in kamata.ini only, never in the menu: a wrong `disc` or `career` stops the game starting (which a menu inside it could not repair), and `settings_shown` is the menu's own memory, `check_updates` is a privacy choice that is made in the file, and `update_notified` is the launch's own memory.
struct FileOnlyKey {
  std::string_view section, key;
};
const std::vector<FileOnlyKey>& fileOnlySettings();

// Where the rows and the schema disagree, each as a sentence; empty when they agree: every schema key has a row or is file-only (and not both), every row names a schema key, each row's values read through
// that key's own parser, the schema's default is one of each list row's values, and no value is listed twice.
std::vector<std::string> rowProblems();

}  // namespace kamata::host
