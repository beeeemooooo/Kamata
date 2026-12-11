// The portable launch's settings and data root with no disc (docs/status/k8/portable-launch.md 1 and 2): kamata.ini parsed and edited with its comments kept, its schema and defaults, the file made,
// read, left alone or set aside, the command line over the ini (and no ini in a run nobody plays), the data root's choice and the career copied in once, and the dropped CHD taken off the arguments.
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <thread>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "check_why.h"
#include "host/apply_settings.h"
#include "host/data_root.h"
#include "host/file_bytes.h"
#include "host/focus_watch.h"
#include "host/launch_policy.h"
#include "host/ini_document.h"
#include "host/live/device_support.h"
#include "host/options.h"
#include "host/path_text.h"
#include "host/player_settings.h"
#include "host/settings_file.h"
#include "host/settings_rows.h"
#include "host/settings_schema.h"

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

// What a load says about itself (its problem and its notes, which hold the error of a write that failed): printed with a failed check, so that a failure seen once under load names its cause.
std::string whyOf(const SettingsLoad& load) {
  std::string text = load.problem ? *load.problem : std::string();
  for (const std::string& note : load.notes) text += (text.empty() ? "" : "; ") + note;
  return text;
}

fs::path freshFolder(const fs::path& work, const char* name) {
  const fs::path folder = work / name;
  fs::remove_all(folder);
  fs::create_directories(folder);
  return folder;
}

void testIniDocument() {
  std::vector<IniProblem> problems;
  const IniDocument doc = IniDocument::parse("; top\r\n[Game]\r\ndisc = C:\\games\\disc \r\n# note\r\nCareer=mine.kcar\r\n\r\n[display]\r\nrate = 144\r\n", problems);
  CHECK(problems.empty());
  CHECK(doc.value("game", "disc") == std::optional<std::string>("C:\\games\\disc"));
  CHECK(doc.value("GAME", "career") == std::optional<std::string>("mine.kcar"));
  CHECK(doc.value("display", "rate") == std::optional<std::string>("144"));
  CHECK(!doc.value("display", "vrr"));
  CHECK(doc.lineOf("display", "rate") == 8);

  // An inline comment after a space ends the value; a ';' with no space before it is part of the value.
  const IniDocument comments = IniDocument::parse("[display]\nrate = 144   ; my monitor\nadapter = RTX;5070 # the big one\nwindow_size = ; none\n", problems);
  CHECK(comments.value("display", "rate") == std::optional<std::string>("144") && comments.value("display", "adapter") == std::optional<std::string>("RTX;5070"));
  CHECK(comments.value("display", "window_size") == std::optional<std::string>(""));

  std::vector<IniProblem> bad;
  IniDocument::parse("[game]\nthis line has no equals\n[broken\n = 3\n", bad);
  CHECK(bad.size() == 3);
  CHECK(bad.size() == 3 && bad[0].line == 2 && bad[1].line == 3 && bad[2].line == 4);

  // set: in place, then a new key at the end of its section (before the blank line), then a new section; the comments stay.
  std::vector<IniProblem> none;
  IniDocument edit = IniDocument::parse("; keep me\n[game]\n; the disc\ndisc =\n\n[sound]\nsound = true\n", none);
  edit.set("game", "disc", "disc");
  CHECK(edit.text() == "; keep me\n[game]\n; the disc\ndisc = disc\n\n[sound]\nsound = true\n");
  edit.set("game", "career", "x.kcar");
  CHECK(edit.text() == "; keep me\n[game]\n; the disc\ndisc = disc\ncareer = x.kcar\n\n[sound]\nsound = true\n");
  edit.set("log", "log_file", "false");
  CHECK(edit.text() == "; keep me\n[game]\n; the disc\ndisc = disc\ncareer = x.kcar\n\n[sound]\nsound = true\n\n[log]\nlog_file = false\n");
}

// Line ends and duplicated keys (S2 of docs/SETTINGS_PLAN.md): a file's own line end is kept, and a key written twice is set on the line that is read.
void testIniWriting(const fs::path& work) {
  std::vector<IniProblem> none;
  IniDocument crlf = IniDocument::parse("; top\r\n[game]\r\ndisc =\r\n\r\n[sound]\r\nsound = true\r\n", none);
  CHECK(none.empty() && crlf.text() == "; top\r\n[game]\r\ndisc =\r\n\r\n[sound]\r\nsound = true\r\n");   // untouched: the same bytes
  crlf.set("game", "disc", "disc");
  crlf.set("game", "career", "x.kcar", "; your career");
  crlf.set("log", "log_file", "false");
  CHECK(crlf.text() == "; top\r\n[game]\r\ndisc = disc\r\n; your career\r\ncareer = x.kcar\r\n\r\n[sound]\r\nsound = true\r\n\r\n[log]\r\nlog_file = false\r\n");
  CHECK(IniDocument::parse("[a]\nb = 1\n", none).text() == "[a]\nb = 1\n");   // LF stays LF
  CHECK(IniDocument::parse("", none).text() == "\n" && IniDocument::parse("[a]\r\nb = 1", none).text() == "[a]\r\nb = 1\r\n");

  // A key written twice: set rewrites the line value() reads (the last), and the other line is left.
  IniDocument twice = IniDocument::parse("[display]\nrate = 60\nvrr = true\nrate = 90\n", none);
  CHECK(twice.value("display", "rate") == std::optional<std::string>("90"));
  twice.set("display", "rate", "144");
  CHECK(twice.value("display", "rate") == std::optional<std::string>("144") && twice.text() == "[display]\nrate = 60\nvrr = true\nrate = 144\n");
  // The same through the file: writeSetting reads back what it wrote, and a CRLF file stays CRLF.
  const fs::path file = freshFolder(work, "ini_writing") / "kamata.ini";
  writeAll(file, "; mine\r\n[display]\r\nrate = 60\r\nrate = 90\r\n");
  CHECK(writeSetting(file, "display", "rate", "uncapped").ok());
  CHECK(readAll(file) == "; mine\r\n[display]\r\nrate = 60\r\nrate = uncapped\r\n");
  const SettingsLoad load = loadSettingsFile(file, {});
  CHECK_WHY(!load.problem && load.settings.rate.isUncapped(), whyOf(load));
}

void testSettingsShown() {
  std::vector<IniProblem> problems;
  const IniDocument fresh = IniDocument::parse(defaultSettingsText(), problems);
  CHECK(fresh.value("kamata", "settings_shown") == std::optional<std::string>("false") && !readPlayerSettings(fresh).settings.settingsShown);
  CHECK(defaultSettingsText().find("; true once the settings menu (Select, or F1) has been shown at the first start; set it to false to see it again at the next start.\nsettings_shown = false") != std::string::npos);
  CHECK(defaultSettingsText().find("The settings menu (Select, or F1) changes these too; edit them by hand while Kamata is closed.") != std::string::npos);
  CHECK(readPlayerSettings(IniDocument::parse("[kamata]\nsettings_shown = true\n", problems)).settings.settingsShown);
  CHECK(readPlayerSettings(IniDocument::parse("[kamata]\nsettings_shown = Yes\n", problems)).settings.settingsShown);
  const SettingsRead bad = readPlayerSettings(IniDocument::parse("[kamata]\nsettings_shown = soon\n", problems));
  CHECK(bad.problems.size() == 1 && !bad.settings.settingsShown);
  // An older file that lacks it gets it added, at false, with its comment.
  IniDocument old = IniDocument::parse("[sound]\nsound = true\n", problems);
  const std::vector<std::string> added = addMissingSettings(old);
  CHECK(std::find(added.begin(), added.end(), "settings_shown") != added.end() && old.value("kamata", "settings_shown") == std::optional<std::string>("false"));
}

