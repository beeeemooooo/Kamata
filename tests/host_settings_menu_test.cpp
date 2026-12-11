// The settings menu with no window, no device and no disc (settings plan S3 and S4): its state machine over the rows (pages, cursor, values, what changed, the notes), how a change reaches the running game or
// waits for a restart (`applyChange` over a fake `LiveSettings`), the overlay that holds the run while it is open and writes kamata.ini once when it closes (comments and CRLF kept), the buttons a closing press
// must not leave to the game, the developer's script, `writeSettings`, and the page's calls.
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "check.h"
#include "host/control_swallow.h"
#include "host/menu_script.h"
#include "host/run_hold.h"
#include "host/settings_apply.h"
#include "host/settings_file.h"
#include "host/settings_menu.h"
#include "host/settings_overlay.h"
#include "ui/pc_settings/page.h"

int g_failures = 0;

namespace {

using namespace kamata::host;
namespace fs = std::filesystem;

std::string readAll(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

void writeAll(const fs::path& file, const std::string& text) {
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  out << text;
}

// A fake run: records what the menu asked of it, and refuses what `refuse` names.
class FakeLive final : public LiveSettings {
 public:
  std::vector<std::string> calls;
  std::string refuse;   // the call name that fails

  kamata::core::Status setPacing(RateChoice rate, bool variableRefresh) override {
    calls.push_back(std::string("pacing ") + (rate.isUncapped() ? "uncapped" : std::to_string(rate.hertz)) + (variableRefresh ? " vrr" : ""));
    return result("pacing");
  }
  kamata::core::Status setFullScreen(bool on) override {
    calls.push_back(on ? "fullscreen on" : "fullscreen off");
    return result("fullscreen");
  }
  kamata::core::Status setWindowSize(std::uint32_t width, std::uint32_t height) override {
    calls.push_back("size " + std::to_string(width) + "x" + std::to_string(height));
    return result("size");
  }
  kamata::core::Status setPadLayout(PadLayout) override {
    calls.push_back("padlayout");
    return result("padlayout");
  }
  kamata::core::Status setWheelButton(std::size_t place, int index) override {
    calls.push_back("wheelbutton " + std::to_string(place) + " " + std::to_string(index));
    return result("wheelbutton");
  }
  std::string setFullScreenMode(FullScreenMode) override {
    calls.push_back("mode");
    return {};
  }
  kamata::core::Status setRumble(bool on) override {
    calls.push_back(on ? "rumble on" : "rumble off");
    return result("rumble");
  }
  kamata::core::Status setGraphicsChoice(GraphicsChoice which, bool on) override {
    calls.push_back(std::string("graphics ") + (which == GraphicsChoice::TextureFiltering ? "filtering" : which == GraphicsChoice::TextureCompression ? "compression" : which == GraphicsChoice::RayShadows ? "shadows" : which == GraphicsChoice::RayReflections ? "reflections" : "lighting") + (on ? " on" : " off"));
    return result("graphics");
  }
  kamata::core::Status setExtraChaseCamera(bool on) override {
    calls.push_back(on ? "extra chase on" : "extra chase off");
    return result("extrachase");
  }

 private:
  kamata::core::Status result(const char* name) const { return refuse == name ? kamata::core::failed("refused") : kamata::core::done(); }
};

// Puts the menu's cursor on the row with `key` and returns its index, or -1.
int cursorTo(SettingsMenu& menu, std::string_view key) {
  menu.home();
  for (int page = 0; page < 8; ++page) {
    const std::size_t rows = menu.view().rows.size();
    for (std::size_t i = 0; i < rows; ++i) {
      for (std::size_t row = 0; row < menu.rowCount(); ++row) {
        if (menu.rowAt(row).key == key && menu.rowAt(row).label == menu.view().rows[static_cast<std::size_t>(menu.view().selected)].label) return static_cast<int>(row);
      }
      menu.press(OverlayKey::Down);
    }
    menu.press(OverlayKey::PageNext);
  }
  return -1;
}

SettingsMenuInit plainInit() {
  SettingsMenuInit init;
  init.written = defaultWrittenValues();
  return init;
}

void testMenuStateMachine() {
  SettingsMenu menu(plainInit());
  const auto first = menu.view();
  CHECK(first.title == "PC SETTINGS" && first.tabs.size() == 7 && first.tab == 0 && first.selected == 0 && !first.rows.empty() && !first.info.empty());
  const std::uint64_t before = menu.revision();
  menu.press(OverlayKey::Down);
  CHECK(menu.view().selected == 1 && menu.revision() > before);
  menu.press(OverlayKey::Up);
  menu.press(OverlayKey::Up);   // wraps to the last row of the page
  CHECK(menu.view().selected == static_cast<int>(first.rows.size()) - 1);
  menu.press(OverlayKey::PageNext);
  CHECK(menu.view().tab == 1 && menu.view().selected == 0);
  menu.press(OverlayKey::PagePrevious);
  menu.press(OverlayKey::PagePrevious);
  CHECK(menu.view().tab == 6);   // the pages wrap

  CHECK(menu.press(OverlayKey::Back).action == SettingsMenu::Action::Close);
  CHECK(menu.press(OverlayKey::Select).action == SettingsMenu::Action::Close);
  CHECK(menu.changes().empty());

  // A value changes with Left, Right and Confirm; Right stops at the last value, Confirm wraps.
  const int rumble = cursorTo(menu, "rumble");
  CHECK(rumble >= 0 && menu.textOf(static_cast<std::size_t>(rumble)) == "true");
  CHECK(menu.press(OverlayKey::Right).action == SettingsMenu::Action::Changed && menu.textOf(static_cast<std::size_t>(rumble)) == "false");
  CHECK(menu.press(OverlayKey::Right).action == SettingsMenu::Action::None);
  CHECK(menu.changes().size() == 1 && menu.changes()[0].key == "rumble" && menu.changes()[0].section == "controls" && menu.changes()[0].value == "false");
  CHECK(menu.press(OverlayKey::Confirm).action == SettingsMenu::Action::Changed && menu.textOf(static_cast<std::size_t>(rumble)) == "true");
  CHECK(menu.changes().empty());   // back to what the file holds: nothing to write
  CHECK(menu.press(OverlayKey::Left).action == SettingsMenu::Action::None);   // already the first value
  menu.press(OverlayKey::Right);
  menu.commit();
  CHECK(menu.changes().empty());   // what is shown is what the file now holds
  menu.press(OverlayKey::Left);
  CHECK(menu.changes().size() == 1 && menu.changes()[0].value == "true");   // counted from the commit
}

void testMenuNotesAndOddValues() {
  SettingsMenuInit init = plainInit();
  init.written["display.rate"] = "100";            // not one of the row's values
  init.written["controls.rumble"] = "YES";         // another spelling of a value the row has
  init.byCommandLine = {"display.vrr"};
  init.rayQueries = false;
  SettingsMenu menu(init);
  const int rate = cursorTo(menu, "rate");
  CHECK(rate >= 0 && menu.view().rows[static_cast<std::size_t>(menu.view().selected)].chosen == -1 && menu.view().rows[static_cast<std::size_t>(menu.view().selected)].custom == "100");
  CHECK(menu.changes().empty());   // an odd value is not rewritten until the player changes it
  const int rumble = cursorTo(menu, "rumble");
  CHECK(rumble >= 0 && menu.view().rows[static_cast<std::size_t>(menu.view().selected)].chosen == 0);   // "YES" is the row's "true"
  const int vrr = cursorTo(menu, "vrr");
  CHECK(vrr >= 0 && menu.setByCommandLine(static_cast<std::size_t>(vrr)) && menu.view().rows[static_cast<std::size_t>(menu.view().selected)].note == "set by the command line");

  // A row that needs ray queries is grey and cannot be changed on a card without them.
  const int shadows = cursorTo(menu, "ray_shadows");
  CHECK(shadows >= 0 && menu.view().rows[static_cast<std::size_t>(menu.view().selected)].greyed);
  CHECK(menu.press(OverlayKey::Confirm).action == SettingsMenu::Action::None && menu.changes().empty());
  CHECK(menu.view().info.find("ray queries") != std::string::npos);

  // A change that waits for a restart is noted until the run has it.
  SettingsMenu again(plainInit());
  const int row = cursorTo(again, "vrr");
  const auto step = again.press(OverlayKey::Confirm);
  CHECK(step.action == SettingsMenu::Action::Changed && static_cast<int>(step.row) == row);
  CHECK(again.view().rows[static_cast<std::size_t>(again.view().selected)].note == "after restart");
  again.setApplied(step.row, Applied::Now);
  CHECK(again.view().rows[static_cast<std::size_t>(again.view().selected)].note.empty());

  // The draw distance is a slider.
  SettingsMenu sliders(plainInit());
  cursorTo(sliders, "draw_distance");
  CHECK(sliders.view().rows[static_cast<std::size_t>(sliders.view().selected)].slider);
}

void testApplyChange() {
  SettingsMenu menu(plainInit());
  FakeLive live;
  RunPacing pacing;
  std::string report;
  const auto applyKey = [&](std::string_view key, const std::string& value, bool byCommandLine = false) {
    const int row = cursorTo(menu, key);
    return applyChange(&live, menu.rowAt(static_cast<std::size_t>(row)), value, byCommandLine, pacing, report);
  };
  CHECK(applyKey("fullscreen", "false") == Applied::Now && live.calls.back() == "fullscreen off");
  CHECK(applyKey("window_size", "1600x900") == Applied::Now && live.calls.back() == "size 1600x900");
  CHECK(applyKey("pad_layout", "analog") == Applied::Now && live.calls.back() == "padlayout");
  CHECK(applyKey("rumble", "false") == Applied::Now && live.calls.back() == "rumble off");
  CHECK(applyKey("extra_chase_camera", "true") == Applied::Now && live.calls.back() == "extra chase on");   // the races loaded from now on
  // The graphics choices made at a race's load are in force for the next race (the call reaches the player's next loads), each with its own value; the report says so.
  CHECK(applyKey("texture_filtering", "off") == Applied::Now && live.calls.back() == "graphics filtering off" && report == "from the next race");
  CHECK(applyKey("texture_filtering", "on") == Applied::Now && live.calls.back() == "graphics filtering on");
  CHECK(applyKey("texture_compression", "off") == Applied::Now && live.calls.back() == "graphics compression off" && report == "from the next race");
  CHECK(applyKey("texture_compression", "on") == Applied::Now && live.calls.back() == "graphics compression on");
  CHECK(applyKey("ray_shadows", "on") == Applied::Now && live.calls.back() == "graphics shadows on");
  CHECK(applyKey("ray_reflections", "on") == Applied::Now && live.calls.back() == "graphics reflections on");
  CHECK(applyKey("lighting", "rt") == Applied::Now && live.calls.back() == "graphics lighting on" && applyKey("lighting", "game") == Applied::Now && live.calls.back() == "graphics lighting off");
  live.refuse = "graphics";
  CHECK(applyKey("texture_filtering", "off") == Applied::AfterRestart && report == "refused");   // a run with no player's races
  live.refuse.clear();
  CHECK(applyKey("rate", "120") == Applied::Now && live.calls.back() == "pacing 120" && pacing.rate.hertz == 120);
  const std::size_t calls = live.calls.size();
  CHECK(applyKey("rate", "uncapped") == Applied::AfterRestart && live.calls.size() == calls && !report.empty());   // uncapped is saved and takes a restart: no call
  CHECK(applyKey("vrr", "false") == Applied::AfterRestart && live.calls.size() == calls);
  CHECK(applyKey("anti_aliasing", "off") == Applied::AfterRestart && live.calls.size() == calls);
  CHECK(applyKey("draw_distance", "4") == Applied::AfterRestart && live.calls.size() == calls);
  live.refuse = "rumble";
  CHECK(applyKey("rumble", "true") == Applied::AfterRestart && report == "refused");   // a refused call: a restart, and why
  CHECK(applyKey("fullscreen", "true", true) == Applied::AfterRestart && live.calls.back() == "rumble on");   // the command line wins: no call
  const int row = cursorTo(menu, "fullscreen");
  CHECK(applyChange(nullptr, menu.rowAt(static_cast<std::size_t>(row)), "true", false, pacing, report) == Applied::AfterRestart);   // no run to change
}

// The overlay over a kamata.ini in `folder`.
struct OverlayRig {
  RunHold hold;
  FakeLive live;
  fs::path ini;
  std::unique_ptr<SettingsOverlay> overlay;
  OverlayRig(const fs::path& folder, const std::string& text, bool firstStart, bool withFile = true) {
    ini = folder / "kamata.ini";
    if (withFile) writeAll(ini, text);
    SettingsOverlayInit init;
    init.menu = plainInit();
    init.hold = &hold;
    init.live = &live;
    init.iniFile = ini;
    init.firstStart = firstStart;
    overlay = std::make_unique<SettingsOverlay>(std::move(init));
  }
};

void testOverlayOpensHoldsAndWrites(const fs::path& work) {
  const fs::path folder = work / "overlay";
  fs::remove_all(folder);
  fs::create_directories(folder);
  const std::string original = "; kept\r\n[controls]\r\n; the rumble\r\nrumble = true\r\n\r\n[display]\r\nrate = 0\r\n";
  OverlayRig rig(folder, original, false);
  SettingsOverlay& overlay = *rig.overlay;
  CHECK(!overlay.open() && !rig.hold.held());
  overlay.press(OverlayKey::Down);   // a press for an open menu, with none open: dropped
  CHECK(!overlay.open() && !rig.hold.held());
  overlay.press(OverlayKey::Select);
  CHECK(overlay.open() && rig.hold.held(RunHold::Reason::Menu) && !rig.hold.held(RunHold::Reason::Developer));
  CHECK(overlay.view().tab == 0 && overlay.view().selected == 0);
  const std::uint64_t revision = overlay.revision();
  overlay.press(OverlayKey::Down);
  CHECK(overlay.revision() > revision);

  // Rumble off: applied now, shown, and not yet in the file (it is written when the menu closes).
  overlay.press(OverlayKey::PageNext);
  overlay.press(OverlayKey::PageNext);   // Controls
  CHECK(overlay.view().tab == 2);
  overlay.press(OverlayKey::Confirm);    // Rumble: first row of the page
  CHECK(!rig.live.calls.empty() && rig.live.calls.back() == "rumble off");
  CHECK(readAll(rig.ini) == original);
  overlay.press(OverlayKey::Back);
  CHECK(!overlay.open() && !rig.hold.held() && overlay.takeClosed() && !overlay.takeClosed());
  const std::string written = readAll(rig.ini);
  CHECK(written.find("rumble = false") != std::string::npos && written.find("; the rumble\r\n") != std::string::npos && written.find("; kept\r\n") != std::string::npos && written.find("rate = 0\r\n") != std::string::npos);
  for (std::size_t at = written.find('\n'); at != std::string::npos; at = written.find('\n', at + 1)) CHECK(at > 0 && written[at - 1] == '\r');

  // A second opening and closing with nothing changed writes nothing.
  writeAll(rig.ini, original);
  overlay.press(OverlayKey::Select);
  overlay.press(OverlayKey::Select);   // Select closes too
  CHECK(!overlay.open() && readAll(rig.ini) == original);
}

// The overlay's hand-off of a wheel button: the Buttons page learns it, marks the change for a restart, and the
// close writes the action's key.
void testOverlayWheelBinding(const fs::path& work) {
  const fs::path folder = work / "binding";
  fs::remove_all(folder);
  fs::create_directories(folder);
  const std::string original = "; kept\r\n[controls]\r\nrumble = true\r\n";
  OverlayRig rig(folder, original, false);
  SettingsOverlay& overlay = *rig.overlay;
  overlay.press(OverlayKey::Select);
  for (int page = 0; page < 5; ++page) overlay.press(OverlayKey::PageNext);   // Buttons
  CHECK(overlay.view().tab == 5 && overlay.view().rows[0].label == "Start");
  overlay.press(OverlayKey::Confirm);   // wait for a wheel button
  CHECK(overlay.view().info.find("wheel button") != std::string::npos);
  overlay.wheelButton(6);
  CHECK(!rig.live.calls.empty() && rig.live.calls.back() == "wheelbutton 0 6");   // applied at once
  CHECK(overlay.view().rows[0].note.empty());
  overlay.press(OverlayKey::Back);
  CHECK(readAll(rig.ini).find("wheel_button_start = 6") != std::string::npos);
}

void testOverlayFirstStartAndFailedWrite(const fs::path& work) {
  const fs::path folder = work / "first";
  fs::remove_all(folder);
  fs::create_directories(folder);
  OverlayRig rig(folder, "[kamata]\r\nsettings_shown = false\r\n", true);
  SettingsOverlay& overlay = *rig.overlay;
  CHECK(overlay.firstStartPending() && !overlay.open());
  overlay.openNow();
  CHECK(overlay.open() && !overlay.firstStartPending() && rig.hold.held());
  overlay.press(OverlayKey::Back);
  CHECK(readAll(rig.ini).find("settings_shown = true") != std::string::npos);   // the first close records that it was shown, with nothing else changed

  // A file that cannot be written: the change is kept in the menu and tried again at the next close.
  const fs::path blocked = work / "blocked";
  fs::remove_all(blocked);
  fs::create_directories(blocked / "kamata.ini");   // a folder where the file should be: the replace fails
  RunHold hold;
  SettingsOverlayInit init;
  init.menu = plainInit();
  init.hold = &hold;
  init.iniFile = blocked / "kamata.ini";
  SettingsOverlay failing(std::move(init));
  failing.press(OverlayKey::Select);
  failing.press(OverlayKey::PageNext);
  failing.press(OverlayKey::PageNext);
  failing.press(OverlayKey::Confirm);
  failing.press(OverlayKey::Back);
  CHECK(!failing.open() && !hold.held());   // the run is let go all the same
  failing.press(OverlayKey::Select);
  CHECK(failing.view().info.find("could not be saved") != std::string::npos);   // the player is told on the next opening
  fs::remove_all(blocked / "kamata.ini");
  failing.press(OverlayKey::Back);
  CHECK(fs::exists(blocked / "kamata.ini") && readAll(blocked / "kamata.ini").find("rumble = false") != std::string::npos);   // the kept change is written at the next close

  // No file named: nothing is written and nothing fails.
  RunHold none;
  SettingsOverlayInit bare;
  bare.menu = plainInit();
  bare.hold = &none;
  SettingsOverlay bareOverlay(std::move(bare));
  bareOverlay.press(OverlayKey::Select);
  CHECK(none.held());
  bareOverlay.press(OverlayKey::Back);
  CHECK(!none.held());
}

void testHoldersAreSeparate() {
  RunHold hold;
  hold.hold(RunHold::Reason::Developer);
  SettingsOverlayInit init;
  init.menu = plainInit();
  init.hold = &hold;
  SettingsOverlay overlay(std::move(init));
  overlay.press(OverlayKey::Select);
  overlay.press(OverlayKey::Back);
  CHECK(hold.held(RunHold::Reason::Developer) && !hold.held(RunHold::Reason::Menu));   // the menu's release does not let go of the developer's hold
}

// The run ends (the window is closed) with the menu up: the end is a close, and what was changed is written.
void testCloseAtEndOfRun(const fs::path& work) {
  const fs::path folder = work / "end";
  fs::remove_all(folder);
  fs::create_directories(folder);
  OverlayRig rig(folder, "[controls]\r\nrumble = true\r\n", true);
  rig.overlay->closeIfOpen();   // not open: nothing happens
  CHECK(readAll(rig.ini) == "[controls]\r\nrumble = true\r\n" && !rig.overlay->takeClosed());
  rig.overlay->openNow();
  rig.overlay->press(OverlayKey::PageNext);
  rig.overlay->press(OverlayKey::PageNext);
  rig.overlay->press(OverlayKey::Confirm);   // Rumble off
  rig.overlay->closeIfOpen();
  const std::string written = readAll(rig.ini);
  CHECK(!rig.overlay->open() && !rig.hold.held() && written.find("rumble = false") != std::string::npos && written.find("settings_shown = true") != std::string::npos);
}

void testControlSwallow() {
  ControlSwallow swallow;
  kamata::host::ControlState raw;
  raw.confirm = true;
  raw.escape = true;
  raw.left = true;
  CHECK(swallow.filter(raw).confirm);   // never armed: the game's
  raw.lookBack = true;          // Circle of the analog layout: the menu's Back is the look back
  raw.second.lookBack = true;   // the second pad's buttons are masked too
  raw.second.start = true;
  swallow.arm(raw);             // the mask is of the controls at the close
  const ControlState first = swallow.filter(raw);
  CHECK(!first.confirm && !first.escape && !first.lookBack && !first.second.lookBack && !first.second.start && first.left);   // the buttons the close left down are masked, the directions never
  ControlState up = raw;
  up.confirm = false;
  up.lookBack = false;
  const ControlState released = swallow.filter(up);
  CHECK(!released.confirm && !released.lookBack);
  const ControlState later = swallow.filter(raw);
  CHECK(later.confirm && later.lookBack && !later.escape && !later.second.start);   // seen up once: a fresh press is the game's at once; Escape never went up and stays masked

  // The mask is taken at the arm, not at the next sample: a button that went down after the close is the game's.
  ControlSwallow quick;
  ControlState none;
  quick.arm(none);
  ControlState pressed;
  pressed.lookBack = true;
  CHECK(quick.filter(pressed).lookBack);
}

void testMenuScript() {
  MenuScript script(MenuPlan{.tick = 5, .pictures = 2, .page = 1});
  CHECK(!script.advance(0) && !script.advance(4));
  CHECK(script.advance(5) == OverlayKey::Select);
  CHECK(script.advance(5) == OverlayKey::PageNext);
  CHECK(!script.advance(5));                       // one picture counted
  CHECK(script.advance(5) == OverlayKey::Back);    // the second: it closes
  CHECK(!script.advance(99) && !script.advance(100));
}

void testWriteSettings(const fs::path& work) {
  const fs::path folder = work / "write";
  fs::remove_all(folder);
  fs::create_directories(folder);
  const fs::path file = folder / "kamata.ini";
  writeAll(file, "[display]\r\n; the rate\r\nrate = 0\r\n");
  CHECK(writeSettings(file, {{"display", "rate", "120"}, {"controls", "rumble", "false"}, {"display", "vrr", "false"}}).ok());
  const std::string text = readAll(file);
  CHECK(text.find("rate = 120") != std::string::npos && text.find("; the rate") != std::string::npos && text.find("rumble = false") != std::string::npos && text.find("vrr = false") != std::string::npos);
  CHECK(writeSettings(file, {}).ok() && readAll(file) == text);   // nothing to write: the file is as it was
  const RaceOptions::SettingsMenuSetup setup = settingsMenuSetupOf(file, /*settingsShown=*/true, GivenOnCommandLine{.rate = true});
  CHECK(setup.enabled && !setup.firstStart && setup.written.at("display.rate") == "120" && setup.written.at("controls.rumble") == "false");
  CHECK(std::find(setup.byCommandLine.begin(), setup.byCommandLine.end(), "display.rate") != setup.byCommandLine.end());
  const RaceOptions::SettingsMenuSetup missing = settingsMenuSetupOf(folder / "nothing.ini", /*settingsShown=*/false, {});
  CHECK(missing.written == defaultWrittenValues() && missing.firstStart);
}

void testDrawPage() {
  SettingsMenu menu(plainInit());
  kamata::ui::pc_settings::PageMetrics metrics;
  for (auto& advance : metrics.font) advance.fill(8);
  metrics.info.advance.assign(200, 10);
  for (std::uint32_t i = 0; i < kamata::ui::pc_settings::kCharacters; ++i) metrics.info.glyph[i] = static_cast<std::uint16_t>(i);
  kamata::view::MenuCallFrame frame;
  kamata::ui::pc_settings::Canvas canvas(frame);
  kamata::ui::pc_settings::drawPage(canvas, menu.view(), metrics);
  CHECK(frame.calls.size() > 20);
  CHECK(frame.calls.back().primitive == kamata::view::MenuPrimitive::Fill);   // the dimming is the last call, which draws first
  kamata::view::MenuCallFrame again;
  kamata::ui::pc_settings::Canvas second(again);
  kamata::ui::pc_settings::drawPage(second, menu.view(), metrics);
  CHECK(again.calls.size() == frame.calls.size());   // the same page, the same calls
}

// The Buttons page: Confirm on a wheel-button row waits for a press, `bindWheelButton` writes its index, Back cancels.
void testWheelButtonBinding() {
  SettingsMenu menu(plainInit());
  const int row = cursorTo(menu, "wheel_button_start");
  CHECK(row >= 0 && menu.rowAt(static_cast<std::size_t>(row)).bindable && menu.textOf(static_cast<std::size_t>(row)) == "none");
  CHECK(menu.press(OverlayKey::Confirm).action == SettingsMenu::Action::None && menu.binding());
  CHECK(menu.view().info.find("wheel button") != std::string::npos);
  CHECK(menu.bindWheelButton(5).action == SettingsMenu::Action::Changed && !menu.binding());
  CHECK(menu.textOf(static_cast<std::size_t>(row)) == "5");
  CHECK(menu.changes().size() == 1 && menu.changes()[0].key == "wheel_button_start" && menu.changes()[0].value == "5");
  const int other = cursorTo(menu, "wheel_button_gear_up");
  CHECK(other >= 0 && menu.textOf(static_cast<std::size_t>(other)) == "none");
  CHECK(menu.press(OverlayKey::Confirm).action == SettingsMenu::Action::None && menu.binding());
  CHECK(menu.press(OverlayKey::Back).action == SettingsMenu::Action::None && !menu.binding());   // Back cancels, it does not close
  CHECK(menu.bindWheelButton(9).action == SettingsMenu::Action::None);                            // nothing is waiting
  CHECK(menu.textOf(static_cast<std::size_t>(other)) == "none");
}

}  // namespace

int main(int argc, char** argv) {
  const fs::path work = argc > 1 ? fs::path(argv[1]) : fs::current_path() / "host_settings_menu_tmp";
  std::error_code cleared;
  fs::remove_all(work, cleared);
  fs::create_directories(work);
  testMenuStateMachine();
  testMenuNotesAndOddValues();
  testApplyChange();
  testOverlayOpensHoldsAndWrites(work);
  testOverlayWheelBinding(work);
  testOverlayFirstStartAndFailedWrite(work);
  testHoldersAreSeparate();
  testCloseAtEndOfRun(work);
  testControlSwallow();
  testMenuScript();
  testWriteSettings(work);
  testDrawPage();
  testWheelButtonBinding();
  std::printf("%s (%d failures)\n", g_failures == 0 ? "ok" : "FAILED", g_failures);
  return g_failures == 0 ? 0 : 1;
}
