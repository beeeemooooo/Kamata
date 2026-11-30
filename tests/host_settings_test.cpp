// The portable launch's settings and data root with no disc (docs/status/k8/portable-launch.md 1 and 2): kamata.ini parsed and edited with its comments kept, its schema and defaults, the file made,
// read, left alone or set aside, the command line over the ini (and no ini in a run nobody plays), the data root's choice and the career copied in once, and the dropped CHD taken off the arguments.
#include <algorithm>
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
#include "host/options.h"
#include "host/path_text.h"
#include "host/player_settings.h"
#include "host/settings_file.h"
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
  for (const char* bad : {"[display]\nrate = 30\n", "[display]\nwindow_size = 0x10\n", "[display]\nvrr = maybe\n", "[game]\ncareer =\n"}) {
    CHECK(readPlayerSettings(IniDocument::parse(bad, problems)).problems.size() == 1);
  }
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

  CHECK(resolveSettingPath("C:/root", "") == fs::path());
  CHECK(resolveSettingPath("C:/root", "disc") == fs::path("C:/root") / "disc");
  CHECK(resolveSettingPath("C:/root", "D:/games/rr5.chd") == fs::path("D:/games/rr5.chd"));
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
  CHECK(parse({"--rear-mirror"}, PlayerSettings{}).value.view.rearMirror && !parse({}, PlayerSettings{}).value.view.rearMirror && !parse({"--rear-mirror", "--no-rear-mirror"}, ini).ok());
  auto gameLayout = parse({"--pad-layout", "game"}, ini);   // the command line wins over the ini's layout
  CHECK(gameLayout.ok() && gameLayout.value.padLayout == PadLayout::Game);
  CHECK(!parse({"--pad-layout", "triggers"}, ini).ok());
  CHECK(hand.ok() && hand.value.threads == 4 && hand.value.rate == RateChoice(144) && hand.value.vrr && !hand.value.fullScreen);
  CHECK(hand.ok() && hand.value.width == 1600 && hand.value.height == 900 && hand.value.adapter == "Radeon" && !hand.value.sound && !hand.value.rumble);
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
  CHECK(!parse({"--race", "--shot", "5", "--anti-aliasing", "dlaa"}, ini).ok() && !parse({"--race", "--headless", "--anti-aliasing", "fsr"}, ini).ok() && !parse({"--race", "--headless", "--ray-shadows"}, ini).ok());
  CHECK(parse({"--race", "--shot", "5", "--anti-aliasing", "taa"}, ini).ok());
  {   // the developer's switch (K9 AA1, V5) lets a shot or a deterministic run draw with the chosen anti-aliasing; a run with no device still refuses it, and without the switch the run is the own TAA's
    const auto dev = parse({"--race", "--shot", "5", "--dev-anti-aliasing", "--anti-aliasing", "fsr"}, ini);
    CHECK(dev.ok() && carriedAntiAliasing(dev.value) == AntiAliasing::Fsr);
    CHECK(!parse({"--race", "--headless", "--dev-anti-aliasing", "--anti-aliasing", "fsr"}, ini).ok());
    CHECK(carriedAntiAliasing(parse({"--race", "--shot", "5"}, ini).value) == AntiAliasing::Taa);
  }
  {   // K10 draw steps: the developer's choice of the pixel shader's stencil reference: auto by default, off and on named, anything else and a run with no device refused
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