// The menu's rows against the schema (S2): every key has a row or is file-only (rule R-3), and every value a row offers reads through its key's own parser.
void testSettingsRows() {
  const std::vector<std::string> problems = rowProblems();
  for (const std::string& problem : problems) std::printf("rows: %s\n", problem.c_str());
  CHECK(problems.empty());

  // R-3, spelled out here as well as in rowProblems: nothing in the schema is without a row or a file-only mark.
  for (const SchemaKey& key : schemaKeys()) {
    const bool row = std::any_of(settingsRows().begin(), settingsRows().end(), [&](const SettingsRow& r) { return r.section == key.section && r.key == key.key; });
    const bool fileOnly = std::any_of(fileOnlySettings().begin(), fileOnlySettings().end(), [&](const FileOnlyKey& f) { return f.section == key.section && f.key == key.key; });
    CHECK_WHY(row != fileOnly, std::string(key.key));
  }
  const auto fileOnly = [](std::string_view key) { return std::any_of(fileOnlySettings().begin(), fileOnlySettings().end(), [&](const FileOnlyKey& f) { return f.key == key; }); };
  CHECK(fileOnly("disc") && fileOnly("career") && fileOnly("settings_shown") && fileOnly("check_updates") && fileOnly("update_notified") && fileOnly("wheel_device") &&
        fileOnly("wheel_min") && fileOnly("wheel_deadzone") && fileOnly("engine") && fileOnly("friction") && fileOnly("understeer") && fileOnly("sat_invert") &&
        fileOnly("wheel_rotation_degrees") && fileOnly("wheel_profile") &&
        fileOnlySettings().size() == 23);

  // The values written for a choice are what the setting reads.
  const auto rowOf = [](std::string_view key) -> const SettingsRow& {
    for (const SettingsRow& r : settingsRows()) {
      if (r.key == key) return r;
    }
    std::printf("FAIL: no row %s\n", std::string(key).c_str());
    ++g_failures;
    return settingsRows().front();
  };
  const auto valueOf = [&](std::string_view key, std::string_view label) -> std::string {
    for (const SettingsValue& v : settingsValues(rowOf(key), {})) {
      if (v.label == label) return v.written;
    }
    std::printf("FAIL: no value %s of %s\n", std::string(label).c_str(), std::string(key).c_str());
    ++g_failures;
    return {};
  };
  const auto read = [&](std::string_view key, const std::string& written) {
    PlayerSettings s;
    std::string why;
    CHECK_WHY(readSettingValue(rowOf(key).section, key, written, s, why), why);
    return s;
  };
  using kamata::render::AntiAliasing;
  using kamata::render::Lighting;
  CHECK(read("lighting", valueOf("lighting", "Ray traced")).lighting == Lighting::Rt && read("lighting", valueOf("lighting", "Original")).lighting == Lighting::Game);
  CHECK(read("anti_aliasing", valueOf("anti_aliasing", "DLAA")).antiAliasing == AntiAliasing::Dlaa && read("anti_aliasing", valueOf("anti_aliasing", "FSR")).antiAliasing == AntiAliasing::Fsr);
  CHECK(read("fullscreen", valueOf("fullscreen", "Window")).fullScreen == false && read("fullscreen", valueOf("fullscreen", "Full screen")).fullScreen);
  CHECK(read("rate", valueOf("rate", "Uncapped")).rate.isUncapped() && read("rate", valueOf("rate", "Follow display")).rate.isDisplay() && read("rate", valueOf("rate", "144")).rate == RateChoice(144));
  CHECK(read("vrr", valueOf("vrr", "On")).vrr && read("ray_shadows", valueOf("ray_shadows", "On")).rayShadows && read("ray_reflections", valueOf("ray_reflections", "On")).rayReflections);
  CHECK(read("pad_layout", valueOf("pad_layout", "Analog")).padLayout == PadLayout::Analog && !read("rumble", valueOf("rumble", "Off")).rumble);
  CHECK(read("frame_latency", valueOf("frame_latency", "2")).frameLatency == FrameLatencySetting::Two);
  CHECK(read("window_size", valueOf("window_size", "2560x1440")).windowWidth == 2560);
  // The wheel's button rows: `none` is -1, a number is the joystick index (the Buttons page learns one by a press).
  CHECK(read("wheel_button_start", "none").wheelButtons[0] == -1 && read("wheel_button_start", "5").wheelButtons[0] == 5);
  CHECK(read("wheel_button_gear_up", "12").wheelButtons[4] == 12 && read("wheel_button_circle", "127").wheelButtons[8] == 127);
  CHECK(read("preset", "direct-drive-firm").ffbPreset == "direct-drive-firm" && read("preset", "arcade-belt").ffbPreset == "direct-drive" &&
        read("preset", "arcade-belt-safe").ffbPreset == "direct-drive-soft");   // the old names still load
  CHECK(read("landing", "150").ffbLanding == 1.5f);
  CHECK(read("device_peak_torque_nm", "5.5").ffbDevicePeakTorqueNm == 5.5f && read("max_torque_nm", "3.2").ffbMaxTorqueNm == 3.2f);
  CHECK(read("device_peak_torque_nm", "32").ffbDevicePeakTorqueNm == 32.0f && read("max_torque_nm", "32").ffbMaxTorqueNm == 32.0f);   // the strongest bases (the profiles' largest peak)
  {
    PlayerSettings s;
    std::string why;
    CHECK(!readSettingValue("ffb", "device_peak_torque_nm", "32.5", s, why) && !readSettingValue("ffb", "max_torque_nm", "33", s, why));
  }
  {   // sat_invert is file-only (no row): read it through its own section
    PlayerSettings s;
    std::string why;
    CHECK_WHY(readSettingValue("ffb", "sat_invert", "true", s, why) && s.ffbSatInvert, why);
    CHECK_WHY(readSettingValue("ffb", "wheel_profile", "off", s, why) && !s.ffbWheelProfile, why);
    CHECK(!readSettingValue("ffb", "wheel_profile", "maybe", s, why));
  }
  CHECK(read("direction", "inverted").ffbDirection == -1 && read("direction", "normal").ffbDirection == 1 && read("direction", "auto").ffbDirection == 0);

  // Ranges: draw distance 0 to 16 (0 is the game's), load threads auto and 1 to 8; each value written as the setting reads it.
  const std::vector<SettingsValue> distance = settingsValues(rowOf("draw_distance"), {});
  CHECK(distance.size() == 17 && distance.front().written == "0" && distance.front().label == "Game's" && distance.back().written == "16" && read("draw_distance", "16").view.drawDistance == 16);
  const std::vector<SettingsValue> threads = settingsValues(rowOf("threads"), {});
  CHECK(threads.size() == 9 && threads.front().written == "auto" && threads.back().written == "8" && read("threads", "8").threads == 8 && read("threads", "auto").threads == kAutomaticThreads);

  // The dynamic lists come from the caller: the desktop and Automatic first, then what was supplied; a name the file could not keep is written as its number.
  const SuppliedValues supplied{{{1920, 1080}, {1280, 720}}, {"NVIDIA GeForce RTX 5070", "AMD ; Radeon"}};
  const std::vector<SettingsValue> modes = settingsValues(rowOf("fullscreen_resolution"), supplied);
  CHECK(modes.size() == 3 && modes[0].written == "desktop" && modes[1].written == "1920x1080" && modes[2].label == "1280x720");
  CHECK(read("fullscreen_resolution", modes[1].written).fullScreenMode == (FullScreenMode{1920, 1080}) && read("fullscreen_resolution", modes[0].written).fullScreenMode.desktop());
  const std::vector<SettingsValue> adapters = settingsValues(rowOf("adapter"), supplied);
  CHECK(adapters.size() == 3 && adapters[0].written.empty() && adapters[1].written == "NVIDIA GeForce RTX 5070" && adapters[2].written == "1" && adapters[2].label == "AMD ; Radeon");
  CHECK(read("adapter", adapters[1].written).adapter == "NVIDIA GeForce RTX 5070");
  CHECK(settingsValues(rowOf("adapter"), {}).size() == 1 && settingsValues(rowOf("fullscreen_resolution"), {}).size() == 1);   // nothing supplied: only the default
  {   // the vendors' upscalers: offered where the build has them (the default), not on the Mac
    SuppliedValues noVendor;
    noVendor.vendorUpscalers = false;
    std::string withAll, without;
    for (const SettingsValue& v : settingsValues(rowOf("anti_aliasing"), {})) withAll += v.written + ",";
    for (const SettingsValue& v : settingsValues(rowOf("anti_aliasing"), noVendor)) without += v.written + ",";
    CHECK(withAll == "off,taa,dlaa,fsr,");
    CHECK(without == "off,taa,");
    CHECK(settingsValues(rowOf("rate"), noVendor).size() == settingsValues(rowOf("rate"), {}).size());   // no other row changes
    // The tearing rows (K13 review B1): a backend that can tear (D3D12; the host passes true even in a default run, where the swap chain was made without the flag) shows VRR On and Uncapped; the Mac (false) hides both.
    const auto writtenOf = [&](std::string_view key, bool tearing) {
      SuppliedValues s;
      s.tearing = tearing;
      std::string out = ",";
      for (const SettingsValue& v : settingsValues(rowOf(key), s)) out += v.written + ",";
      return out;
    };
    CHECK(writtenOf("vrr", true).find(",true,") != std::string::npos && writtenOf("rate", true).find(",uncapped,") != std::string::npos);
    CHECK(writtenOf("vrr", false).find(",true,") == std::string::npos && writtenOf("rate", false).find(",uncapped,") == std::string::npos);
    CHECK(writtenOf("vrr", false).find(",false,") != std::string::npos && writtenOf("rate", false).find(",60,") != std::string::npos);
    // The call site's question, per backend (K13 re-review item 4): Direct3D 12 offers the tearing rows whether or not the swap chain was made with the flag (always true: the first version's `tearingAvailable()` alone
    // hid VRR On and Uncapped from every default Windows run); Metal offers them exactly when its chain can tear.
    using kamata::host::live::tearingRowsOffered;
    CHECK(tearingRowsOffered(kamata::rhi::Backend::D3D12, false) && tearingRowsOffered(kamata::rhi::Backend::D3D12, true));
    CHECK(!tearingRowsOffered(kamata::rhi::Backend::Metal, false) && tearingRowsOffered(kamata::rhi::Backend::Metal, true));
    // The scene's lists (K13 performance slice): the Deck's three on Direct3D 12, one on Metal.
    CHECK(kamata::host::live::defaultSceneParts(kamata::rhi::Backend::D3D12, 3) == 3);
    CHECK(kamata::host::live::defaultSceneParts(kamata::rhi::Backend::Metal, 3) == 1);
    PlayerSettings ini;
    ini.antiAliasing = kamata::render::AntiAliasing::Fsr;
    ini.temporal = true;
    const std::vector<std::string_view> args = {"--race"};
    auto line = parseCommandLine(args);
    CHECK(line.ok());
    applyPlayerSettings(line.value.options, ini, line.value.given, false);
    CHECK(line.value.options.antiAliasing == kamata::render::AntiAliasing::Taa);   // an ini that names fsr means taa where there is none
  }

  // The values survive the file: written with writeSetting's document, read back by value().
  std::vector<IniProblem> none;
  IniDocument doc = IniDocument::parse(defaultSettingsText(), none);
  for (const SettingsRow& row : settingsRows()) {
    for (const SettingsValue& v : settingsValues(row, supplied)) {
      doc.set(row.section, row.key, v.written);
      CHECK_WHY(doc.value(row.section, row.key) == std::optional<std::string>(v.written), std::string(row.key) + " = " + v.written);
    }
  }

  // When a change takes effect: the plan's table, and the three that wait on a capability of the live run.
  const LiveCapabilities none_live, all_live{true, true, true};
  CHECK(effectiveWhen(rowOf("fullscreen"), none_live) == SettingWhen::Now && effectiveWhen(rowOf("pad_layout"), none_live) == SettingWhen::Now && effectiveWhen(rowOf("window_size"), none_live) == SettingWhen::Now);
  CHECK(effectiveWhen(rowOf("fullscreen_resolution"), none_live) == SettingWhen::Restart && effectiveWhen(rowOf("fullscreen_resolution"), all_live) == SettingWhen::Now);
  CHECK(effectiveWhen(rowOf("rate"), none_live) == SettingWhen::Restart && effectiveWhen(rowOf("vrr"), none_live) == SettingWhen::Restart && effectiveWhen(rowOf("rate"), all_live) == SettingWhen::Now && effectiveWhen(rowOf("vrr"), all_live) == SettingWhen::Now);
  CHECK(effectiveWhen(rowOf("rumble"), none_live) == SettingWhen::NextRace && effectiveWhen(rowOf("rumble"), all_live) == SettingWhen::Now);
  CHECK(effectiveWhen(rowOf("draw_distance"), all_live) == SettingWhen::NextRace && effectiveWhen(rowOf("lighting"), all_live) == SettingWhen::NextRace && effectiveWhen(rowOf("ray_shadows"), all_live) == SettingWhen::NextRace);
  CHECK(effectiveWhen(rowOf("threads"), all_live) == SettingWhen::NextLoad);
  for (const char* key : {"anti_aliasing", "adapter", "frame_latency", "sound", "log_file"}) CHECK_WHY(effectiveWhen(rowOf(key), all_live) == SettingWhen::Restart, key);
  for (const char* key : {"lighting", "ray_shadows", "ray_reflections"}) CHECK_WHY(rowOf(key).needsRayQueries, key);
  CHECK(!rowOf("anti_aliasing").needsRayQueries && rowOf("anti_aliasing").values[2].onlyNvidia && !rowOf("anti_aliasing").values[0].onlyNvidia && !rowOf("anti_aliasing").values[1].onlyNvidia);
  CHECK(rowOf("anti_aliasing").values[0].written == "off" && !read("anti_aliasing", "off").temporal && read("anti_aliasing", "taa").temporal);   // Off: no temporal resolve
}

