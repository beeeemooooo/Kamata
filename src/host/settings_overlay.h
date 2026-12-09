#pragma once
// The settings menu as the run has it (ours, docs/SETTINGS_PLAN.md 2.2, pieces S3 and S4): opened by Select or F1 anywhere, the game held while it is up (`RunHold`, the Menu reason), its presses worked by the menu's state
// machine (host/settings_menu.h), each change applied through `LiveSettings` at once or marked "after restart" (host/settings_apply.h), and everything written to kamata.ini once, when the menu closes. The host's event pump
// feeds it presses (`LoopHost::pump`, before the loop reads the hold, so the press that opens the menu never reaches a tick) and the live run draws `view()` over every picture while it is open.
//
// Thread contract: the loop's thread only (run_hold.h).
#include <cstdint>
#include <filesystem>
#include <string>

#include "host/live_settings.h"
#include "host/overlay_keys.h"
#include "host/run_hold.h"
#include "host/settings_apply.h"
#include "host/settings_menu.h"

namespace kamata::host {

struct SettingsOverlayInit {
  SettingsMenuInit menu;
  RunHold* hold = nullptr;          // the run's switch: the menu holds it while open
  LiveSettings* live = nullptr;     // what changes live (null: every change takes a restart)
  std::filesystem::path iniFile;    // where the menu's changes are written when it closes (empty: nothing is written, so nothing lasts beyond the run, and a first-start menu would open again every run: the entry point gives an empty path only in a run nobody plays)
  RunPacing pacing;                 // the rate and VRR the run has
  bool firstStart = false;          // `settings_shown` is not true: the menu opens by itself once (`firstStartPending`), and its first close writes `settings_shown = true`; once opened it does not open again in this run, with a file or without
};

class SettingsOverlay {
 public:
  explicit SettingsOverlay(SettingsOverlayInit init);

  bool open() const { return open_; }
  // The first start's automatic opening has not happened yet: the live run opens the menu (`openNow`) at the first picture after the menu's pictures are ready.
  bool firstStartPending() const { return firstStartPending_; }
  // Opens the menu on its first page and holds the run. Nothing when it is open already.
  void openNow();
  // One press from the window. Select opens a closed menu; any other press is for an open one and is dropped otherwise. Back and Select close it: the changes are written, the run is let go.
  void press(OverlayKey key);
  // A wheel button (joystick index 0..127) while the menu is open: the row that is waiting for one takes it and is
  // applied as a change. Ignored when no row is waiting.
  void wheelButton(int index);
  // The run ends with the menu up (the window was closed): it closes as Back would, so what the player changed is written and the first start is recorded.
  void closeIfOpen();
  // The menu closed since the last call: the host masks the buttons still down (`ControlSwallow`), so the press that closed it is not the game's.
  bool takeClosed();

  // The page on the screen (valid while `open`), and a number that changes whenever it does.
  const ui::pc_settings::PageView& view() const { return view_; }
  std::uint64_t revision() const { return menu_.revision(); }

 private:
  void closeMenu();
  void apply(std::size_t row);
  void refreshView();

  SettingsMenu menu_;
  RunHold* hold_;
  LiveSettings* live_;
  std::filesystem::path iniFile_;
  RunPacing pacing_;
  bool markShown_;
  bool firstStartPending_;
  bool open_ = false, closed_ = false;
  std::string writeProblem_;   // why the last close could not write kamata.ini (shown on the next opening); empty when it wrote or had nothing to write
  ui::pc_settings::PageView view_;
};

}  // namespace kamata::host
