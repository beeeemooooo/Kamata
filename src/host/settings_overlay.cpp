#include "host/settings_overlay.h"

#include <cstdio>

namespace kamata::host {

SettingsOverlay::SettingsOverlay(SettingsOverlayInit init)
    : menu_(std::move(init.menu)), hold_(init.hold), live_(init.live), iniFile_(std::move(init.iniFile)), pacing_(init.pacing), markShown_(init.firstStart), firstStartPending_(init.firstStart) {}

void SettingsOverlay::refreshView() { view_ = menu_.view(); }

void SettingsOverlay::openNow() {
  if (open_) return;
  open_ = true;
  firstStartPending_ = false;
  menu_.home();
  refreshView();
  if (!writeProblem_.empty()) view_.info = writeProblem_;   // until the cursor moves
  if (hold_ != nullptr) hold_->hold(RunHold::Reason::Menu);
}

void SettingsOverlay::press(OverlayKey key) {
  if (!open_) {
    if (key == OverlayKey::Select) openNow();
    return;
  }
  const SettingsMenu::Step step = menu_.press(key);
  if (step.action == SettingsMenu::Action::Changed) apply(step.row);
  if (step.action == SettingsMenu::Action::Close) closeMenu();
  else refreshView();
}

void SettingsOverlay::wheelButton(int index) {
  if (!open_ || !menu_.binding()) return;
  const SettingsMenu::Step step = menu_.bindWheelButton(index);
  if (step.action == SettingsMenu::Action::Changed) apply(step.row);
  refreshView();
}

void SettingsOverlay::apply(std::size_t row) {
  std::string report;
  const Applied applied = applyChange(live_, menu_.rowAt(row), menu_.textOf(row), menu_.setByCommandLine(row), pacing_, report);
  menu_.setApplied(row, applied);
  std::printf("settings: %s = %s: %s%s%s\n", std::string(menu_.rowAt(row).key).c_str(), menu_.textOf(row).c_str(), applied == Applied::Now ? "applied now" : "applies after a restart", report.empty() ? "" : " (", report.empty() ? "" : (report + ")").c_str());
}

// The changes are written once, while the run is still held, and then the run is let go. The write runs on the loop's thread and may block it for the busy-file retry (about 1.9 s when something has kamata.ini locked):
// the picture freezes for that long, which the owner accepts (a failed save is worse). A write that fails is said to the player on the menu's next opening (`writeProblem_`) as well as in the log.
void SettingsOverlay::closeMenu() {
  std::vector<SettingWrite> writes = menu_.changes();
  if (markShown_) writes.push_back({"kamata", "settings_shown", "true"});
  if (writes.empty() || iniFile_.empty()) {
    menu_.commit();
    markShown_ = false;
  } else if (const core::Status written = writeSettings(iniFile_, writes); written.ok()) {
    std::printf("settings: %zu values written to %s\n", writes.size(), iniFile_.string().c_str());
    menu_.commit();
    markShown_ = false;
    writeProblem_.clear();
  } else {   // kept in the menu and tried again at the next close
    std::printf("settings: the changes could not be written (%s)\n", written.error.c_str());
    writeProblem_ = "The last changes could not be saved to kamata.ini. They are kept and tried again when this closes.";   // short: the information panel holds two lines (the reason is in the log)
  }
  open_ = false;
  closed_ = true;
  if (hold_ != nullptr) hold_->release(RunHold::Reason::Menu);
}

void SettingsOverlay::closeIfOpen() {
  if (open_) closeMenu();
}

bool SettingsOverlay::takeClosed() {
  const bool closed = closed_;
  closed_ = false;
  return closed;
}

}  // namespace kamata::host