void testSchema() {
  std::vector<IniProblem> problems;
  const IniDocument fresh = IniDocument::parse(defaultSettingsText(), problems);
  CHECK(problems.empty());
  const SettingsRead read = readPlayerSettings(fresh);
  const PlayerSettings defaults;
  CHECK(read.problems.empty() && read.warnings.empty());
  CHECK(read.settings.disc == defaults.disc && read.settings.career == defaults.career && read.settings.fullScreen == defaults.fullScreen);
  CHECK(read.settings.windowWidth == 1280 && read.settings.windowHeight == 720 && read.settings.rate == RateChoice(0) && !read.settings.vrr && read.settings.adapter.empty());
  CHECK(read.settings.sound && read.settings.rumble && read.settings.threads == kAutomaticThreads && read.settings.logFile);
  CHECK(read.settings.padLayout == PadLayout::Game && fresh.lineOf("controls", "pad_layout") > 0);   // the game's layout by default (playtest 4, 3)
  CHECK(fresh.lineOf("game", "disc") > 0 && fresh.lineOf("log", "log_file") > 0);   // every key is written

  // A missing key keeps its default; a value is read; a bad value names its line; an unknown key warns.
  const IniDocument some = IniDocument::parse("[display]\nwindow_size = 1920x1080\nfullscreen = no\n[performance]\nthreads = 0\n[sound]\nvolume = 3\n", problems);
  const SettingsRead got = readPlayerSettings(some);
  CHECK(got.settings.windowWidth == 1920 && got.settings.windowHeight == 1080 && !got.settings.fullScreen);
  CHECK(got.settings.rate == RateChoice(0) && got.settings.threads == kAutomaticThreads);
  CHECK(got.problems.size() == 1 && got.problems[0].line == 5);
  CHECK(got.warnings.size() == 1 && got.warnings[0].line == 7);
  for (const char* bad : {"[display]\nrate = 30\n", "[display]\nwindow_size = 0x10\n", "[display]\nvrr = maybe\n", "[game]\ncareer =\n", "[display]\nfullscreen_resolution = 1920\n",
                          "[display]\nfullscreen_resolution = 1920x0\n", "[display]\nfullscreen_resolution = native\n"}) {
    CHECK(readPlayerSettings(IniDocument::parse(bad, problems)).problems.size() == 1);
  }
  // The full-screen resolution: the desktop's by default (written in a fresh file), a size, or the word back (any case).
  CHECK(read.settings.fullScreenMode.desktop() && fresh.value("display", "fullscreen_resolution") == std::optional<std::string>("desktop"));
  const SettingsRead mode = readPlayerSettings(IniDocument::parse("[display]\nfullscreen_resolution = 1600X900\n", problems));
  CHECK(mode.problems.empty() && mode.settings.fullScreenMode == (FullScreenMode{1600, 900}) && !mode.settings.fullScreenMode.desktop());
  CHECK(readPlayerSettings(IniDocument::parse("[display]\nfullscreen_resolution = Desktop\n", problems)).settings.fullScreenMode.desktop());
  // The rate's spellings, one parse for the ini and the command line (host/rate_choice.h): the digits, the word in any case; nothing else.
  for (const auto& [text, expected] : {std::pair<const char*, RateChoice>{"0", RateChoice()}, {"60", RateChoice(60)}, {"90", RateChoice(90)}, {"144", RateChoice(144)}, {"1000", RateChoice(1000)},
                                       {"uncapped", RateChoice::uncapped()}, {"Uncapped", RateChoice::uncapped()}}) {
    RateChoice rate(7);
    CHECK(readRate(text, rate) && rate == expected);
    CHECK(rate.isUncapped() == (text[0] == 'u' || text[0] == 'U') && rate.isDisplay() == (text[0] == '0'));
    const std::string ini = std::string("[display]\nrate = ") + text + "\n";
    const SettingsRead written = readPlayerSettings(IniDocument::parse(ini, problems));
    CHECK(written.problems.empty() && written.settings.rate == expected);
  }
  for (const char* bad : {"", "30", "59", "1001", "-60", "uncap", "uncapped!", "60.5", "00144", "off", "fast"}) {
    RateChoice rate(7);
    CHECK(!readRate(bad, rate) && rate == RateChoice(7));
    if (bad[0] != '\0') CHECK(readPlayerSettings(IniDocument::parse(std::string("[display]\nrate = ") + bad + "\n", problems)).problems.size() == 1);
  }
  // The pad layout's key (playtest 4, 3): a word it knows is read, any other is a problem on its line.
  CHECK(readPlayerSettings(IniDocument::parse("[controls]\npad_layout = analog\n", problems)).settings.padLayout == PadLayout::Analog);
  const SettingsRead views = readPlayerSettings(IniDocument::parse("[display]\ncars_best_detail = true\ndraw_distance = 7\n", problems));
  CHECK(views.problems.empty() && views.warnings.size() == 1 && views.settings.view.drawDistance == 7);   // the retired key of playtest 5 (cars are always at their best level now) is a warning, ignored
  CHECK(read.settings.view == ViewChoices{} && fresh.lineOf("display", "cars_best_detail") == 0 && fresh.lineOf("display", "draw_distance") > 0);   // the game's by default; the retired key is not in a fresh file
  const SettingsRead badView = readPlayerSettings(IniDocument::parse("[display]\ndraw_distance = 17\n", problems));
  CHECK(badView.problems.size() == 1 && badView.settings.view == ViewChoices{});
  // The rear mirror is parked (docs/status/k8/rear-mirror.md): no key of the player's file, off whatever it says; only the developer's switch --rear-mirror turns it on.
  CHECK(!read.settings.view.rearMirror && fresh.lineOf("race", "rear_mirror") == 0 && !readPlayerSettings(IniDocument::parse("[race]\nrear_mirror = true\n", problems)).settings.view.rearMirror);
  const SettingsRead badLayout = readPlayerSettings(IniDocument::parse("[controls]\nrumble = true\npad_layout = triggers\n", problems));
  CHECK(badLayout.problems.size() == 1 && badLayout.problems[0].line == 3 && badLayout.settings.padLayout == PadLayout::Game);
  // Threads (owner playtest 9): auto by default, in any case; a count from 1 to 64; auto is the processor's count at most 8, 8 when it cannot tell.
  CHECK(fresh.value("performance", "threads") == std::optional<std::string>("auto"));
  CHECK(readPlayerSettings(IniDocument::parse("[performance]\nthreads = AUTO\n", problems)).settings.threads == kAutomaticThreads);
  CHECK(readPlayerSettings(IniDocument::parse("[performance]\nthreads = 12\n", problems)).settings.threads == 12);
  CHECK(readPlayerSettings(IniDocument::parse("[performance]\nthreads = most\n", problems)).problems.size() == 1);
  CHECK(automaticThreads(0) == kDefaultThreads && automaticThreads(1) == 1 && automaticThreads(6) == 6 && automaticThreads(8) == 8 && automaticThreads(32) == kMaxAutomaticThreads);

  // An older file gets the keys it lacks, each with its comment at the end of its section, its own lines kept; a complete file gets none.
  IniDocument old = IniDocument::parse("; mine\n[display]\nfullscreen = false\n\n[performance]\nthreads = 3\n", problems);
  const std::vector<std::string> added = addMissingSettings(old);
  const SettingsRead completed = readPlayerSettings(old);
  CHECK(!added.empty() && std::find(added.begin(), added.end(), "draw_distance") != added.end() && std::find(added.begin(), added.end(), "threads") == added.end());
  CHECK(completed.problems.empty() && completed.warnings.empty() && !completed.settings.fullScreen && completed.settings.threads == 3);
  CHECK(old.text().find("; mine\n[display]\nfullscreen = false\n") == 0 && old.lineOf("display", "draw_distance") > old.lineOf("display", "fullscreen") && old.lineOf("display", "draw_distance") < old.lineOf("performance", "threads"));
  CHECK(old.text().find("; How far the course is drawn") != std::string::npos && old.lineOf("game", "disc") > old.lineOf("performance", "threads"));   // a missing section at the end
  CHECK(addMissingSettings(old).empty());
  IniDocument complete = IniDocument::parse(defaultSettingsText(), problems);
  CHECK(addMissingSettings(complete).empty() && complete.text() == defaultSettingsText());
}

void testSettingsFile(const fs::path& work) {
  const fs::path folder = freshFolder(work, "file");
  const fs::path ini = folder / kSettingsFileName;

  // Not allowed to write: nothing is made.
  SettingsLoad load = loadSettingsFile(ini, {});
  CHECK(!fs::exists(ini) && !load.created && !load.problem && load.settings.threads == kAutomaticThreads);

  // Allowed: made from the defaults.
  load = loadSettingsFile(ini, {true});
  CHECK(load.created && fs::exists(ini) && readAll(ini) == defaultSettingsText());

  // A missing key takes its default and the file is not rewritten.
  const std::string partial = "[performance]\nthreads = 3\n";
  writeAll(ini, partial);
  load = loadSettingsFile(ini, {true});
  CHECK(!load.problem && load.settings.threads == 3 && load.settings.rate == RateChoice(0) && readAll(ini) == partial);
  // Allowed to add the keys a file lacks: they are written, its own lines kept, and a second start adds nothing.
  load = loadSettingsFile(ini, {.createMissing = true, .addMissingKeys = true});
  const std::string completedText = readAll(ini);
  CHECK_WHY(!load.problem && load.settings.threads == 3 && !load.added.empty() && completedText.find(partial) == 0 && completedText.find("draw_distance = 0\n") != std::string::npos, whyOf(load));
  load = loadSettingsFile(ini, {.createMissing = true, .addMissingKeys = true});
  CHECK_WHY(!load.problem && load.added.empty() && readAll(ini) == completedText, whyOf(load));
  writeAll(ini, partial);

  // A bad line, not allowed to write: the defaults, the problem with its line, the file untouched.
  const std::string broken = "[performance]\nthreads = 3\n[display]\nrate = fast\n";
  writeAll(ini, broken);
  load = loadSettingsFile(ini, {});
  CHECK(load.problem && load.problem->find("kamata.ini line 4") != std::string::npos);
  CHECK(load.settings.threads == kAutomaticThreads && readAll(ini) == broken && !fs::exists(folder / "kamata.ini.bad"));
  // Allowed to write, loading still leaves a bad file alone (the player is asked first).
  load = loadSettingsFile(ini, {true});
  CHECK(load.problem && readAll(ini) == broken);

  // The repair, once the player agreed: the old file kept as .bad (an older one replaced); the bad value back to its default, a line that is not a setting made a comment, the good keys kept.
  const std::string mixed = "; mine\n[performance]\nthreads = 3\n[display]\nrate = fast\nwindow_size = 1600x900\nthis is not a setting\n";
  writeAll(ini, mixed);
  writeAll(folder / "kamata.ini.bad", "old");
  const auto repaired = repairSettingsFile(ini);
  CHECK_WHY(repaired.ok() && repaired.value.threads == 3 && repaired.value.rate == RateChoice(0) && repaired.value.windowWidth == 1600, repaired.error);
  CHECK_WHY(readAll(folder / "kamata.ini.bad") == mixed, repaired.error);
  CHECK_WHY(readAll(ini) == "; mine\n[performance]\nthreads = 3\n[display]\nrate = 0\nwindow_size = 1600x900\n; this is not a setting\n", repaired.error);
  load = loadSettingsFile(ini, {});
  CHECK_WHY(!load.problem && load.settings.threads == 3, whyOf(load));

  // A duplicated key: the bad line is repaired, the good one keeps its value.
  const fs::path dup = folder / "dup.ini";
  writeAll(dup, "[display]\nrate = fast\nrate = 120\n");
  const auto dupRepaired = repairSettingsFile(dup);
  CHECK(dupRepaired.ok() && dupRepaired.value.rate == RateChoice(120) && readAll(dup) == "[display]\nrate = 0\nrate = 120\n");

  // The settings step: No leaves the file as it is and ends the run; Yes repairs; a run that may not ask uses the defaults; the question names the line.
  writeAll(ini, mixed);
  std::string asked;
  SettingsSettled declined = settleSettings(ini, true, [&](const std::string& problem) { asked = problem; return false; });
  CHECK(declined.end == SettleEnd::Declined && readAll(ini) == mixed && asked.find("kamata.ini line 5") != std::string::npos);
  SettingsSettled quiet = settleSettings(ini, true, nullptr);
  CHECK(quiet.end == SettleEnd::Ready && !quiet.repaired && quiet.settings.threads == kAutomaticThreads && readAll(ini) == mixed && !quiet.notes.empty());
  SettingsSettled agreed = settleSettings(ini, true, [](const std::string&) { return true; });
  CHECK_WHY(agreed.end == SettleEnd::Ready && agreed.repaired && agreed.settings.threads == 3 && readAll(folder / "kamata.ini.bad") == mixed, agreed.message);
  const fs::path fresh = folder / "fresh" / kSettingsFileName;
  SettingsSettled made = settleSettings(fresh, true, nullptr);
  CHECK(made.created && made.end == SettleEnd::Ready && readAll(fresh) == defaultSettingsText());
  fs::create_directories(folder / "locked.ini");   // a "file" that cannot be read at all: no question, the defaults
  bool questioned = false;
  SettingsSettled unreadable = settleSettings(folder / "locked.ini", false, [&](const std::string&) { questioned = true; return true; });
  CHECK(unreadable.end == SettleEnd::Ready && !questioned);

  // A setting written back keeps the other lines.
  const kamata::core::Status setDisc = writeSetting(ini, kDiscSection, kDiscKey, "disc");
  CHECK_WHY(setDisc.ok(), setDisc.error);
  load = loadSettingsFile(ini, {});
  CHECK_WHY(!load.problem && load.settings.disc == "disc" && load.settings.career == "career.kcar", whyOf(load) + " | after writeSetting: " + setDisc.error);
  const std::string text = readAll(ini);
  CHECK_WHY(text.find("disc = disc\n") != std::string::npos && text.find("; mine\n") == 0 && text.find("window_size = 1600x900\n") != std::string::npos, setDisc.error);

  // A new file is never written over one that is there (parallel starts in one folder).
  const fs::path once = folder / "once.ini";
  const auto first = createFileOnly(once, "first");
  const auto second = createFileOnly(once, "second");
  CHECK(first.ok() && first.value && second.ok() && !second.value && readAll(once) == "first");
  for (const auto& entry : fs::directory_iterator(folder)) CHECK(entry.path().filename().string().find(".tmp-") == std::string::npos);   // no temporary left

#if defined(_WIN32)
  const fs::path root = "C:/root", absolute = "D:/games/rr5.chd";   // a drive letter is what makes a path absolute here
#else
  const fs::path root = "/root", absolute = "/games/rr5.chd";
#endif
  CHECK(resolveSettingPath(root, "") == fs::path());
  CHECK(resolveSettingPath(root, "disc") == root / "disc");
  CHECK(resolveSettingPath(root, absolute.string()) == absolute);
}

// The command line, then the player's settings over it: what the entry point does.
kamata::core::Outcome<RaceOptions> parse(std::vector<std::string_view> args, const PlayerSettings& settings) {
  auto line = parseCommandLine(args);
  if (!line.ok()) return kamata::core::Outcome<RaceOptions>::failure(line.error);
  applyPlayerSettings(line.value.options, settings, line.value.given);
  return kamata::core::Outcome<RaceOptions>::success(line.value.options);
}

void testOptionsOverIni() {
  PlayerSettings ini;
  ini.threads = 4;
  ini.rate = RateChoice(144);
  ini.vrr = true;
  ini.fullScreen = false;
  ini.windowWidth = 1600;
  ini.windowHeight = 900;
  ini.adapter = "Radeon";
  ini.sound = false;
  ini.rumble = false;
  ini.padLayout = PadLayout::Analog;
  ini.view = {.drawDistance = 5};

  // A run played by hand takes the ini where the command line gives nothing.
  auto hand = parse({}, ini);
  CHECK(hand.ok() && hand.value.padLayout == PadLayout::Analog);
  // The view choices (playtest 5, 2 and 3): the ini's values for a run played by hand, the command line over them, a bad value refused.
  CHECK(hand.ok() && hand.value.view.drawDistance == 5);
  auto viewOver = parse({"--draw-distance", "0"}, ini);
  CHECK(viewOver.ok() && viewOver.value.view.drawDistance == 0);   // --draw-distance 0 is the game's, over the ini's
  CHECK(parse({"--draw-distance", "16"}, ini).ok() && parse({"--draw-distance", "16"}, ini).value.view.drawDistance == 16);
  CHECK(!parse({"--draw-distance", "17"}, ini).ok() && !parse({"--draw-distance", "far"}, ini).ok() && !parse({"--draw-distance"}, ini).ok());
  CHECK(!parse({"--cars-best-detail"}, ini).ok() && !parse({"--no-cars-best-detail"}, ini).ok());   // retired: cars are always at their best level
  {   // anti_aliasing = off: the played run has no temporal resolve; --taa wins over it, and --no-taa over taa
    PlayerSettings off = ini;
    off.temporal = false;
    CHECK(parse({}, off).ok() && !parse({}, off).value.temporal && parse({}, ini).value.temporal);
    CHECK(parse({"--taa"}, off).ok() && parse({"--taa"}, off).value.temporal);
    CHECK(parse({"--no-taa"}, ini).ok() && !parse({"--no-taa"}, ini).value.temporal);
  }
  CHECK(parse({"--rear-mirror"}, PlayerSettings{}).value.view.rearMirror && !parse({}, PlayerSettings{}).value.view.rearMirror && !parse({"--rear-mirror", "--no-rear-mirror"}, ini).ok());
  auto gameLayout = parse({"--pad-layout", "game"}, ini);   // the command line wins over the ini's layout
  CHECK(gameLayout.ok() && gameLayout.value.padLayout == PadLayout::Game);
  CHECK(!parse({"--pad-layout", "triggers"}, ini).ok());
  CHECK(hand.ok() && hand.value.threads == 4 && hand.value.rate == RateChoice(144) && hand.value.vrr && !hand.value.fullScreen);
  CHECK(hand.ok() && hand.value.width == 1600 && hand.value.height == 900 && hand.value.adapter == "Radeon" && !hand.value.sound && !hand.value.rumble);
  {   // The wheel and its force feedback (Phase 4): the ini's flat keys reach the input config and the torque tuning; a
    // named preset sets the tuning, `custom` uses the component keys.
    PlayerSettings w = ini;
    w.wheel = false;
    w.wheelAxis = 3;
    w.wheelInvert = true;
    w.wheelRange = 0.8f;
    w.wheelDeadzone = 0.03f;
    w.wheelMin = -30000;
    w.wheelMax = 30000;
    w.wheelCentre = 120;
    w.throttleAxis = 2;
    w.brakeAxis = 3;
    w.pedalsOnWheel = true;
    w.wheelButtons = {{1, 2, 3, 4, 5, 6, 7, 8, 9}};
    w.ffb = false;
    w.ffbGain = 0.2f;
    w.ffbPreset = "direct-drive-firm";
    w.ffbUndersteer = 0.9f;
    w.ffbLanding = 1.2f;
    const auto opts = parse({}, w);
    CHECK(opts.ok() && !opts.value.wheel.enabled && opts.value.wheel.steeringAxis == 3 && opts.value.wheel.invertSteering && opts.value.wheel.range == 0.8f);
    CHECK(opts.ok() && opts.value.wheel.deadzone == 0.03f && opts.value.wheel.steeringMin == -30000 && opts.value.wheel.steeringMax == 30000 && opts.value.wheel.steeringCentre == 120);
    CHECK(opts.ok() && opts.value.wheel.throttleAxis == 2 && opts.value.wheel.brakeAxis == 3 && opts.value.wheel.pedalsOnWheel && opts.value.wheel.buttons[8] == 9);
    CHECK(opts.ok() && !opts.value.ffb && opts.value.ffbTuning.gain == 1.0f && opts.value.ffbTuning.maxTorqueNm == 5.0f &&
          std::fabs(opts.value.ffbTuning.landingNm - 1.25f * FfbTuning{}.landingNm) < 1.0e-4f);   // the preset wins over gain and understeer
    PlayerSettings dd;   // the default preset is the model's own tuning
    const auto native = parse({}, dd);
    CHECK(native.ok() && native.value.ffbTuning.maxTorqueNm == 5.0f && native.value.ffbTuning.satNm == FfbTuning{}.satNm && native.value.ffbTuning.gain == 1.0f);
    PlayerSettings custom = w;
    custom.ffbPreset = "custom";
    const auto tuned = parse({}, custom);
    CHECK(tuned.ok() && tuned.value.ffbTuning.gain == 0.2f && tuned.value.ffbTuning.understeer == 0.9f &&
          std::fabs(tuned.value.ffbTuning.landingNm - 1.2f * FfbTuning{}.landingNm) < 1.0e-4f);
  }
  // The full-screen resolution is the ini's alone: a run played by hand takes it, with --size too (Alt+Enter can still make the window full screen); a run nobody plays keeps the desktop's.
  PlayerSettings modeIni = ini;
  modeIni.fullScreenMode = {1920, 1080};
  CHECK(parse({}, modeIni).ok() && parse({}, modeIni).value.fullScreenMode == (FullScreenMode{1920, 1080}));
  CHECK(parse({"--size", "800x600"}, modeIni).ok() && parse({"--size", "800x600"}, modeIni).value.fullScreenMode == (FullScreenMode{1920, 1080}));
  const auto hiddenMode = parse({"--hidden", "--press", "start@10"}, modeIni);
  CHECK(hiddenMode.ok() && hiddenMode.value.fullScreenMode.desktop());
  // The command line wins.
  auto over = parse({"--threads", "2", "--rate", "60", "--fullscreen", "--adapter", "RTX"}, ini);
  CHECK(over.ok() && over.value.threads == 2 && over.value.rate == RateChoice(60) && over.value.fullScreen && over.value.adapter == "RTX");
  // Every ini value can be undone from the command line.
  auto undone = parse({"--rate", "0", "--no-vrr", "--sound", "--rumble"}, ini);
  CHECK(undone.ok() && undone.value.rate == RateChoice(0) && !undone.value.vrr && undone.value.sound && undone.value.rumble);
  CHECK(!parse({"--sound", "--no-sound"}, ini).ok() && !parse({"--vrr", "--no-vrr"}, ini).ok() && !parse({"--rumble", "--no-rumble"}, ini).ok());
  auto uncapped = parse({"--rate", "uncapped"}, ini);   // the word on the command line, over the ini's 144
  CHECK(uncapped.ok() && uncapped.value.rate.isUncapped());
  PlayerSettings uncappedIni = ini;
  uncappedIni.rate = RateChoice::uncapped();
  CHECK(parse({"--threads", "2"}, uncappedIni).value.rate.isUncapped() && parse({"--rate", "0"}, uncappedIni).value.rate == RateChoice(0) && parse({"--rate", "90"}, uncappedIni).value.rate == RateChoice(90));
  CHECK(!parse({"--rate", "30"}, ini).ok() && !parse({"--rate", "fast"}, ini).ok() && parse({"--race", "--headless", "--rate", "0"}, ini).ok());
  // The focus watch: on for a run played by hand; off for --no-focus-watch and for a measurement (--frame-log, --ticks); never on where nobody plays.
  CHECK(parse({"--race", "--windowed"}, ini).value.watchFocus() && parse({}, ini).value.watchFocus());
  CHECK(!parse({"--race", "--no-focus-watch"}, ini).value.watchFocus() && !parse({"--no-focus-watch"}, ini).value.watchFocus());
  CHECK(!parse({"--race", "--frame-log", "f.csv"}, ini).value.watchFocus() && !parse({"--race", "--ticks", "600"}, ini).value.watchFocus());
  CHECK(!parse({"--race", "--hidden"}, ini).value.watchFocus());
  {   // suspendedForFocus: a window that never had the focus is not suspended; one that had it and lost it is, until it is focused again
    bool ever = false;
    CHECK(!suspendedForFocus(true, false, ever) && !ever);
    CHECK(!suspendedForFocus(true, true, ever) && ever);
    CHECK(suspendedForFocus(true, false, ever));
    CHECK(!suspendedForFocus(true, true, ever) && !suspendedForFocus(false, false, ever));
  }
  auto systemAdapter = parse({"--adapter", ""}, ini);
  CHECK(systemAdapter.ok() && systemAdapter.value.adapter.empty());   // --adapter "" is the system's, over the ini's
  auto sized = parse({"--size", "800x600"}, ini);
  CHECK(sized.ok() && sized.value.width == 800 && sized.value.height == 600 && !sized.value.fullScreen);
  {   // The frame latency (K10 demo race): auto in the ini leaves the default's; 1 or 2 is the ini's for a run played by hand; --frame-latency wins over it; a run nobody plays has none from the ini.
    PlayerSettings two = ini, one = ini;
    two.frameLatency = FrameLatencySetting::Two;
    one.frameLatency = FrameLatencySetting::One;
    const FrameLatencyRequest none, ini2{FrameLatencySetting::Two, FrameLatencySource::Ini}, ini1{FrameLatencySetting::One, FrameLatencySource::Ini};
    const FrameLatencyRequest cli1{FrameLatencySetting::One, FrameLatencySource::CommandLine}, cli2{FrameLatencySetting::Two, FrameLatencySource::CommandLine};
    CHECK(parse({}, ini).value.frameLatency == none);
    CHECK(parse({}, two).value.frameLatency == ini2 && parse({}, one).value.frameLatency == ini1);
    CHECK(parse({"--frame-latency", "1"}, two).value.frameLatency == cli1);
    CHECK(parse({"--frame-latency", "2"}, one).value.frameLatency == cli2);
    CHECK(parse({"--race", "--headless"}, two).ok() && parse({"--race", "--headless"}, two).value.frameLatency == none && parse({"--race", "--hidden"}, two).value.frameLatency == none);
    CHECK(!parse({"--race", "--headless", "--frame-latency", "2"}, two).ok());
  }
  // The settings' defaults are the options' own: a run played by hand with a fresh ini is what it was before the ini, but for the threads, which are the processor's (at most 8: `automaticThreads`).
  const RaceOptions plain;
  const PlayerSettings fresh;
  CHECK(parse({}, fresh).ok() && parse({}, fresh).value.threads == automaticThreads(std::thread::hardware_concurrency()) && parse({"--threads", "3"}, fresh).value.threads == 3);
  CHECK(fresh.rate == plain.rate && fresh.vrr == plain.vrr && fresh.adapter == plain.adapter && fresh.sound == plain.sound && fresh.rumble == plain.rumble && fresh.padLayout == plain.padLayout && fresh.view == plain.view);
  CHECK(fresh.windowWidth == plain.width && fresh.windowHeight == plain.height && fresh.frameLatency == plain.frameLatency.setting);
  PlayerSettings full;
  auto byDefault = parse({}, full);
  CHECK(byDefault.ok() && byDefault.value.fullScreen && byDefault.value.width == 1280);

  // A run nobody plays is the same with and without the ini (and never refused for an ini's windowed-only value).
  const std::vector<std::vector<std::string_view>> unplayed = {
      {"--hidden", "--press", "start@10"}, {"--race", "--headless"}, {"--race", "--shot", "5"}, {"--race", "--expect", "0123456789abcdef"}, {"--menus", "--shot", "3"}};
  for (const auto& args : unplayed) {
    const auto with = parse(args, ini), without = parse(args, PlayerSettings{});
    CHECK(with.ok() && without.ok());
    if (!with.ok() || !without.ok()) continue;
    CHECK(with.value.threads == without.value.threads && with.value.rate == without.value.rate && with.value.vrr == without.value.vrr);
    CHECK(with.value.fullScreen == without.value.fullScreen && with.value.width == without.value.width && with.value.height == without.value.height);
    CHECK(with.value.adapter == without.value.adapter && with.value.sound == without.value.sound && with.value.rumble == without.value.rumble && with.value.padLayout == without.value.padLayout && with.value.view == without.value.view);
  }
}

void testDataRoot(const fs::path& work) {
  const fs::path exe = freshFolder(work, "exe"), old = freshFolder(work, "old"), fallback = work / "fallback";
  fs::remove_all(fallback);
  CHECK(folderWritable(exe));
  CHECK(!folderWritable(work / "no such folder"));

  const DataRoot portable = chooseDataRoot(exe, fallback);
  CHECK(portable.portable && portable.folder == exe && !fs::exists(fallback));
  const DataRoot locked = chooseDataRoot(exe, fallback, [](const fs::path&) { return false; });
  CHECK(!locked.portable && locked.folder == fallback && fs::is_directory(fallback));
  CHECK(!chooseDataRoot({}, fallback).portable);

  // A program inside a Mac application bundle keeps its files in the per-user folder, with no note, even when the bundle can be written (K13 slice 13).
  CHECK(insideAppBundle(fs::path("/Applications/Kamata.app/Contents/Resources/")) && insideAppBundle(fs::path("/Applications/Kamata.app/Contents/MacOS")));
  CHECK(insideAppBundle(fs::path("/Users/someone/Games/Kamata.app/Contents")) && insideAppBundle(fs::path("rel/Kamata.app/Contents/Resources")));
  CHECK(!insideAppBundle(fs::path("/Applications/Kamata.app")) && !insideAppBundle(fs::path("/Users/someone/build/src/host/")) && !insideAppBundle(fs::path()));
  CHECK(!insideAppBundle(fs::path("/Users/someone/Contents/Resources")) && !insideAppBundle(fs::path("/Users/someone/Kamata.app.d/Contents")) && !insideAppBundle(fs::path("/")));
  const fs::path bundleFallback = work / "bundle fallback";
  fs::remove_all(bundleFallback);
  const DataRoot bundled = bundledDataRoot(bundleFallback);
  CHECK(!bundled.portable && bundled.folder == bundleFallback && bundled.note.empty() && fs::is_directory(bundleFallback));
  CHECK(!insideAppBundle(fs::path("/Applications/Kamata.APP/Contents/Resources")) && !insideAppBundle(fs::path("/Applications/Kamata.app/contents/Resources")));   // matched as written
  CHECK(insideAppBundle(fs::path("/Users/someone/foo.app/Contents/build/src/host")));   // a build tree inside a bundle counts as bundled
  const DataRoot noPrefPath = bundledDataRoot({});   // SDL_GetPrefPath gave nothing: no folder, a note that nothing is kept
  CHECK(!noPrefPath.portable && noPrefPath.folder.empty() && noPrefPath.note.find("nothing will be kept") != std::string::npos);
  CHECK(chooseDataRoot(exe, {}, [](const fs::path&) { return false; }).note.find("nothing will be kept") != std::string::npos);

  // The career is copied in once: not when the old folder has none, then copied, then never over the root's own.
  CHECK(adoptOldFile(portable, old, "career.kcar").empty() && !fs::exists(exe / "career.kcar"));
  writeAll(old / "career.kcar", "old career");
  CHECK(!adoptOldFile(portable, old, "career.kcar").empty() && readAll(exe / "career.kcar") == "old career");
  CHECK(readAll(old / "career.kcar") == "old career");   // the old folder is left as it was
  writeAll(exe / "career.kcar", "played since");
  CHECK(adoptOldFile(portable, old, "career.kcar").empty() && readAll(exe / "career.kcar") == "played since");
  CHECK(adoptOldFile(locked, old, "career.kcar").empty());   // the fallback is the old folder's place: nothing to copy
}

// What each kind of run may do at its start: only a run played by hand writes the player's files or shows a dialog; a hidden run given a CHD makes the ini (to name the disc) and sets nothing aside.
void testLaunchPolicy() {
  const PlayerSettings ini;
  const auto policyOf = [&](std::vector<std::string_view> args, bool dropped) { return launchPolicyOf(parse(args, ini).value, dropped); };
  const LaunchPolicy hand = policyOf({}, false);
  CHECK(hand.createSettings && hand.repairBadSettings && hand.showDialogs && hand.windowed && hand.playerFiles);
  const LaunchPolicy hidden = policyOf({"--hidden", "--press", "start@10"}, false);
  CHECK(!hidden.createSettings && !hidden.repairBadSettings && !hidden.showDialogs && hidden.windowed && !hidden.playerFiles);
  const LaunchPolicy hiddenDrop = policyOf({"--hidden", "--press", "start@10"}, true);
  CHECK(hiddenDrop.createSettings && !hiddenDrop.repairBadSettings && !hiddenDrop.showDialogs && !hiddenDrop.playerFiles);
  const LaunchPolicy headless = policyOf({"--race", "--headless"}, true);
  CHECK(!headless.createSettings && !headless.showDialogs && !headless.windowed && !headless.playerFiles);
  const LaunchPolicy shot = policyOf({"--race", "--shot", "5"}, false);
  CHECK(!shot.createSettings && !shot.windowed);

  // The disc request a run makes: the command line's disc, what the policy lets it look at and ask, the dropped CHD read as UTF-8.
  const auto handOptions = parse({"--disc", "C:/games/rr5"}, ini).value;
  const DiscRequest named = discRequestOf(handOptions, launchPolicyOf(handOptions, false), "C:/root", "disc", "");
  CHECK(named.named == fs::path("C:/games/rr5") && named.windowed && named.mayAsk && named.root == fs::path("C:/root") && named.iniDisc == "disc" && named.droppedChd.empty());
  const auto hiddenOptions = parse({"--hidden", "--press", "start@10"}, ini).value;
  const DiscRequest dropped = discRequestOf(hiddenOptions, launchPolicyOf(hiddenOptions, true), "C:/root", "", "C:/Jos\xC3\xA9/rr5.chd");
  CHECK(dropped.windowed && !dropped.mayAsk && dropped.droppedChd == pathFromUtf8("C:/Jos\xC3\xA9/rr5.chd") && dropped.droppedChd.wstring() == L"C:/Jos\u00e9/rr5.chd");
}

// Paths as UTF-8 and back, and a narrow form that never throws (a CJK folder on a Western code page gives none rather than an exception).
void testPathText() {
  const std::string text = "C:/Jos\xC3\xA9/\xE6\x97\xA5\xE6\x9C\xAC/kamata.ini";
  CHECK(utf8Of(pathFromUtf8(text)) == text);
  const auto narrow = narrowPathOf(pathFromUtf8(text));   // depends on the code page: either a faithful narrow form or none
  CHECK(!narrow || fs::path(*narrow) == pathFromUtf8(text));
  CHECK(narrowPathOf(fs::path("C:/plain/disc")) == std::optional<std::string>("C:/plain/disc"));
}

// What a killed start left is swept once it is old enough; a fresh one (another start writing now) and anything else stay.
void testSweep(const fs::path& work) {
  const fs::path root = freshFolder(work, "sweep");
  writeAll(root / "kamata.ini.tmp-123", "half");
  writeAll(root / "kamata.ini.bad.tmp-77", "half");
  writeAll(root / (std::string(kWriteProbePrefix) + "99"), "");
  writeAll(root / "kamata.ini.tmp-456", "being written");
  writeAll(root / "kamata.ini", "[game]\n");
  writeAll(root / "notes.tmp-abc", "not ours");
  fs::create_directories(root / "folder.tmp-5");
  const auto old = fs::file_time_type::clock::now() - std::chrono::hours(1);
  for (const char* name : {"kamata.ini.tmp-123", "kamata.ini.bad.tmp-77", "kamata.ini", "notes.tmp-abc", "folder.tmp-5"}) fs::last_write_time(root / name, old);
  fs::last_write_time(root / (std::string(kWriteProbePrefix) + "99"), old);
  const auto log = sweepLeftovers(root, std::chrono::minutes(10));
  CHECK(log.size() == 3 && !fs::exists(root / "kamata.ini.tmp-123") && !fs::exists(root / "kamata.ini.bad.tmp-77") && !fs::exists(root / (std::string(kWriteProbePrefix) + "99")));
  CHECK(fs::exists(root / "kamata.ini.tmp-456") && fs::exists(root / "kamata.ini") && fs::exists(root / "notes.tmp-abc") && fs::exists(root / "folder.tmp-5"));
}

void testDroppedChd() {
  std::vector<std::string_view> dropped = {"C:\\Downloads\\Ridge Racer V (USA).CHD", "--hidden"};
  CHECK(takeDroppedChd(dropped) == "C:\\Downloads\\Ridge Racer V (USA).CHD" && dropped.size() == 1 && dropped[0] == "--hidden");
  std::vector<std::string_view> replay = {"--race", "race.krpl"};
  CHECK(takeDroppedChd(replay).empty() && replay.size() == 2);
  std::vector<std::string_view> later = {"--hidden", "disc.chd"};
  CHECK(takeDroppedChd(later).empty() && later.size() == 2);   // only the first argument is a drop
  std::vector<std::string_view> none;
  CHECK(takeDroppedChd(none).empty());
}

}  // namespace

// K9 C0: the [graphics] keys, their command-line switches, and the forcing of every run nobody plays.
void testGraphics() {
  using kamata::render::AntiAliasing;
  std::vector<IniProblem> problems;
  // The schema: a fresh file has the three keys at their defaults; every word reads; a bad word names its line.
  const IniDocument fresh = IniDocument::parse(defaultSettingsText(), problems);
  const SettingsRead defaults = readPlayerSettings(fresh);
  CHECK(defaults.problems.empty() && !defaults.settings.rayShadows && !defaults.settings.rayReflections && defaults.settings.antiAliasing == AntiAliasing::Taa);
  CHECK(fresh.value("graphics", "ray_shadows") == std::optional<std::string>("off") && fresh.value("graphics", "ray_reflections") == std::optional<std::string>("off") && fresh.value("graphics", "anti_aliasing") == std::optional<std::string>("taa"));
  const SettingsRead on = readPlayerSettings(IniDocument::parse("[graphics]\nray_shadows = on\nray_reflections = ON\nanti_aliasing = DLAA\n", problems));
  CHECK(on.problems.empty() && on.settings.rayShadows && on.settings.rayReflections && on.settings.antiAliasing == AntiAliasing::Dlaa);
  CHECK(readPlayerSettings(IniDocument::parse("[graphics]\nanti_aliasing = fsr\nray_shadows = off\n", problems)).settings.antiAliasing == AntiAliasing::Fsr);
  const SettingsRead aaOff = readPlayerSettings(IniDocument::parse("[graphics]\nanti_aliasing = OFF\n", problems));   // off: no temporal resolve, Taa kept as the anti-aliasing word
  CHECK(aaOff.problems.empty() && !aaOff.settings.temporal && aaOff.settings.antiAliasing == AntiAliasing::Taa && defaults.settings.temporal);
  const SettingsRead bad = readPlayerSettings(IniDocument::parse("[graphics]\nray_shadows = sometimes\nanti_aliasing = dlss\n", problems));
  CHECK(bad.problems.size() == 2 && bad.problems[0].line == 2 && bad.problems[1].line == 3 && !bad.settings.rayShadows && bad.settings.antiAliasing == AntiAliasing::Taa);
  // [display] frame_latency: a fresh file says auto; auto, 1 and 2 read (in any case); anything else names its line and a repaired file sets it back to auto.
  CHECK(fresh.value("display", "frame_latency") == std::optional<std::string>("auto") && defaults.settings.frameLatency == FrameLatencySetting::Auto);
  CHECK(readPlayerSettings(IniDocument::parse("[display]\nframe_latency = 1\n", problems)).settings.frameLatency == FrameLatencySetting::One);
  CHECK(readPlayerSettings(IniDocument::parse("[display]\nframe_latency = 2\n", problems)).settings.frameLatency == FrameLatencySetting::Two);
  CHECK(readPlayerSettings(IniDocument::parse("[display]\nframe_latency = AUTO\n", problems)).settings.frameLatency == FrameLatencySetting::Auto);
  for (const char* word : {"0", "3", "fast", "", "1.5"}) {
    const SettingsRead badLatency = readPlayerSettings(IniDocument::parse(std::string("[display]\nframe_latency = ") + word + "\n", problems));
    CHECK(badLatency.problems.size() == 1 && badLatency.problems[0].line == 2 && badLatency.settings.frameLatency == FrameLatencySetting::Auto);
  }
  CHECK(repairedSettings("[display]\nframe_latency = 7\n").value("display", "frame_latency") == std::optional<std::string>("auto"));
  // A repaired file sets a bad value back to its default; an older file gets the keys added.
  CHECK(readPlayerSettings(repairedSettings("[graphics]\nanti_aliasing = dlss\n")).settings.antiAliasing == AntiAliasing::Taa);
  IniDocument old = IniDocument::parse("[display]\nfullscreen = false\n", problems);
  const std::vector<std::string> added = addMissingSettings(old);
  CHECK(std::find(added.begin(), added.end(), "ray_shadows") != added.end() && std::find(added.begin(), added.end(), "anti_aliasing") != added.end());

  PlayerSettings ini;
  ini.rayShadows = true;
  ini.rayReflections = true;
  ini.antiAliasing = AntiAliasing::Fsr;
  const auto carried = [](const RaceOptions& o) {
    kamata::render::Settings s;
    carryGraphicsChoices(o, s);
    return s;
  };
  // A run played by hand takes the ini's values; the switches win over them, each way.
  auto hand = parse({}, ini);
  CHECK(hand.ok() && hand.value.rayShadows && hand.value.rayReflections && hand.value.antiAliasing == AntiAliasing::Fsr);
  const kamata::render::Settings handSettings = carried(hand.value);
  CHECK(handSettings.rayShadows && handSettings.rayReflections && carriedAntiAliasing(hand.value) == AntiAliasing::Fsr);
  auto undone = parse({"--no-ray-shadows", "--no-ray-reflections", "--anti-aliasing", "taa"}, ini);
  CHECK(undone.ok() && !undone.value.rayShadows && !undone.value.rayReflections && undone.value.antiAliasing == AntiAliasing::Taa);
  auto only = parse({"--ray-reflections"}, PlayerSettings{});
  CHECK(only.ok() && !only.value.rayShadows && only.value.rayReflections && only.value.antiAliasing == AntiAliasing::Taa);
  CHECK(!parse({"--ray-shadows", "--no-ray-shadows"}, ini).ok() && !parse({"--no-ray-reflections", "--ray-reflections"}, ini).ok());
  CHECK(!parse({"--anti-aliasing", "dlss"}, ini).ok() && !parse({"--anti-aliasing"}, ini).ok());
  {   // RT piece S: [graphics] lighting = game|rt and --rt-lighting / --no-rt-lighting, as the K9 keys
    using kamata::render::Lighting;
    CHECK(defaults.settings.lighting == Lighting::Game && fresh.value("graphics", "lighting") == std::optional<std::string>("game"));
    CHECK(readPlayerSettings(IniDocument::parse("[graphics]\nlighting = RT\n", problems)).settings.lighting == Lighting::Rt);
    CHECK(readPlayerSettings(IniDocument::parse("[graphics]\nlighting = game\n", problems)).settings.lighting == Lighting::Game);
    for (const char* word : {"on", "ray traced", "", "1"}) {   // an unknown word names its line, keeps the default, and a repaired file sets it back to game
      const SettingsRead refused = readPlayerSettings(IniDocument::parse(std::string("[graphics]\nlighting = ") + word + "\n", problems));
      CHECK(refused.problems.size() == 1 && refused.problems[0].line == 2 && refused.settings.lighting == Lighting::Game);
    }
    CHECK(repairedSettings("[graphics]\nlighting = nice\n").value("graphics", "lighting") == std::optional<std::string>("game"));
    IniDocument older = IniDocument::parse("[graphics]\nray_shadows = off\n", problems);
    const std::vector<std::string> addedLighting = addMissingSettings(older);
    CHECK(std::find(addedLighting.begin(), addedLighting.end(), "lighting") != addedLighting.end());
    CHECK(RaceOptions{}.lighting == Lighting::Game && kamata::render::Settings{}.lighting == Lighting::Game && !PlayerSettings{}.rayShadows);

    PlayerSettings rt = ini;
    rt.lighting = Lighting::Rt;
    auto byHand = parse({}, rt);   // a run played by hand takes the ini; the switches win over it, each way
    CHECK(byHand.ok() && byHand.value.lighting == Lighting::Rt && carried(byHand.value).lighting == Lighting::Rt);
    CHECK(parse({"--no-rt-lighting"}, rt).value.lighting == Lighting::Game);
    CHECK(parse({"--rt-lighting"}, PlayerSettings{}).value.lighting == Lighting::Rt);
    CHECK(!parse({"--rt-lighting", "--no-rt-lighting"}, rt).ok() && !parse({"--no-rt-lighting", "--rt-lighting"}, rt).ok());
    const std::vector<std::vector<std::string_view>> nobodyPlays = {
        {"--hidden", "--press", "start@10"}, {"--race", "--headless"}, {"--race", "--deterministic"}, {"--fast-forward"}, {"--race", "--shot", "5"}, {"--race", "--expect", "0123456789abcdef"}, {"--menus", "--shot", "3"}};
    for (const auto& args : nobodyPlays) {   // every run nobody plays has the game's lighting whatever the ini says
      const auto run = parse(args, rt);
      CHECK(run.ok() && run.value.lighting == Lighting::Game && carried(run.value).lighting == Lighting::Game);
    }
    const auto tracedShot = parse({"--race", "--shot", "5", "--rt-lighting"}, rt);   // ...unless the switch is given
    CHECK(tracedShot.ok() && tracedShot.value.lighting == Lighting::Rt && carried(tracedShot.value).lighting == Lighting::Rt);
    CHECK(!parse({"--race", "--headless", "--rt-lighting"}, rt).ok());
  }
  // The defaults of the options and the render settings are off and the own TAA.
  const RaceOptions plain;
  const kamata::render::Settings render;
  CHECK(!plain.rayShadows && !plain.rayReflections && plain.antiAliasing == AntiAliasing::Taa && !render.rayShadows && !render.rayReflections);

  // Every run nobody plays has them off and the own TAA whatever the ini says, in the options and in what reaches the renderer.
  const std::vector<std::vector<std::string_view>> unplayed = {
      {"--hidden", "--press", "start@10"}, {"--race", "--headless"}, {"--race", "--deterministic"}, {"--fast-forward"}, {"--race", "--shot", "5"}, {"--race", "--expect", "0123456789abcdef"}, {"--menus", "--shot", "3"}};
  for (const auto& args : unplayed) {
    const auto run = parse(args, ini);
    CHECK(run.ok());
    if (!run.ok()) continue;
    const kamata::render::Settings s = carried(run.value);
    CHECK(!run.value.rayShadows && !run.value.rayReflections && run.value.antiAliasing == AntiAliasing::Taa);
    CHECK(!s.rayShadows && !s.rayReflections && carriedAntiAliasing(run.value) == AntiAliasing::Taa);
  }
  // Ray tracing enters such a run by its own switches alone; the anti-aliasing never (it is refused, and forced to the own TAA if an option were set by a caller).
  const auto traced = parse({"--race", "--shot", "5", "--ray-shadows", "--ray-reflections"}, ini);
  CHECK(traced.ok() && traced.value.rayShadows && traced.value.rayReflections && carried(traced.value).rayShadows && carried(traced.value).rayReflections);
  CHECK(parse({"--race", "--expect", "0123456789abcdef", "--ray-shadows"}, ini).value.rayShadows);
  CHECK(!parse({"--race", "--shot", "5", "--anti-aliasing", "dlaa"}, ini).ok() && !parse({"--race", "--headless", "--anti-aliasing", "fsr"}, ini).ok() && !parse({"--race", "--headless", "--ray-shadows"}, ini).ok() && !parse({"--race", "--headless", "--texture-filtering", "on"}, ini).ok());
  CHECK(parse({"--race", "--shot", "5", "--anti-aliasing", "taa"}, ini).ok());
  {   // the developer's switch (K9 AA1, V5) lets a shot or a deterministic run draw with the chosen anti-aliasing; a run with no device still refuses it, and without the switch the run is the own TAA's
    const auto dev = parse({"--race", "--shot", "5", "--dev-anti-aliasing", "--anti-aliasing", "fsr"}, ini);
    CHECK(dev.ok() && carriedAntiAliasing(dev.value) == AntiAliasing::Fsr);
    CHECK(!parse({"--race", "--headless", "--dev-anti-aliasing", "--anti-aliasing", "fsr"}, ini).ok());
    CHECK(carriedAntiAliasing(parse({"--race", "--shot", "5"}, ini).value) == AntiAliasing::Taa);
  }
  {   // K10 draw steps: the developer's choice of the pixel shader's stencil reference: auto by default, off and on named, anything else and a run with no device refused
    CHECK(!parse({"--race", "--shot", "5"}, ini).value.devCarSplit.has_value());   // not given: the backend's default (on for Metal, off for Direct3D 12)
    CHECK(parse({"--race", "--shot", "5", "--dev-car-split", "on"}, ini).value.devCarSplit == true);
    CHECK(parse({"--race", "--shot", "5", "--dev-car-split", "off"}, ini).value.devCarSplit == false);
    CHECK(!parse({"--race", "--shot", "5", "--dev-car-split", "x"}, ini).ok());
    CHECK(!parse({"--race", "--shot", "5", "--dev-car-split"}, ini).ok());
    CHECK(!parse({"--race", "--headless", "--dev-car-split", "off"}, ini).ok() && !parse({"--race", "--headless", "--dev-car-split", "on"}, ini).ok() && parse({"--race", "--headless"}, ini).ok());
    CHECK(!parse({"--race", "--shot", "5", "--dev-warmup", "on"}, ini).ok());   // removed after round 9 (render-frame.md 2b)
    for (const char* gone : {"--dev-lean", "--dev-dof-fold"})   // removed when the lean paths and the fold became the only ones (the PC's A/B, owner 2026-12-09)
      CHECK(!parse({"--race", "--shot", "5", gone, "on"}, ini).ok());
    CHECK(parse({"--race", "--shot", "5"}, ini).value.devStencilRef == StencilRefChoice::Auto);
    CHECK(parse({"--race", "--shot", "5", "--dev-stencil-ref", "off"}, ini).value.devStencilRef == StencilRefChoice::Off);
    CHECK(parse({"--race", "--shot", "5", "--dev-stencil-ref", "on"}, ini).value.devStencilRef == StencilRefChoice::On);
    CHECK(parse({"--race", "--shot", "5", "--dev-stencil-ref", "auto"}, ini).value.devStencilRef == StencilRefChoice::Auto);
    CHECK(!parse({"--race", "--shot", "5", "--dev-stencil-ref", "maybe"}, ini).ok() && !parse({"--race", "--shot", "5", "--dev-stencil-ref"}, ini).ok());
    CHECK(!parse({"--race", "--headless", "--dev-stencil-ref", "off"}, ini).ok());
    // `on` forces the shader onto a device that may refuse it, and the debug layer ends the run at the first submit: refused with either layer switch; `off` and `auto` go with them
    CHECK(!parse({"--race", "--shot", "5", "--dev-stencil-ref", "on", "--debug"}, ini).ok());
    CHECK(!parse({"--race", "--shot", "5", "--dev-stencil-ref", "on", "--gpu-validation"}, ini).ok());
    CHECK(!parse({"--race", "--shot", "5", "--debug", "--dev-stencil-ref", "on"}, ini).ok());
    CHECK(parse({"--race", "--shot", "5", "--dev-stencil-ref", "off", "--debug"}, ini).ok());
    CHECK(parse({"--race", "--shot", "5", "--dev-stencil-ref", "on"}, ini).ok());
  }
  {   // [graphics] texture_filtering: on in a fresh file (the player's default), off by word, a bad word names its line; --texture-filtering on|off wins; every run nobody plays has it off unless the switch says on
    CHECK(defaults.settings.textureFiltering && fresh.value("graphics", "texture_filtering") == std::optional<std::string>("on") && PlayerSettings{}.textureFiltering);
    CHECK(!readPlayerSettings(IniDocument::parse("[graphics]\ntexture_filtering = OFF\n", problems)).settings.textureFiltering && readPlayerSettings(IniDocument::parse("[graphics]\ntexture_filtering = on\n", problems)).settings.textureFiltering);
    const SettingsRead badFiltering = readPlayerSettings(IniDocument::parse("[graphics]\ntexture_filtering = lots\n", problems));
    CHECK(badFiltering.problems.size() == 1 && badFiltering.problems[0].line == 2 && badFiltering.settings.textureFiltering);
    CHECK(readPlayerSettings(repairedSettings("[graphics]\ntexture_filtering = lots\n")).settings.textureFiltering);
    const auto filteringRow = std::find_if(settingsRows().begin(), settingsRows().end(), [](const SettingsRow& r) { return r.key == "texture_filtering"; });
    CHECK(filteringRow != settingsRows().end() && filteringRow->when == SettingWhen::NextRace && !filteringRow->needsRayQueries && filteringRow->page == SettingsPage::Graphics && filteringRow->label == "Texture filtering");
    const RaceOptions nothing;
    CHECK(!nothing.textureFiltering && !kamata::render::Settings{}.textureFiltering);   // the options' and the renderer's own defaults are off
    const auto played = parse({}, ini);   // a run played by hand: the ini's choice, and the switch wins each way
    CHECK(played.ok() && played.value.textureFiltering && carried(played.value).textureFiltering);
    PlayerSettings offIni;
    offIni.textureFiltering = false;
    CHECK(!parse({}, offIni).value.textureFiltering && parse({"--texture-filtering", "on"}, offIni).value.textureFiltering && !parse({"--texture-filtering", "off"}, ini).value.textureFiltering);
    CHECK(!parse({"--texture-filtering", "on", "--texture-filtering", "off"}, ini).ok() && parse({"--texture-filtering", "on", "--texture-filtering", "on"}, ini).ok());
    CHECK(!parse({"--texture-filtering"}, ini).ok() && !parse({"--texture-filtering", "lots"}, ini).ok());
    for (const auto& args : unplayed) {   // (the ini says on, `ini` above): off, in the options and in what reaches the renderer
      const auto run = parse(args, ini);
      CHECK(run.ok() && !run.value.textureFiltering && !carried(run.value).textureFiltering);
    }
    {   // the menu's live choice reaches the options the next race is loaded with, and from them its render settings
      RaceOptions next = parse({}, offIni).value;
      useGraphicsChoice(next, GraphicsChoice::TextureFiltering, true);
      useGraphicsChoice(next, GraphicsChoice::RayShadows, true);
      useGraphicsChoice(next, GraphicsChoice::RayReflections, true);
      useGraphicsChoice(next, GraphicsChoice::Lighting, true);
      const kamata::render::Settings s = carried(next);
      CHECK(s.textureFiltering && s.rayShadows && s.rayReflections && s.lighting == kamata::render::Lighting::Rt);
      useGraphicsChoice(next, GraphicsChoice::TextureFiltering, false);
      useGraphicsChoice(next, GraphicsChoice::Lighting, false);
      CHECK(!carried(next).textureFiltering && carried(next).lighting == kamata::render::Lighting::Game && carried(next).rayShadows);
    }
    const auto shotOn = parse({"--race", "--shot", "5", "--texture-filtering", "on"}, offIni);   // ...unless the switch is given
    CHECK(shotOn.ok() && shotOn.value.textureFiltering && carried(shotOn.value).textureFiltering);
    CHECK(parse({"--fast-forward", "--texture-filtering", "on"}, ini).value.textureFiltering && !parse({"--fast-forward"}, ini).value.textureFiltering);
  }
  {   // [graphics] texture_compression: the same rules (on for the player, D2; off in every run nobody plays unless the switch says on, so the pins never see it)
    CHECK(defaults.settings.textureCompression && fresh.value("graphics", "texture_compression") == std::optional<std::string>("on") && PlayerSettings{}.textureCompression);
    CHECK(!readPlayerSettings(IniDocument::parse("[graphics]\ntexture_compression = off\n", problems)).settings.textureCompression);
    const SettingsRead bad = readPlayerSettings(IniDocument::parse("[graphics]\ntexture_compression = lots\n", problems));
    CHECK(bad.problems.size() == 1 && bad.problems[0].line == 2 && bad.settings.textureCompression);
    const auto row = std::find_if(settingsRows().begin(), settingsRows().end(), [](const SettingsRow& r) { return r.key == "texture_compression"; });
    CHECK(row != settingsRows().end() && row->when == SettingWhen::NextRace && !row->needsRayQueries && row->page == SettingsPage::Graphics && row->label == "Texture compression");
    CHECK(!RaceOptions{}.textureCompression && !kamata::render::Settings{}.textureCompression);
    const auto played = parse({}, ini);
    CHECK(played.ok() && played.value.textureCompression && carried(played.value).textureCompression);
    PlayerSettings offIni;
    offIni.textureCompression = false;
    CHECK(!parse({}, offIni).value.textureCompression && parse({"--texture-compression", "on"}, offIni).value.textureCompression && !parse({"--texture-compression", "off"}, ini).value.textureCompression);
    for (const auto& args : unplayed) {
      const auto run = parse(args, ini);
      CHECK(run.ok() && !run.value.textureCompression && !carried(run.value).textureCompression);
    }
    CHECK(!parse({"--fast-forward"}, ini).value.textureCompression);
    RaceOptions next = parse({}, offIni).value;   // the menu's live choice reaches the next race's render settings
    useGraphicsChoice(next, GraphicsChoice::TextureCompression, true);
    CHECK(carried(next).textureCompression && !carried(next).rayShadows);
    useGraphicsChoice(next, GraphicsChoice::TextureCompression, false);
    CHECK(!carried(next).textureCompression);
  }
  CHECK(!parse({"--fast-forward", "--anti-aliasing", "fsr"}, ini).ok() && parse({"--fast-forward", "--ray-shadows"}, ini).value.rayShadows);
  CHECK(!parse({"--anti-aliasing", "taa", "--anti-aliasing", "fsr"}, ini).ok() && parse({"--anti-aliasing", "fsr", "--anti-aliasing", "fsr"}, ini).ok());
  RaceOptions forced = traced.value;
  forced.antiAliasing = AntiAliasing::Fsr;
  RaceOptions fast = forced;
  fast.fastForward = true;   // playedByHand() is true for a fast-forward run: it is still forced to the own TAA
  fast.hidden = false;
  fast.deterministic = false;
  fast.shot.reset();
  fast.headless = false;
  fast.expect.clear();
  CHECK(carriedAntiAliasing(fast) == AntiAliasing::Taa);   // a caller that sets the option on a deterministic run still draws the own TAA
  CHECK(carriedAntiAliasing(forced) == AntiAliasing::Taa);
}

int main(int argc, char** argv) {
  const fs::path work = argc > 1 ? fs::path(argv[1]) : fs::current_path() / "host_settings_tmp";   // ctest runs it in the build tree's tests folder
  std::error_code cleared;
  fs::remove_all(work, cleared);   // a run starts from an empty folder: what an earlier run left (a stale sweep, an old ini) must not decide this one
  fs::create_directories(work);
  testIniDocument();
  testIniWriting(work);
  testSettingsShown();
  testSettingsRows();
  testSchema();
  testSettingsFile(work);
  testOptionsOverIni();
  testGraphics();
  testDataRoot(work);
  testLaunchPolicy();
  testPathText();
  testSweep(work);
  testDroppedChd();
  std::printf("%s (%d failures)\n", g_failures == 0 ? "ok" : "FAILED", g_failures);
  return g_failures == 0 ? 0 : 1;
}
