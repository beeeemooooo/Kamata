// The host's race composition that needs no disc (docs/behaviour/host-race.md): the command line, the designed default race, the replay opened and read for the inputs of
// its ticks, and what is refused. The run itself, over a disc, is the ctest `v1_race_replay` (`kamata --race --headless`) and the `host_race_*` command-line tests.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "check.h"
#include "career/record.h"
#include "host/record_sound_steps.h"
#include "host/sound_steps.h"
#include "sim/sound_master.h"
#include "core/race_mode.h"
#include "core/replay.h"
#include "assets/render_assets.h"
#include "host/controller_sample.h"
#include "host/default_race.h"
#include "host/file_bytes.h"
#include "host/frame_builder.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/picture_series.h"
#include "host/shot_range.h"
#include "host/view_presses.h"
#include "host/race_modes.h"
#include "host/pacing_choice.h"
#include "host/race_command.h"
#include "host/race_start.h"
#include "host/race_load.h"
#include "host/race_source.h"
#include "host/tick_step.h"
#include "host/replay_input.h"
#include "sim/race_pause_stage.h"
#include "load/race_selection.h"
#include "view/view_facts.h"

int g_failures = 0;

using namespace kamata;

static host::RaceOptions parsed(std::vector<std::string_view> args, bool expectOk = true) {
  const auto options = host::parseRaceOptions(args);
  CHECK(options.ok() == expectOk);
  return options.value;
}

static void theCommandLineIsRead() {
  const host::RaceOptions plain = parsed({"--race"});
  CHECK(plain.replay.empty() && plain.disc.empty() && !plain.headless && plain.expect.empty() && plain.maxTicks == UINT64_MAX && plain.threads == 8);
  const host::RaceOptions full = parsed({"--race", "a.krpl", "--headless", "--disc", "game.chd", "--expect", "00000000000000FF", "--ticks", "100", "--threads", "4", "--size", "640x448"});
  CHECK(full.replay == "a.krpl" && full.disc == "game.chd" && full.headless && full.expect == "00000000000000ff" && full.maxTicks == 100 && full.threads == 4 && full.width == 640 && full.height == 448);
  const host::RaceOptions windowed = parsed({"--race", "--hidden", "--rate", "240", "--frame-log", "f.csv", "--adapter", "AMD", "--debug"});
  CHECK(windowed.hidden && windowed.rate == host::RateChoice(240) && windowed.frameLog == "f.csv" && windowed.adapter == "AMD" && windowed.debug && !windowed.headless && !windowed.vrr);
  CHECK(parsed({"--race", "--vrr"}).vrr);
  CHECK(plain.sound && !parsed({"--race", "--no-sound"}).sound && !parsed({"--race", "--headless", "--no-sound"}).sound);   // --no-sound is the device's only: any run takes it
  // K6 H1b: the designed race's mode, direction, time of day and laps; --two-players is --mode two-players.
  const host::RaceOptions chosen = parsed({"--race", "--mode", "time-attack", "--reverse", "--time-of-day", "evening", "--laps", "2"});
  CHECK(chosen.mode == host::raceModeIndexOf("time-attack") && chosen.reverse && chosen.timeOfDay == 1 && chosen.laps == 2);
  CHECK(parsed({"--race", "--two-players"}).mode == host::raceModeIndexOf("two-players") && parsed({"--race", "--mode", "two-players", "--two-players"}).mode == host::raceModeIndexOf("two-players"));
  CHECK(!plain.mode && !plain.reverse && !plain.timeOfDay && !plain.laps);
  CHECK(plain.displayLatency == 2 && parsed({"--race", "--latency", "0"}).displayLatency == 0 && parsed({"--race", "--latency", "3"}).displayLatency == 3);
  // The deterministic run: --shot implies it, makes the picture the game's own 640 x 448 unless --size says otherwise, and names a file.
  const host::RaceOptions shot = parsed({"--race", "--shot", "600"});
  CHECK(shot.deterministic && shot.shot == 600 && shot.width == 640 && shot.height == 448 && shot.out == "shot.png" && !shot.picturesPerTick);
  const host::RaceOptions shotSized = parsed({"--race", "--shot", "5", "--out", "a.png", "--size", "320x224", "--pictures-per-tick", "4"});
  CHECK(shotSized.width == 320 && shotSized.height == 224 && shotSized.out == "a.png" && shotSized.picturesPerTick == 4u);
  // The temporal resolve: on in the windowed and deterministic runs, off in a shot unless --taa asks for it, and --no-taa turns it off anywhere (the owner's comparisons, 2026-11-08).
  CHECK(parsed({"--race"}).temporal && parsed({"--race", "--deterministic"}).temporal && !shot.temporal);
  CHECK(parsed({"--race", "--shot", "5", "--taa"}).temporal && !parsed({"--race", "--no-taa"}).temporal && !parsed({"--race", "--shot", "5", "--no-taa"}).temporal);
  CHECK(parsed({"--race", "--shot", "5", "--check-inputs"}).checkInputs && parsed({"--race", "--deterministic", "--check-inputs"}).checkInputs && !shot.checkInputs);
  const host::RaceOptions det = parsed({"--race", "--deterministic"});
  CHECK(det.deterministic && !det.shot && det.width == 640 && det.out.empty());
  const host::RaceOptions resized = parsed({"--race", "--resize-at", "30", "800x600"});
  CHECK(resized.resizeAt && resized.resizeAt->afterPictures == 30 && resized.resizeAt->width == 800 && resized.resizeAt->height == 600 && !plain.resizeAt);
  // --remove-device-at N (the developer's test of the device-lost path): a picture count, 0 included.
  CHECK(parsed({"--race", "--remove-device-at", "30"}).removeDeviceAt == 30u && parsed({"--race", "--remove-device-at", "0"}).removeDeviceAt == 0u && !plain.removeDeviceAt);
  // --settings-hold T:N (the developer's hold of the windowed run, settings plan S1): a tick and a count of pictures, 0 included.
  const host::RaceOptions held = parsed({"--race", "--settings-hold", "120:600"});
  CHECK(held.settingsHold && held.settingsHold->tick == 120 && held.settingsHold->pictures == 600 && !plain.settingsHold);
  CHECK(parsed({"--race", "--settings-hold", "0:0"}).settingsHold.has_value());
  // --live-rate P:RATE (the developer's check of the live rate change, S1b): a picture count and a rate as --rate spells it.
  const host::RaceOptions liveRate = parsed({"--race", "--live-rate", "100:120"});
  CHECK(liveRate.liveRateAt && liveRate.liveRateAt->pictures == 100 && liveRate.liveRateAt->rate == host::RateChoice(120) && !plain.liveRateAt);
  CHECK(parsed({"--race", "--live-rate", "5:uncapped"}).liveRateAt->rate.isUncapped() && parsed({"--race", "--live-rate", "5:0"}).liveRateAt->rate.isDisplay());
  // --scene-parts N (K10 deck pacing): none given is the renderer's default; 0 to 8 is taken, the windowed and the deterministic run have it.
  CHECK(!plain.sceneParts && parsed({"--race", "--scene-parts", "3"}).sceneParts == 3u && parsed({"--race", "--scene-parts", "0"}).sceneParts == 0u && parsed({"--race", "--deterministic", "--scene-parts", "1"}).sceneParts == 1u);
  // The replay may come before or after the options.
  CHECK(parsed({"--headless", "--race", "b.krpl"}).replay == "b.krpl");
  // Without --race the command is the flow (the logo, the title, the demo, then the default race), windowed; --press-start-at is its own option.
  const host::RaceOptions flowing = parsed({});
  CHECK(flowing.flow && !flowing.pressStartAt && !flowing.headless && !plain.flow && !plain.pressStartAt);
  // The game's menus are the flow's (fast boot C): `--menus` changes nothing there, and the menus' own switches (--browse, --screen, --save, --menus-states) need no `--menus`.
  CHECK(flowing.menus && parsed({"--menus"}).menus && parsed({"--menus"}).flow && !plain.menus);
  const host::RaceOptions browsing = parsed({"--browse", "--screen", "options", "--menus-states", "--save", "c.kcar"});
  CHECK(browsing.flow && browsing.menus && browsing.browse && browsing.menuScreen == "options" && browsing.logStates && browsing.save == "c.kcar");
  CHECK(parsed({"--menus", "--shot", "5"}).menus && !parsed({"--menus", "--shot", "5"}).flow);   // the menus' shot is still `--menus --shot`
  // Who plays: a shown window with no hash to reproduce; only that run vibrates the controller, and --no-rumble turns it off (every test launch has it).
  CHECK(flowing.playedByHand() && flowing.vibration() == host::Vibration::On && plain.playedByHand() && plain.vibration() == host::Vibration::On && parsed({"--no-rumble"}).vibration() == host::Vibration::Off && parsed({"--no-rumble"}).playedByHand());
  CHECK(!parsed({"--race", "--hidden"}).playedByHand() && parsed({"--race", "--hidden"}).vibration() == host::Vibration::Off && parsed({"--race", "--expect", "00000000000000ff"}).vibration() == host::Vibration::Off);
  CHECK(parsed({"--race", "--headless"}).vibration() == host::Vibration::Off && parsed({"--race", "--deterministic"}).vibration() == host::Vibration::Off);
  // Full screen: by default a run played by hand with no size of its own; --windowed and --fullscreen say it, and a hidden, headless, deterministic or sized run is a window.
  CHECK(flowing.fullScreen && plain.fullScreen && !parsed({"--windowed"}).fullScreen && parsed({"--fullscreen"}).fullScreen && parsed({"--race", "--fullscreen", "--fullscreen"}).fullScreen);
  CHECK(!parsed({"--race", "--size", "800x600"}).fullScreen && !parsed({"--race", "--resize-at", "30", "800x600"}).fullScreen && !parsed({"--race", "--hidden"}).fullScreen);
  CHECK(!parsed({"--race", "--headless"}).fullScreen && !parsed({"--race", "--shot", "5"}).fullScreen && !parsed({"--race", "--expect", "00000000000000ff"}).fullScreen);
  CHECK(plain.record.empty() && parsed({"--race", "--record", "r.krpl"}).record == "r.krpl" && parsed({"--record", "r.krpl"}).record == "r.krpl");
  const host::RaceOptions scripted = parsed({"--hidden", "--press-start-at", "20", "--ticks", "10", "--disc", "d"});
  CHECK(scripted.flow && scripted.pressStartAt == 20u && scripted.hidden && scripted.maxTicks == 10 && scripted.disc == "d");
  // --press BUTTON@TICK (ours): the flow's controls in a run that has none; a hidden flow with it needs no --press-start-at.
  const host::RaceOptions pressed = parsed({"--hidden", "--press", "start@20", "--press", "down@30", "--press", "escape@1234"});
  CHECK(pressed.flow && pressed.script.size() == 3 && pressed.script[0].button == host::ScriptedButton::Start && pressed.script[0].tick == 20 && pressed.script[1].button == host::ScriptedButton::Down &&
        pressed.script[2].button == host::ScriptedButton::Escape && pressed.script[2].tick == 1234 && !pressed.pressStartAt && plain.script.empty());
}

static void theScriptHoldsEachPressForAFewTicks() {
  const std::vector<host::ScriptedPress> script = {{host::ScriptedButton::Start, 10}, {host::ScriptedButton::Down, 11}, {host::ScriptedButton::Escape, 20}};
  CHECK(!host::scriptedControls(script, 9).start && host::scriptedControls(script, 10).start && !host::scriptedControls(script, 10).down);
  CHECK(host::scriptedControls(script, 11).start && host::scriptedControls(script, 11).down && host::scriptedControls(script, 12).down && !host::scriptedControls(script, 13).start && !host::scriptedControls(script, 14).down);
  const host::ControlState escape = host::scriptedControls(script, 21);
  CHECK(escape.escape && escape.back && !escape.start && !host::scriptedControls(script, 20 + host::kPressTicks).escape);
  CHECK(host::scriptedButtonOf("confirm") == host::ScriptedButton::Confirm && !host::scriptedButtonOf("jump"));
  // The race's view button (ours, `--race-press view@T`): the controls' Triangle for the same few ticks, and nothing else of the controls.
  const std::vector<host::ScriptedPress> view = {{host::ScriptedButton::View, 60}};
  CHECK(host::scriptedButtonOf("view") == host::ScriptedButton::View && !host::scriptedControls(view, 59).triangle && host::scriptedControls(view, 60).triangle &&
        host::scriptedControls(view, 59 + host::kPressTicks).triangle && !host::scriptedControls(view, 60 + host::kPressTicks).triangle && !host::scriptedControls(view, 60).start);
}

// The recording options of the deterministic run (ours): the command lines that are accepted and what they set, and the combinations that are refused.
static void theRecordingOptionsAreReadAndTheirCombinationsChecked() {
  const host::RaceOptions plain = parsed({"--race"});
  CHECK(!plain.autodrive && !plain.shotRange && plain.soundOut.empty() && plain.raceScript.empty() && plain.viewPressTicks.empty());
  // --autodrive and --race-press view@T: the deterministic run and the headless run only.
  CHECK(parsed({"--race", "--headless", "--autodrive"}).autodrive && parsed({"--race", "--deterministic", "--autodrive"}).autodrive && parsed({"--race", "a.krpl", "--headless", "--autodrive"}).autodrive &&
        parsed({"--race", "--shot", "5", "--autodrive"}).autodrive && parsed({"--race", "--shot-range", "1-2", "--autodrive"}).autodrive);
  // --race-press view@T on --race: the race's tick T; any number of them.
  const host::RaceOptions viewed = parsed({"--race", "--headless", "--race-press", "view@60", "--race-press", "view@600"});
  CHECK(viewed.viewPressTicks == std::vector<std::uint64_t>({60, 600}) && viewed.raceScript.empty() && !viewed.flow && parsed({"--race", "--shot", "700", "--race-press", "view@5"}).viewPressTicks.size() == 1);
  // --shot-range A-B implies the deterministic run, as --shot does: the game's own screen, the file's stem, the scene pass's own picture unless --taa asks.
  const host::RaceOptions range = parsed({"--race", "--shot-range", "1200-1800"});
  CHECK(range.deterministic && range.shotRange && range.shotRange->first == 1200 && range.shotRange->last == 1800 && !range.shot && range.out == "shot.png" && range.width == 640 && range.height == 448 && !range.temporal);
  CHECK(parsed({"--race", "--shot-range", "7-7"}).shotRange->last == 7 && parsed({"--race", "--shot-range", "0-2", "--taa"}).temporal && parsed({"--race", "--shot-range", "0-2", "--out", "s\\n.png"}).out == "s\\n.png");
  CHECK(parsed({"--race", "--shot-range", "0-2", "--pictures-per-tick", "2", "--check-inputs"}).picturesPerTick == 2u);
  // --sound-out goes with the deterministic run, which --shot-range and --shot imply.
  CHECK(parsed({"--race", "--deterministic", "--sound-out", "a.wav"}).soundOut == "a.wav" && parsed({"--race", "--shot-range", "0-2", "--sound-out", "a.wav"}).soundOut == "a.wav" &&
        parsed({"--race", "--shot", "2", "--sound-out", "a.wav"}).soundOut == "a.wav");
  // The trailer's command line, whole.
  const host::RaceOptions trailer = parsed({"--race", "--mode", "grand-prix", "--time-of-day", "night", "--autodrive", "--race-press", "view@60", "--shot-range", "1200-1800", "--size", "2560x1440", "--taa", "--ray-shadows",
                                            "--ray-reflections", "--out", "shots\\night", "--sound-out", "shots\\night.wav", "--disc", "d"});
  CHECK(trailer.autodrive && trailer.deterministic && trailer.shotRange->last == 1800 && trailer.viewPressTicks == std::vector<std::uint64_t>({60}) && trailer.raceScript.empty() && trailer.width == 2560 && trailer.height == 1440 && trailer.temporal && trailer.rayShadows && trailer.rayReflections &&
        trailer.out == "shots\\night" && trailer.soundOut == "shots\\night.wav" && trailer.timeOfDay == 2 && trailer.disc == "d");

  const auto refusal = [](std::vector<std::string_view> args, const char* mention) {
    const auto options = host::parseRaceOptions(args);
    CHECK(!options.ok());
    CHECK(options.error.find(mention) != std::string::npos);
  };
  refusal({"--autodrive"}, "--autodrive");                                     // the flow has no autopilot to ask for
  refusal({"--race", "--autodrive"}, "--autodrive");                           // a run played in a window is not a run for footage
  refusal({"--race", "--hidden", "--autodrive"}, "--autodrive");
  refusal({"--race", "--race-press", "view@900"}, "--race-press");
  refusal({"--race", "--hidden", "--race-press", "view@900"}, "--race-press");
  refusal({"--hidden", "--press", "view@900"}, "--press");                     // the flow's screens ignore the view button
  refusal({"--shot-range", "1-2"}, "--shot-range");                            // an option of --race
  refusal({"--sound-out", "a.wav"}, "--sound-out");
  refusal({"--menus", "--shot", "5", "--shot-range", "1-2"}, "--shot-range");
  refusal({"--race", "--shot", "5", "--shot-range", "1-2"}, "--shot-range");   // two ways to ask for pictures
  refusal({"--race", "--shot-range", "5-3"}, "--shot-range");                  // A after B
  refusal({"--race", "--shot-range", "5"}, "--shot-range");
  refusal({"--race", "--shot-range", "a-3"}, "--shot-range");
  refusal({"--race", "--shot-range"}, "--shot-range");                         // a value missing
  refusal({"--race", "--shot-range", "1-2", "--ticks", "10"}, "--ticks");
  refusal({"--race", "--headless", "--shot-range", "1-2"}, "--headless");
  refusal({"--race", "--shot-range", "1-2", "--fullscreen"}, "--fullscreen");
  refusal({"--race", "--sound-out", "a.wav"}, "--sound-out");                  // the windowed run plays its sound: no file
  refusal({"--race", "--headless", "--sound-out", "a.wav"}, "--sound-out");
  refusal({"--race", "--sound-out"}, "--sound-out");
  refusal({"--race", "--race-press", "start@60"}, "--race-press");             // the menus' buttons are of the menus' shot-race
  refusal({"--race", "--race-press", "view@60", "--race-press", "down@70"}, "--race-press");
  refusal({"--race", "--race-press", "view"}, "--race-press");
  refusal({"--race-press", "view@60"}, "--race-press");                        // and the flow has no race tick
  refusal({"--race", "--race-shots", "5"}, "--race-shots");
  // --autodrive with --record is refused where the camera cycle is (a recorded race would not reproduce without the autopilot); the options alone are fine.
  // (a windowed --autodrive is refused by the parser already; the check is the second guard, with the recordings' plan beside it, on one predicate.)
  host::RaceOptions both;
  both.autodrive = true;
  both.record = "r.krpl";
  CHECK(!both.padsReproduceRace() && !host::checkDebugOptions(both).ok() && host::checkDebugOptions(both).error.find("--autodrive") != std::string::npos);
  both.record.clear();
  CHECK(host::checkDebugOptions(both).ok());
  host::RaceOptions cycled;
  cycled.debugCameraCycle = true;
  CHECK(!cycled.padsReproduceRace() && host::RaceOptions{}.padsReproduceRace() && host::checkDebugOptions(cycled).ok());
  cycled.record = "r.krpl";
  CHECK(!host::checkDebugOptions(cycled).ok() && host::checkDebugOptions(cycled).error.find("KAMATA_DEBUG_CAMERA_CYCLE") != std::string::npos);
}

static void theStandingsJumpIsAcceptedWithItsShots() {
  const std::vector<std::string_view> args = {"--jump", "standings", "--menus", "--shot", "300", "--shots", "98,110"};
  const auto options = host::parseRaceOptions(args);
  CHECK(options.ok());
  if (options.ok()) CHECK(options.value.jump == host::MenuJump::Standings);
  for (const auto& [name, scene] : {std::pair{"duel", host::MenuJump::Duel}, std::pair{"duel-fifth", host::MenuJump::DuelFifth}, std::pair{"duel-lost", host::MenuJump::DuelLost}, std::pair{"eat-it", host::MenuJump::EatIt}, std::pair{"trial99", host::MenuJump::Trial99}}) {
    const std::vector<std::string_view> other = {"--jump", name, "--menus", "--shot", "300", "--shots", "98"};
    const auto parsed = host::parseRaceOptions(other);
    CHECK(parsed.ok() && parsed.value.jump == scene);
  }
  const std::vector<std::string_view> turntable = {"--jump", "turntable-engine", "--menus", "--shot", "300", "--shots", "30,150"};
  const auto engine = host::parseRaceOptions(turntable);
  CHECK(engine.ok() && engine.value.jump == host::MenuJump::TurntableEngine);
}

static void aBadCommandLineIsRefusedAndNamed() {
  const auto refusal = [](std::vector<std::string_view> args, const char* mention) {
    const auto options = host::parseRaceOptions(args);
    CHECK(!options.ok());
    CHECK(options.error.find(mention) != std::string::npos);
  };
  refusal({"--menus-skip-unported"}, "--menus-skip-unported");   // not a switch: an unknown argument, named
  refusal({"a.krpl"}, "--race");                          // no --race
  refusal({"--headless"}, "--race");                      // the flow is windowed
  refusal({"--shot", "5"}, "--race");                     // and has no shot, no expected hash
  refusal({"--deterministic"}, "--race");
  refusal({"--expect", "00000000000000ff"}, "--race");
  refusal({"--race", "--press-start-at", "3"}, "--press-start-at");   // the flow's option only
  refusal({"--press-start-at", "soon"}, "--press-start-at");
  refusal({"--hidden"}, "--press-start-at");             // a hidden flow has no one to press Start
  refusal({"--race", "--press", "start@3"}, "--press");     // the flow's option only
  refusal({"--press", "start"}, "--press");                // no tick
  refusal({"--press", "jump@3"}, "--press");               // no such button
  refusal({"--flow-shots", "10"}, "--flow-shots");         // a hidden flow's: not a window someone plays
  refusal({"--race", "--flow-shots", "10"}, "--flow-shots");
  refusal({"--hidden", "--press", "start@3", "--flow-shots", "soon"}, "--flow-shots");
  {   // a hidden flow's pictures: the ticks, named by --out's stem (shot.png when none)
    const host::RaceOptions shots = parsed({"--hidden", "--press", "start@3", "--flow-shots", "10,20", "--disc", "d"});
    CHECK(shots.flowShots == std::vector<std::uint64_t>({10, 20}) && shots.out == "shot.png" && shots.flow);
    CHECK(parsed({"--hidden", "--press", "start@3", "--flow-shots", "10", "--out", "a.png", "--disc", "d"}).out == "a.png");
  }
  refusal({"--race", "--remove-device-at"}, "--remove-device-at");                 // no value
  refusal({"--race", "--remove-device-at", "soon"}, "--remove-device-at");         // not a count
  refusal({"--race", "--headless", "--remove-device-at", "3"}, "--remove-device-at");   // no device to remove
  refusal({"--race", "--deterministic", "--remove-device-at", "3"}, "--remove-device-at");   // no window to pace
  refusal({"--race", "--live-rate"}, "--live-rate");                            // no value
  refusal({"--race", "--live-rate", "100"}, "--live-rate");                     // no rate
  refusal({"--race", "--live-rate", "100:30"}, "--live-rate");                  // not a rate
  refusal({"--race", "--headless", "--live-rate", "3:120"}, "--live-rate");     // no pictures to pace
  refusal({"--race", "--deterministic", "--live-rate", "3:120"}, "--live-rate");   // no window to pace
  refusal({"--race", "--live-rate", "3:120", "--remove-device-at", "9"}, "--live-rate");   // one per-picture check at a time
  refusal({"--race", "--settings-hold"}, "--settings-hold");                    // no value
  refusal({"--race", "--settings-hold", "60"}, "--settings-hold");              // no count of pictures
  refusal({"--race", "--settings-hold", "60:soon"}, "--settings-hold");         // not a count
  refusal({"--race", "--headless", "--settings-hold", "60:3"}, "--settings-hold");        // no pictures to hold
  refusal({"--race", "--deterministic", "--settings-hold", "60:3"}, "--settings-hold");   // no window to pace
  CHECK(parsed({"--race"}).sceneMinWeight == 400u && parsed({"--race", "--scene-part-weight", "20"}).sceneMinWeight == 20u);
  refusal({"--race", "--scene-part-weight", "0"}, "--scene-part-weight");
  refusal({"--race", "--scene-parts"}, "--scene-parts");                  // no value
  refusal({"--race", "--scene-parts", "9"}, "--scene-parts");             // over the 8 lists
  refusal({"--race", "--headless", "--scene-parts", "2"}, "--scene-parts");   // no frames to record
  refusal({"--press", "start@soon"}, "--press");
  refusal({"--race", "--bogus"}, "--bogus");              // an argument it does not know
  refusal({"--race", "--disc"}, "--disc");                // a value missing
  refusal({"--race", "--ticks", "many"}, "--ticks");      // not a count
  refusal({"--race", "--ticks", "-5"}, "--ticks");        // a sign
  refusal({"--race", "--threads", "0"}, "--threads");
  refusal({"--race", "--size", "640"}, "--size");
  refusal({"--race", "--size", "0x480"}, "--size");
  refusal({"--race", "a.krpl", "b.krpl"}, "b.krpl");      // two replays
  refusal({"--race", "--rate", "30"}, "--rate");           // a rate under the tick rate
  refusal({"--race", "--headless", "--hidden"}, "--hidden");   // the windowed run's options with no window
  refusal({"--race", "--headless", "--rate", "240"}, "--rate");
  CHECK(parsed({"--race", "--hidden", "--rate", "uncapped"}).rate.isUncapped() && parsed({"--race", "--hidden", "--rate", "90"}).rate == host::RateChoice(90));   // K10 F1: the word, and any display rate
  refusal({"--race", "--headless", "--rate", "uncapped"}, "--rate");
  refusal({"--race", "--fast-forward", "--rate", "uncapped"}, "--fast-forward");
  refusal({"--race", "--deterministic", "--rate", "uncapped"}, "--rate");
  refusal({"--race", "--rate", "Fast"}, "uncapped");   // the refusal names the spellings
  refusal({"--race", "--headless", "--frame-log", "f.csv"}, "--frame-log");
  refusal({"--race", "--headless", "--debug"}, "--debug");
  refusal({"--race", "--headless", "--vrr"}, "--vrr");
  CHECK(parsed({"--race", "--hidden", "--fast-forward"}).fastForward && !parsed({"--race"}).fastForward);
  refusal({"--race", "--headless", "--fast-forward"}, "--fast-forward");
  refusal({"--race", "--deterministic", "--fast-forward"}, "--fast-forward");
  refusal({"--race", "--fast-forward", "--rate", "120"}, "--fast-forward");
  refusal({"--race", "--fast-forward", "--vrr"}, "--fast-forward");
  refusal({"--race", "--fast-forward", "--record", "r.krpl"}, "--fast-forward");
  // The developer's win key (register D2013): off unless given; a key of a windowed race only.
  CHECK(parsed({"--race", "--dev-win-key"}).devWinKey && !parsed({"--race"}).devWinKey && !parsed({}).devWinKey);
  refusal({"--race", "--headless", "--dev-win-key"}, "--dev-win-key");
  refusal({"--race", "--deterministic", "--dev-win-key"}, "--dev-win-key");
  refusal({"--race", "--hidden", "--fast-forward", "--dev-win-key"}, "--dev-win-key");
  refusal({"--race", "--latency", "9"}, "--latency");
  const host::FrameLatencyRequest two{host::FrameLatencySetting::Two, host::FrameLatencySource::CommandLine}, one{host::FrameLatencySetting::One, host::FrameLatencySource::CommandLine};
  CHECK(parsed({"--race"}).frameLatency == host::FrameLatencyRequest{} && parsed({"--race", "--frame-latency", "2"}).frameLatency == two && parsed({"--race", "--frame-latency", "1"}).frameLatency == one);
  const std::vector<std::string_view> latencyArgs = {"--race", "--frame-latency", "2"}, noLatencyArgs = {"--race"};
  CHECK(host::parseCommandLine(latencyArgs).value.given.frameLatency && !host::parseCommandLine(noLatencyArgs).value.given.frameLatency);
  refusal({"--race", "--frame-latency", "0"}, "--frame-latency");
  refusal({"--race", "--frame-latency", "3"}, "--frame-latency");
  refusal({"--race", "--headless", "--frame-latency", "2"}, "--frame-latency");
  refusal({"--race", "--fullscreen", "--windowed"}, "--windowed");   // both
  refusal({"--race", "--browse"}, "--browse");             // the menus' switches are not the race's
  refusal({"--race", "--menus-states"}, "--menus-states");
  refusal({"--shots", "1,2"}, "--shots");                   // the shots' switches are the menus' shot's
  refusal({"--jump", "other", "--menus", "--shot", "9", "--shots", "1"}, "--jump");   // the jumps are the results' award scenes (standings, duel, eat-it, trial99) and the turntable's
  refusal({"--jump", "standings", "--menus", "--shot", "9"}, "--jump");                // it needs the ticks to shoot
  refusal({"--jump", "standings", "--shot", "9", "--shots", "1"}, "--jump");           // and --menus
  refusal({"--jump", "standings", "--menus", "--shot", "9", "--shots", "1", "--screen", "runner_grand_prix"}, "--jump");
  refusal({"--race", "--headless", "--fullscreen"}, "--fullscreen");   // no window to cover the display with
  refusal({"--race", "--hidden", "--fullscreen"}, "--fullscreen");
  refusal({"--race", "--shot", "5", "--fullscreen"}, "--fullscreen");
  refusal({"--race", "--size", "800x600", "--fullscreen"}, "--fullscreen");   // the display's size, not one of its own
  refusal({"--race", "--resize-at", "30", "800x600", "--fullscreen"}, "--fullscreen");
  refusal({"--race", "--deterministic", "--fullscreen"}, "--fullscreen");
  refusal({"--menus", "--shot", "5", "--fullscreen"}, "--fullscreen");
  refusal({"--race", "--expect", "00000000000000ff", "--fullscreen"}, "--fullscreen");   // a run with a hash to reproduce is not played by hand
  refusal({"--race", "--headless", "--shot", "5"}, "--headless");
  refusal({"--race", "--deterministic", "--hidden"}, "--hidden");
  refusal({"--race", "--deterministic", "--rate", "240"}, "--rate");
  refusal({"--race", "--shot", "x"}, "--shot");
  refusal({"--race", "--check-inputs"}, "--check-inputs");
  refusal({"--race", "--pictures-per-tick", "2"}, "--pictures-per-tick");
  refusal({"--race", "--pictures-per-tick", "1"}, "--pictures-per-tick");   // given, though it is the default: not a deterministic run
  refusal({"--race", "--shot", "5", "--ticks", "10"}, "--ticks");
  refusal({"--race", "--mode", "pylon-challenge"}, "pylon-challenge");   // K6 H1b: no such mode
  refusal({"--race", "--mode", "duel", "--reverse"}, "reverse");       // the duel's screen has no reverse course
  refusal({"--race", "--mode", "oval", "--time-of-day", "night"}, "--time-of-day");
  refusal({"--race", "--mode", "free-run", "--laps", "5"}, "--laps");  // the free run's laps are its own
  refusal({"--race", "--time-of-day", "dusk"}, "dusk");
  refusal({"--race", "--laps", "0"}, "--laps");
  refusal({"--race", "--mode", "duel", "--two-players"}, "--two-players");
  refusal({"--race", "a.krpl", "--mode", "duel"}, "--mode");           // a replay carries its own start
  refusal({"--mode", "duel"}, "--race");
  refusal({"--race", "--deterministic", "--pictures-per-tick", "5"}, "--pictures-per-tick");
  refusal({"--race", "--deterministic", "--out", "a.png"}, "--out");
  refusal({"--race", "--headless", "--resize-at", "5", "800x600"}, "--resize-at");
  refusal({"--race", "--resize-at", "5"}, "--resize-at");
  refusal({"--race", "--resize-at", "5", "big"}, "--resize-at");
  refusal({"--race", "--record"}, "--record");                           // a value missing
  refusal({"--race", "--headless", "--record", "r.krpl"}, "--record");   // a race with no one at the controllers has nothing to record
  refusal({"--race", "--deterministic", "--record", "r.krpl"}, "--record");
  refusal({"--race", "a.krpl", "--record", "r.krpl"}, "--record");       // a replay is the file already
}

static void theDefaultRaceIsOneTheLoaderAccepts() {
  const host::RaceStart start = host::defaultRaceStart();
  CHECK(load::validateSelection(start.selection).ok());
  CHECK(start.selection.playerCount == 1 && start.selection.carCount == 14 && start.selection.playerCount + start.selection.computerCars == start.selection.carCount);
  CHECK(start.config.carCount == start.selection.carCount && start.config.mode == start.selection.mode);
  // The player has no entry of the game's paint tables: a negative colour makes the paint from its four own colours, which are bytes (the loader refuses anything else).
  CHECK(start.selection.players[0].colour < 0);
  for (const auto& colour : start.selection.players[0].ownColours)
    for (const std::int32_t channel : colour) CHECK(channel >= 0 && channel <= 255);
  // It survives the replay's codec as it is, so a replay of it can be written.
  const auto again = host::decodeRaceStart(host::encodeRaceStart(start));
  CHECK(again.ok() && host::encodeRaceStart(again.value) == host::encodeRaceStart(start));
}

static void aReplayIsCheckedAgainstTheComputedEndOfTheFlyover() {
  // The clock ended the flyover at tick 720: the countdown starts at record 721.
  CHECK(!host::introEndMismatch(721, true, 720));
  CHECK(!host::introEndMismatch(721, false, 719) && !host::introEndMismatch(721, false, 100));   // not ended yet, and not the declared record yet
  const auto early = host::introEndMismatch(362, true, 720);   // the replay says 362, the clock ended at 720
  CHECK(early && early->find("362") != std::string::npos && early->find("721") != std::string::npos);
  CHECK(host::introEndMismatch(721, true, 360));               // ended before the declared record
  const auto never = host::introEndMismatch(362, false, 361);  // the declared record came and the flyover has not ended
  CHECK(never && never->find("362") != std::string::npos);
  CHECK(host::introEndMismatch(0, true, 720));                 // a recording with no flyover whose flyover ends
  CHECK(!host::introEndMismatch(0, false, 720));               // ... and one that does not (a demo)
}

static void theInputOfATickCountsTheFrameWord() {
  host::RaceStart start = host::defaultRaceStart();
  start.frameWordStart = 100;
  const sim::PadSamples idle = host::idlePadSamples();
  CHECK(idle[0].present && !idle[1].present);
  for (std::uint64_t t = 0; t < 8; ++t) {
    const sim::TickInput in = host::tickInput(start, idle, t);
    CHECK(in.frameWord == 100 + t);
  }
}

// A replay of three ticks of the pad driver's race, for the reading below.
static core::Replay threeTicks() {
  core::Replay r;
  const host::RaceStart start = host::defaultRaceStart();
  r.header.seed = start.seed;
  r.header.port_count = sim::kPadCount;
  r.header.record_size = sim::kPadSampleBytes;
  r.header.tick_record_size = host::kPauseChoiceBytes;
  r.header.race_start = host::encodeRaceStart(start);
  r.header.controls.assign(sim::kPadSetupBytes * sim::kPadCount, 0);
  r.inputs.assign(3 * r.tickBytes(), 0);
  sim::PadSample pressed;
  pressed.present = true;
  pressed.buttons = 0x0040;
  sim::encodePadSample(pressed, std::span<std::uint8_t, sim::kPadSampleBytes>(r.inputs.data() + r.tickBytes() * 2 + r.header.tick_record_size, sim::kPadSampleBytes));   // tick 2, player 0
  return r;
}

static void aReplayIsOpenedAndReadByTick() {
  const auto bytes = core::encodeReplay(threeTicks());
  CHECK(bytes.ok());
  const auto opened = host::openPadDriverReplay(bytes.value);
  CHECK(opened.ok());
  CHECK(opened.value.replay.tickCount() == 3 && opened.value.start.selection.group == host::defaultRaceStart().selection.group);
  const auto first = host::tickInputOf(opened.value, 0);
  CHECK(first.ok() && !first.value.pads[0].present && first.value.frameWord == opened.value.start.frameWordStart);
  const auto third = host::tickInputOf(opened.value, 2);
  CHECK(third.ok() && third.value.pads[0].present && third.value.pads[0].buttons == 0x0040 && third.value.frameWord == opened.value.start.frameWordStart + 2);
  CHECK(!host::tickInputOf(opened.value, 3).ok());   // past the file
  CHECK(first.value.pause.choice() == sim::PauseChoice::None && third.value.pause.choice() == sim::PauseChoice::None);
}

// A source over a replay file written to the temporary folder.
static host::RaceSource sourceOf(const core::Replay& r, const char* name) {
  const auto path = std::filesystem::temp_directory_path() / name;
  const auto bytes = core::encodeReplay(r);
  CHECK(bytes.ok());
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(bytes.value.data()), static_cast<std::streamsize>(bytes.value.size()));
  auto source = host::RaceSource::open(path.string());
  CHECK(source.ok());
  std::filesystem::remove(path);
  return source.value;
}

// `--shot-range`'s pick of the pictures to write (host/shot_range.h) and their names (host/picture_series.h): the last picture of every tick of the range, whatever the pictures to a tick.
static void theRangeNamesTheLastPictureOfEachTickAndTheirFiles() {
  // One picture to a tick: the picture drawn after T + 1 ticks is tick T's.
  host::RangePictures one({2, 4}, 1);
  CHECK(!one.onPicture(0) && !one.onPicture(1) && !one.onPicture(2) && one.onPicture(3) == 2u && one.onPicture(4) == 3u && one.onPicture(5) == 4u && !one.onPicture(6) && !one.onPicture(7));
  // Tick 0 and a range of one tick.
  host::RangePictures first({0, 0}, 1);
  CHECK(first.onPicture(1) == 0u && !first.onPicture(2));
  // Two pictures to a tick: the second of each, once; the first of a tick is not written.
  host::RangePictures two({1, 2}, 2);
  CHECK(!two.onPicture(1) && !two.onPicture(1) && !two.onPicture(2) && two.onPicture(2) == 1u && !two.onPicture(3) && two.onPicture(3) == 2u && !two.onPicture(4) && !two.onPicture(4));
  host::RangePictures four({0, 0}, 4);
  CHECK(!four.onPicture(1) && !four.onPicture(1) && !four.onPicture(1) && four.onPicture(1) == 0u);
  CHECK(host::describe(host::ShotRange{1200, 1800}) == "1200-1800");
  // The names: the stem without its .png, the tick in 6 digits (more when it needs them).
  CHECK(host::shotRangePath("shots/night", 7) == "shots/night-000007.png" && host::shotRangePath("a.png", 1200) == "a-001200.png" && host::shotRangePath("a", 0) == "a-000000.png");
  CHECK(host::shotRangePath("a", 1234567) == "a-1234567.png" && host::shotRangePath(".png", 5) == ".png-000005.png" && host::seriesPath("m.png", "r9") == "m-r9.png");
}

// The scripted view presses are checked before the run (host/view_presses.h): past the last tick refused, the two-player race refused, a press in the flyover warned.
static void aViewPressIsCheckedAgainstTheRun() {
  const std::vector<std::uint64_t> late = {800, 1002}, none, early = {60, 800};
  CHECK(host::judgeViewPresses(none, 0, 720, false).refusal.empty() && host::judgeViewPresses(none, 0, 720, true).refusal.empty());   // no press: nothing to say
  CHECK(host::judgeViewPresses(late, 1003, 720, false).refusal.empty() && host::judgeViewPresses(late, 1003, 720, false).warning.empty());
  const host::ViewPressVerdict past = host::judgeViewPresses(late, 1002, 720, false);   // the run steps ticks 0 to 1001
  CHECK(past.refusal.find("view@1002") != std::string::npos && past.refusal.find("1002 ticks") != std::string::npos);
  CHECK(host::judgeViewPresses(late, 900, 720, false).refusal.find("view@1002") != std::string::npos);
  const host::ViewPressVerdict flyover = host::judgeViewPresses(early, 1000, 720, false);
  CHECK(flyover.refusal.empty() && flyover.warning.find("view@60") != std::string::npos && host::judgeViewPresses(early, 1000, 0, false).warning.empty());   // unknown flyover: no warning
  CHECK(host::judgeViewPresses(late, 1003, 720, true).refusal.find("two-player") != std::string::npos);
}

// A scripted press of the view button (ours, `RaceSource::withViewPresses`) is the pad's Triangle for `kPressTicks` ticks from its tick: over the designed race's idle pads and over the pads of a replay file; nothing else of the pads
// changes, an absent pad stays absent, a source with no press gives what it always gave.
static void aScriptedViewPressReachesThePadsOfTheSource() {
  const auto designed = host::RaceSource::open("");
  CHECK(designed.ok());
  const host::RaceSource pressed = designed.value.withViewPresses(std::vector<std::uint64_t>{10});
  const std::uint16_t view = static_cast<std::uint16_t>(host::controllerSamples({}, false)[0].buttons | 0x0010);
  CHECK(pressed.input(9, std::nullopt).value.pads[0].buttons == 0 && pressed.input(10, std::nullopt).value.pads[0].buttons == view && pressed.input(10 + host::kPressTicks - 1, std::nullopt).value.pads[0].buttons == view &&
        pressed.input(10 + host::kPressTicks, std::nullopt).value.pads[0].buttons == 0 );
  host::ControlState held;
  held.left = true;
  CHECK(pressed.input(10, held).value.pads[0].buttons == (host::controllerSamples(held)[0].buttons | view) && pressed.input(11, held).value.pads[0].present);   // over the live controls too
  const auto alone = designed.value.input(10, std::nullopt);
  CHECK(alone.ok() && alone.value.pads[0].buttons == 0 && alone.value.frameWord == pressed.input(10, std::nullopt).value.frameWord);
  // Over a replay file (threeTicks: player 0 absent at ticks 0 and 1, Cross held at tick 2).
  const host::RaceSource fromFile = sourceOf(threeTicks(), "kamata_host_race_view_test.krpl").withViewPresses(std::vector<std::uint64_t>{1});
  const auto absent = fromFile.input(1, std::nullopt), cross = fromFile.input(2, std::nullopt), before = fromFile.input(0, std::nullopt);
  CHECK(before.ok() && !before.value.pads[0].present && before.value.pads[0].buttons == 0);
  CHECK(absent.ok() && !absent.value.pads[0].present && absent.value.pads[0].buttons == 0);   // no pad there: nothing to press
  CHECK(cross.ok() && cross.value.pads[0].buttons == (0x0040 | 0x0010));                      // the file's Cross and the view
  // A pad that reports pressures (the DualShock's) gets the Triangle's pressure too.
  sim::PadSample analog;
  analog.present = true;
  analog.type = 2;
  host::pressViewButton(analog);
  CHECK(analog.buttons == 0x0010 && analog.analog[8] == 0xFF);
  sim::PadSample digital;
  digital.present = true;
  host::pressViewButton(digital);
  CHECK(digital.buttons == 0x0010 && digital.analog[8] == 0);
}

// The tick's own record is the pause menu's final choice (REPLAY.md 2.4): a recorded Retire is the tick's; a byte that is no choice refuses the file when it is opened, with the record's number (and, through `RaceSource`,
// the file's name).
static void aRecordedPauseChoiceIsRead() {
  core::Replay r = threeTicks();
  r.inputs[r.tickBytes()] = static_cast<std::uint8_t>(sim::PauseChoice::Retire);   // tick 1
  const auto opened = host::openPadDriverReplay(core::encodeReplay(r).value);
  CHECK(opened.ok());
  CHECK(host::tickInputOf(opened.value, 1).ok() && host::recordedPauseChoice(opened.value, 1) && host::recordedPauseChoice(opened.value, 1)->choice() == sim::PauseChoice::Retire);
  CHECK(host::recordedPauseChoice(opened.value, 0) && host::recordedPauseChoice(opened.value, 0)->choice() == sim::PauseChoice::None);   // a recorded None is a recorded choice
  r.inputs[r.tickBytes() * 2] = 9;                                                  // tick 2: no such choice
  const auto bad = host::openPadDriverReplay(core::encodeReplay(r).value);
  CHECK(!bad.ok() && bad.error.find("record 2's pause choice 9") != std::string::npos);
  const std::string path = (std::filesystem::temp_directory_path() / "kamata_bad_pause_choice.krpl").string();
  const auto written = core::encodeReplay(r);
  CHECK(written.ok());
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(written.value.data()), static_cast<std::streamsize>(written.value.size()));
  const auto source = host::RaceSource::open(path);
  CHECK(!source.ok() && source.error.find("kamata_bad_pause_choice.krpl") != std::string::npos && source.error.find("record 2's pause choice 9") != std::string::npos);
  std::filesystem::remove(path);
}

// A race paused with Start newly down: the host's rule derives Resume from the pads. A file that records choices is authoritative (a recorded Retire wins, a recorded None stays None
// with Start held); a file that records none (the oracle's traces and tree recordings hold only pads) is derived.
static void theRecordedPauseChoiceIsAuthoritative() {
  sim::Race race{};
  race.padsHeld = sim::kPauseMenuUp;
  std::array<sim::Pad, sim::kPadCount> pads{};
  sim::PadSamples samples{};
  samples[0].present = true;
  samples[0].buttons = sim::kPadStartButton;
  CHECK(sim::pauseChoiceFromPads(race, pads, samples) == sim::PauseChoice::Resume);   // what the pads alone say
  core::Replay recorded = threeTicks();
  recorded.inputs[recorded.tickBytes()] = static_cast<std::uint8_t>(sim::PauseChoice::Retire);   // tick 1; ticks 0 and 2 record None
  const host::RaceSource with = sourceOf(recorded, "kamata_pause_recorded.krpl");
  CHECK(host::pauseChoiceOfTick(with, 1, race, pads, samples).choice() == sim::PauseChoice::Retire);
  CHECK(host::pauseChoiceOfTick(with, 0, race, pads, samples).choice() == sim::PauseChoice::None);   // Start held, but the file says None
  core::Replay padsOnly = threeTicks();
  padsOnly.header.tick_record_size = 0;
  padsOnly.inputs.assign(3 * padsOnly.tickBytes(), 0);
  const host::RaceSource without = sourceOf(padsOnly, "kamata_pause_derived.krpl");
  CHECK(!without.pauseChoice(0));
  CHECK(host::pauseChoiceOfTick(without, 0, race, pads, samples).choice() == sim::PauseChoice::Resume);   // derived from the pads
  const host::RaceSource designed = host::RaceSource::designed(host::defaultRaceStart(), {});
  CHECK(host::pauseChoiceOfTick(designed, 0, race, pads, samples).choice() == sim::PauseChoice::Resume);
}

static void aReplayThatIsNotTheirsIsRefused() {
  const auto refused = [](core::Replay r, const char* mention) {
    const auto bytes = core::encodeReplay(r);
    CHECK(bytes.ok());
    const auto opened = host::openPadDriverReplay(bytes.value);
    CHECK(!opened.ok());
    CHECK(opened.error.find(mention) != std::string::npos);
  };
  core::Replay bigTickRecord = threeTicks();
  bigTickRecord.header.tick_record_size = 2;
  bigTickRecord.inputs.assign(3 * bigTickRecord.tickBytes(), 0);
  refused(bigTickRecord, "pause menu's choice");
  core::Replay oneByte = threeTicks();
  oneByte.header.record_size = 1;
  oneByte.inputs.assign(3 * oneByte.tickBytes(), 0);
  refused(oneByte, "pad driver's");
  core::Replay noStart = threeTicks();
  noStart.header.race_start.clear();
  refused(noStart, "race start");
  core::Replay noControls = threeTicks();
  noControls.header.controls.resize(10);
  refused(noControls, "controls");
  core::Replay otherSeed = threeTicks();
  otherSeed.header.seed += 1;
  refused(otherSeed, "seed");
  // A record that is not a sample (a present flag of 2) is refused when it is read, naming the tick and the player.
  core::Replay badSample = threeTicks();
  badSample.inputs[badSample.tickBytes() + badSample.header.tick_record_size + sim::kPadSampleBytes] = 2;   // tick 1, player 1
  const auto opened = host::openPadDriverReplay(core::encodeReplay(badSample).value);
  CHECK(opened.ok());
  const auto tick = host::tickInputOf(opened.value, 1);
  CHECK(!tick.ok() && tick.error.find("record 1 of player 1") != std::string::npos);
}

static void theSourceIsTheDefaultRaceWithNoReplay() {
  const auto source = host::RaceSource::open("");
  CHECK(source.ok());
  CHECK(!source.value.fromReplay() && source.value.ticks() == host::kDefaultRaceTicks);
  const auto first = source.value.input(0, std::nullopt), second = source.value.input(1, std::nullopt);
  CHECK(first.ok() && second.ok() && first.value.pads[0].present && !first.value.pads[1].present);
  CHECK(second.value.frameWord == first.value.frameWord + 1);
}

static void theSourceIsAReplayFileWhenOneIsNamed() {
  const std::filesystem::path path = std::filesystem::temp_directory_path() / "kamata_host_race_test.krpl";
  const auto bytes = core::encodeReplay(threeTicks());
  CHECK(bytes.ok());
  {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.value.data()), static_cast<std::streamsize>(bytes.value.size()));
  }
  const auto source = host::RaceSource::open(path.string());
  CHECK(source.ok() && source.value.fromReplay() && source.value.ticks() == 3);
  CHECK(source.value.input(2, std::nullopt).ok() && source.value.input(2, std::nullopt).value.pads[0].buttons == 0x0040);
  CHECK(!source.value.input(3, std::nullopt).ok());
  // A replay is never changed by a key held in the window: a windowed run of a replay steps the same inputs as the headless run (the owner's windowed run of 2026-11-08).
  host::ControlState held;
  held.left = held.gamepad = true;
  held.throttle = held.brake = 0xFF;
  for (std::uint64_t tick = 0; tick < 3; ++tick) {
    const auto live = source.value.input(tick, held), idle = source.value.input(tick, std::nullopt);
    CHECK(live.ok() && idle.ok());
    for (std::size_t pad = 0; pad < live.value.pads.size(); ++pad) {
      CHECK(live.value.pads[pad].buttons == idle.value.pads[pad].buttons);
      CHECK(live.value.pads[pad].present == idle.value.pads[pad].present);
      CHECK(live.value.pads[pad].analog == idle.value.pads[pad].analog);
    }
  }
  std::filesystem::remove(path);
  CHECK(!host::RaceSource::open(path.string()).ok());   // gone: a message that names the file
  CHECK(host::RaceSource::open(path.string()).error.find("kamata_host_race_test.krpl") != std::string::npos);
}

static void aPathIsCheckedBeforeARunWritesIt() {
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / "kamata_host_race_test_folder";
  std::filesystem::remove_all(folder);
  const std::string good = (folder / "made" / "r.krpl").string();
  CHECK(host::checkWritable(good).ok() && !std::filesystem::exists(good + ".tmp") && !std::filesystem::exists(good));   // the folder is made, the check leaves no file
  CHECK(host::writeFileBytes(good, {1, 2, 3}).ok() && host::readFileBytes(good).ok() && host::readFileBytes(good).value.size() == 3);
  const auto bad = host::checkWritable(good + "/inside");   // under a file: no folder can be made
  CHECK(!bad.ok() && bad.error.find("inside") != std::string::npos);
  std::filesystem::remove_all(folder);
}

static void theCarsAreDrawnAsTheirEntriesModels() {
  load::GridEntries entries{};
  for (std::size_t i = 0; i < entries.size(); ++i) entries[i].model = static_cast<std::int32_t>(i + 3);
  const auto appearance = host::carAppearance(entries);
  CHECK(appearance.ok() && appearance.value[0].model == 3 && appearance.value[13].model == 16);
  entries[4].model = 256;
  const auto tooBig = host::carAppearance(entries);
  CHECK(!tooBig.ok() && tooBig.error.find("car 4") != std::string::npos);
  entries[4].model = -1;
  CHECK(!host::carAppearance(entries).ok());
}

// D82: the mesh's model and the model the sim's data was made from must be the same for every car of the race, and a race that starts with them apart is refused.
static void theMeshAndTheAnchorsComeFromTheSameModel() {
  auto data = std::make_unique<sim::SimData>();
  std::array<host::CarAppearance, sim::kMaxRaceCars> appearance{};
  for (std::size_t i = 0; i < appearance.size(); ++i) {
    appearance[i].model = static_cast<std::uint8_t>(i + 3);
    data->carModelNumbers[i] = static_cast<std::uint8_t>(i + 3);
  }
  CHECK(host::checkCarModelsAgree(appearance, *data, 14).ok());
  data->carModelNumbers[2] = 9;
  const core::Status apart = host::checkCarModelsAgree(appearance, *data, 14);
  CHECK(!apart.ok() && apart.error.find("car 2") != std::string::npos);
  CHECK(host::checkCarModelsAgree(appearance, *data, 2).ok());   // a car outside the race is not looked at
  CHECK(!host::checkCarModelsAgree(appearance, *data, 99).ok());   // a count beyond the pool is refused
  CHECK(!host::checkCarModelsAgree(appearance, *data, -1).ok());   // so is a negative one
}

static view::ViewFacts factsWithCamera(bool posed) {
  view::ViewFacts facts;
  facts.camera.pose = core::identity();
  if (posed) {
    facts.camera.verticalFieldOfView = 0.8f;
    facts.camera.horizontalFieldOfView = 1.1f;
    facts.camera.nearDistance = 0.1f;
    facts.camera.farDistance = 100.0f;
    facts.hud.shown = true;   // the race's HUD (the flyover's frames have none)
  }
  return facts;
}

// An art with a sprite table and no pictures: a HUD whose calls draw no sprite (the default facts) lays out and converts, and a sprite call would be refused.
static assets::HudArt bareHudArt() {
  assets::HudArt art;
  art.sprites.resize(512);
  assets::HudFont name;   // the lap and gain signs need the name font
  name.id = assets::kNameFont;
  art.fonts.push_back(name);
  art.colours.assign(assets::kHudColourWords, 0x80808080u);   // a made-up colour table
  return art;
}

static void theFrameBuilderBuildsNothingWithoutACamera() {
  render::Settings settings;
  auto builder = host::FrameBuilder::make(assets::RenderAssets{}, bareHudArt(), settings, kamata::render::MipRule::Lifted);
  CHECK(builder.ok());
  if (!builder.ok()) return;
  const auto none = builder.value->build(factsWithCamera(false), factsWithCamera(false), 1.0f);
  CHECK(none.ok() && none.value == nullptr);
  CHECK(builder.value->frames() == 0 && builder.value->skipped() == 1);
  // The first posed tick follows an unposed one: a frame, with the posed facts as both ends (no interpolation from nothing).
  const auto first = builder.value->build(factsWithCamera(false), factsWithCamera(true), 0.5f);
  if (!first.ok()) std::fprintf(stderr, "%s\n", first.error.c_str());
  CHECK(first.ok() && first.value != nullptr);
  CHECK(builder.value->frames() == 1 && builder.value->skipped() == 1);
  // A resized window: the next frame is drawn at the new size and starts a new history (a cut), though the frame before it had one.
  const auto second = builder.value->build(factsWithCamera(true), factsWithCamera(true), 0.5f);
  CHECK(second.ok() && second.value->frame.historyValid == 1 && second.value->frame.renderWidth == settings.renderWidth);
  builder.value->setRenderSize(640, 448);
  const auto resized = builder.value->build(factsWithCamera(true), factsWithCamera(true), 0.5f);
  CHECK(resized.ok() && resized.value->frame.renderWidth == 640 && resized.value->frame.renderHeight == 448 && resized.value->frame.historyValid == 0);
  // The HUD's layer is part of the frame: facts of another HUD kind than the art's, or an art with no speed digit, refuse the frame and change nothing.
  view::ViewFacts otherKind = factsWithCamera(true);
  otherKind.hud.kind = 1;
  const auto mismatch = builder.value->build(otherKind, otherKind, 0.5f);
  CHECK(!mismatch.ok() && mismatch.error.find("HUD") != std::string::npos && builder.value->frames() == 3);
  auto shortArt = host::FrameBuilder::make(assets::RenderAssets{}, assets::HudArt{}, settings, kamata::render::MipRule::Lifted);
  CHECK(shortArt.ok() && !shortArt.value->build(factsWithCamera(true), factsWithCamera(true), 0.5f).ok());
  // A refused frame (an alpha outside 0 to 1) leaves the count where it was.
  CHECK(!builder.value->build(factsWithCamera(true), factsWithCamera(true), 2.0f).ok());
  CHECK(builder.value->frames() == 3);
  // A frame of no view has no view 0: refused (a check, not an assert that a release build drops), and nothing is built.
  auto noView = std::make_unique<view::FrameFacts>();
  noView->viewCount = 0;
  auto oneView = std::make_unique<view::FrameFacts>();
  oneView->views[0] = factsWithCamera(true);
  CHECK(!builder.value->build(*noView, *oneView, 0.5f).ok() && !builder.value->build(*oneView, *noView, 0.5f).ok() && builder.value->frames() == 3);
}

// The builder has two stream slots (K10 car selection: each is built into the capacity of the stream before it): the single picture's (a split frame's view 0) and the second picture's (view 1). The slots never alias,
// so that building one leaves the other's contents as they were; each is built from facts of its own, so that an alias shows in a hash. The first single picture equals a twin's that built nothing else.
static void theFrameBuilderStreamSlotsDoNotAlias() {
  render::Settings settings;
  auto builder = host::FrameBuilder::make(assets::RenderAssets{}, bareHudArt(), settings, kamata::render::MipRule::Lifted);
  auto twin = host::FrameBuilder::make(assets::RenderAssets{}, bareHudArt(), settings, kamata::render::MipRule::Lifted);
  CHECK(builder.ok() && twin.ok());
  if (!builder.ok() || !twin.ok()) return;
  // Each slot is built from facts of its own, so that a stream written into another's storage shows in its hash: the single picture's camera, the second picture's, and the two views'.
  const view::ViewFacts facts = factsWithCamera(true);
  view::ViewFacts secondFacts = facts;
  secondFacts.camera.verticalFieldOfView = 0.6f;
  secondFacts.camera.farDistance = 50.0f;
  auto split = std::make_unique<view::FrameFacts>();
  split->viewCount = 2;
  split->views[0] = split->views[1] = facts;
  split->views[0].camera.verticalFieldOfView = 0.9f;
  split->views[0].viewport = {0.0f, 0.0f, 0.5f, 1.0f};
  split->views[1].camera.verticalFieldOfView = 1.2f;
  split->views[1].camera.farDistance = 200.0f;
  split->views[1].viewport = {0.5f, 0.0f, 0.5f, 1.0f};
  const render::Layer2d layer;
  const auto hashOf = [](const render::CommandStream* stream) { return render::hashCommandStream(*stream); };
  for (int round = 0; round < 3; ++round) {
    const auto single = builder.value->build(facts, facts, 0.5f);
    CHECK(single.ok() && single.value != nullptr);
    if (!single.ok()) return;
    const std::uint64_t singleHash = hashOf(single.value);
    if (round == 0) {   // (a split frame resets the pictures' histories, so only the first single picture is the twin's)
      const auto alone = twin.value->build(facts, facts, 0.5f);
      CHECK(alone.ok() && alone.value != nullptr && singleHash == hashOf(alone.value));   // as the twin's, which built nothing else
    }
    const auto second = builder.value->buildSecondPicture(secondFacts, secondFacts, 0.5f, layer, nullptr);
    CHECK(second.ok() && second.value != nullptr && second.value != single.value);
    if (!second.ok()) return;
    const std::uint64_t secondHash = hashOf(second.value);
    CHECK(hashOf(single.value) == singleHash);   // the second picture left the single one's stream alone
    // A split frame's two views are the two slots (view 0 the single picture's, view 1 the second picture's: a menu scene never splits, and a race never draws a second picture), written whole.
    const auto views = builder.value->buildViews(*split, *split, 0.5f);
    CHECK(views.ok() && views.value.count == 2 && views.value.stream[0] == single.value && views.value.stream[1] == second.value);
    if (!views.ok() || views.value.count != 2) return;
    const std::uint64_t left = hashOf(views.value.stream[0]), right = hashOf(views.value.stream[1]);
    CHECK(singleHash != secondHash && singleHash != left && singleHash != right && secondHash != left && secondHash != right && left != right);   // each build's facts show in its stream: a stream cannot be another's
    // The reverse: a single picture built after the split rewrites view 0's slot alone, a second one view 1's alone.
    const auto again = builder.value->build(facts, facts, 0.5f);
    CHECK(again.ok() && again.value == single.value && hashOf(views.value.stream[1]) == right);
    const std::uint64_t afterSingle = hashOf(again.value);
    CHECK(afterSingle != left && afterSingle != right);
    const auto secondAgain = builder.value->buildSecondPicture(secondFacts, secondFacts, 0.5f, layer, nullptr);
    CHECK(secondAgain.ok() && secondAgain.value == second.value && hashOf(again.value) == afterSingle);
    const std::uint64_t afterSecond = hashOf(secondAgain.value);
    CHECK(afterSecond != left && afterSecond != right && afterSecond != afterSingle);
    // The next split frame is built into the capacity of the last: the pointers stay the slots.
    const auto next = builder.value->buildViews(*split, *split, 0.5f);
    CHECK(next.ok() && next.value.stream[0] == views.value.stream[0] && next.value.stream[1] == views.value.stream[1] && hashOf(next.value.stream[0]) != hashOf(next.value.stream[1]));
  }
}

// Once the scene is on the GPU the builder lets its texels go (docs/status/k8/memory.md): the pictures' sizes and levels stay, the frames it builds are the same as a twin's that kept them.
static void theFrameBuilderReleasesItsTexelsAndBuildsTheSameFrames() {
  render::Settings settings;
  assets::RenderAssets withPicture;
  assets::CourseTexture picture;   // a course's picture, indexed in the assets (here colour words, the game's: 0x80 opaque)
  for (const auto& [width, height, word] : {std::tuple{8u, 4u, 0x80204080u}, std::tuple{4u, 2u, 0x80102040u}}) {
    assets::CpuTexture level;
    level.width = width;
    level.height = height;
    level.colours.assign(std::size_t{width} * height, word);
    picture.levels.push_back(std::move(level));
  }
  withPicture.courseTextures.add(assets::geometry::TextureKey{}, picture);
  auto kept = host::FrameBuilder::make(withPicture, bareHudArt(), settings, kamata::render::MipRule::Lifted);
  auto released = host::FrameBuilder::make(withPicture, bareHudArt(), settings, kamata::render::MipRule::Lifted);
  CHECK(kept.ok() && released.ok());
  if (!kept.ok() || !released.ok()) return;
  CHECK(released.value->scene().textures.size() == kept.value->scene().textures.size() && !released.value->scene().textures.empty());
  released.value->releaseTexels();
  bool emptied = true, sized = true;
  for (std::size_t t = 0; t < released.value->scene().textures.size(); ++t) {
    const auto& now = released.value->scene().textures[t].levels;
    const auto& before = kept.value->scene().textures[t].levels;
    sized = sized && now.size() == before.size();
    for (std::size_t l = 0; l < std::min(now.size(), before.size()); ++l) {
      emptied = emptied && now[l].texels.empty() && now[l].texels.capacity() == 0;
      sized = sized && now[l].width == before[l].width && now[l].height == before[l].height;
    }
  }
  CHECK(emptied && sized);
  const auto a = kept.value->build(factsWithCamera(true), factsWithCamera(true), 0.5f);
  const auto b = released.value->build(factsWithCamera(true), factsWithCamera(true), 0.5f);
  CHECK(a.ok() && b.ok() && a.value != nullptr && b.value != nullptr && render::hashCommandStream(*a.value) == render::hashCommandStream(*b.value));
}

// The pacing of a windowed run: a rate asked for is the program's own clock whatever the compositor says; else the compositor's refresh (Fixed at 240 Hz, Accumulated at 144);
// else, with no timing from it, 60 a second on the program's own clock; a period that cannot be paced is refused with the cause.
static void thePacingFollowsTheRateTheDisplayOrTheClock() {
  const auto asked = host::choosePacingFor({host::RateChoice(240), false}, {true, 6'944'444});
  CHECK(asked.ok() && asked.value.presentation == host::Presentation::OwnClock && asked.value.ownClock() && asked.value.pacing.kind == render::PacingKind::Fixed && asked.value.pacing.framesPerTick == 4);
  const auto fixed = host::choosePacingFor({host::RateChoice(0), false}, {true, 4'166'700});
  CHECK(fixed.ok() && fixed.value.presentation == host::Presentation::DisplaySync && !fixed.value.ownClock() && fixed.value.pacing.kind == render::PacingKind::Fixed && fixed.value.pacing.framesPerTick == 4);
  const auto uneven = host::choosePacingFor({host::RateChoice(0), false}, {true, 6'944'444});
  CHECK(uneven.ok() && !uneven.value.ownClock() && uneven.value.pacing.kind == render::PacingKind::Accumulated);
  const auto none = host::choosePacingFor({host::RateChoice(0), false}, {false, 0});
  CHECK(none.ok() && none.value.ownClock() && none.value.pacing.framesPerTick == 1 && none.value.description.find("compositor") != std::string::npos);
  // A display below 60 Hz (25 Hz, or 59.5) is not refused: it is the fallback, the simulation still at 60 ticks to the second (owner, 2026-11-25). Only that pacing catches up.
  for (const std::int64_t period : {40'000'000, 16'806'723}) {
    const auto slow = host::choosePacingFor({host::RateChoice(0), false}, {true, period});
    CHECK(slow.ok() && slow.value.ownClock() && slow.value.presentation == host::Presentation::OwnClock && slow.value.pacing.catchUp && slow.value.pacing.framesPerTick == 1);
    CHECK(slow.value.description.find("below 60 Hz") != std::string::npos && slow.value.description.find(std::to_string(period)) != std::string::npos);
  }
  // Catch-up is the own clock at the game's 60 (owner, 2026-11-25), with or without --vrr, and the fallback; the display's pacing (60 Hz and above, trusted), a compositor with no timing and the other
  // own-clock rates keep "late picture, never a tick".
  const auto sixty = host::choosePacingFor({host::RateChoice(60), false}, {true, 4'166'700});
  CHECK(sixty.ok() && sixty.value.ownClock() && sixty.value.pacing.catchUp);
  CHECK(host::choosePacingFor({host::RateChoice(60), false}, {false, 0}).value.pacing.catchUp && host::choosePacingFor({host::RateChoice(60), true}, {false, 0}).value.pacing.catchUp);
  CHECK(!asked.value.pacing.catchUp && !host::choosePacingFor({host::RateChoice(120), false}, {false, 0}).value.pacing.catchUp);   // 240 and 120 on the own clock (Fixed)
  CHECK(host::choosePacingFor({host::RateChoice(90), false}, {false, 0}).value.pacing.catchUp);   // 90 on the own clock: Accumulated, caught up (owner, 2026-11-29)
  const auto display60 = host::choosePacingFor({host::RateChoice(0), false}, {true, 16'666'667});
  CHECK(display60.ok() && !display60.value.ownClock() && !display60.value.pacing.catchUp);
  CHECK(!fixed.value.pacing.catchUp && !uneven.value.pacing.catchUp && !none.value.pacing.catchUp);   // the display at 240 and 144, no timing
  CHECK(!host::choosePacingFor({host::RateChoice(0), true}, {true, 16'666'667}).value.pacing.catchUp && !host::choosePacingFor({host::RateChoice(0), true}, {true, 4'166'700}).value.pacing.catchUp);   // --vrr alone: the panel's top rate
  CHECK(!host::choosePacingFor({host::RateChoice(0), false}, {true, 0}).ok());
  CHECK(!host::choosePacingFor({host::RateChoice(0), true}, {true, 40'000'000}).ok());   // a variable-refresh panel's best below 60 Hz is still refused: its own clock runs the rate
  // --vrr: always the program's own clock; the pictures as fast as the machine draws them (uncapped), capped under the compositor's top rate (owner, 2026-12-01); the rate asked for is the top of the range.
  const auto vrr240 = host::choosePacingFor({host::RateChoice(0), true}, {true, 4'166'700});
  CHECK(vrr240.ok() && vrr240.value.presentation == host::Presentation::OwnClockTearing && vrr240.value.ownClock() && vrr240.value.pacing.kind == render::PacingKind::Uncapped && vrr240.value.pacing.minPicturePeriod > 4'166'700);
  const auto vrr144 = host::choosePacingFor({host::RateChoice(0), true}, {true, 6'944'444});
  CHECK(vrr144.ok() && vrr144.value.ownClock() && vrr144.value.pacing.kind == render::PacingKind::Uncapped && vrr144.value.pacing.minPicturePeriod > 6'944'444);
  const auto vrrAsked = host::choosePacingFor({host::RateChoice(180), true}, {false, 0});
  CHECK(vrrAsked.ok() && vrrAsked.value.pacing.framesPerTick == 3 && vrrAsked.value.description.find("variable refresh") != std::string::npos);
  const auto vrrBlind = host::choosePacingFor({host::RateChoice(0), true}, {false, 0});
  CHECK(vrrBlind.ok() && vrrBlind.value.ownClock() && vrrBlind.value.pacing.framesPerTick == 1);
  // --fast-forward: a tick a picture, the own clock, presented without waiting, never waited for; whatever the compositor says; no catch-up; it takes neither a rate nor --vrr.
  for (const host::CompositorTiming compositor : {host::CompositorTiming{true, 4'166'700}, host::CompositorTiming{false, 0}}) {
    const auto fast = host::choosePacingFor({host::RateChoice(0), false, true}, compositor);
    CHECK(fast.ok() && fast.value.unpaced && fast.value.ownClock() && fast.value.presentation == host::Presentation::OwnClockTearing);
    CHECK(fast.value.pacing.kind == render::PacingKind::Fixed && fast.value.pacing.framesPerTick == 1 && fast.value.pacing.framePeriod > 0 && !fast.value.pacing.catchUp);
    CHECK(fast.value.description.find("fast-forward") != std::string::npos);
  }
  CHECK(!host::choosePacingFor({host::RateChoice(120), false, true}, {false, 0}).ok() && !host::choosePacingFor({host::RateChoice(0), true, true}, {false, 0}).ok());
  CHECK(!asked.value.unpaced && !vrr240.value.unpaced && !host::fallbackPacing().unpaced);
}

// The pacing a windowed run falls back to: 60 a second on the program's own clock, not presented in sync, with the catch-up of ticks (the one place it is set). A request for it by hand and the
// fallback of a display below 60 Hz are the same pacing.
static void theFallbackPacingIsSixtyOnTheOwnClockWithCatchUp() {
  const host::PacingChoice fallback = host::fallbackPacing();
  CHECK(fallback.pacing.kind == render::PacingKind::Fixed && fallback.pacing.framesPerTick == 1 && fallback.pacing.framePeriod == render::fixedPacing(1).framePeriod && fallback.pacing.catchUp);
  CHECK(fallback.presentation == host::Presentation::OwnClock && fallback.ownClock() && !fallback.description.empty());
  CHECK(!render::fixedPacing(1).catchUp);   // a pacing is plain unless the host asks
}

// How a run ends: the code says whether it was as asked, and a run the user ended early is not compared.
static void theExitCodeSaysWhatHappened() {
  host::RaceVerdict done;
  done.ticks = 10;
  done.replayHash = 0xABCDEF;
  CHECK(host::raceExitCode(done, "") == host::kRaceExitSame);
  CHECK(host::raceExitCode(done, "0000000000abcdef") == host::kRaceExitSame);
  CHECK(host::raceExitCode(done, "0000000000abcdee") == host::kRaceExitDifferent);
  host::RaceVerdict refused = done;
  refused.refusal = "a function refused at tick 3";
  CHECK(host::raceExitCode(refused, "") == host::kRaceExitDifferent);
  host::RaceVerdict user = done;
  user.stoppedByUser = true;
  CHECK(host::raceExitCode(user, "") == host::kRaceExitSame);                       // ended by the user, nothing to compare
  CHECK(host::raceExitCode(user, "0000000000abcdef") == host::kRaceExitDifferent);  // a hash of half a run is not the expected one
}

// The default race takes the controls it is given (through the controller's sample, tests/host_controls_test.cpp) and idle ones with none (the headless run), and has the vibration it is asked for.
static void theDefaultRaceTakesTheControlsItIsGiven() {
  const auto source = host::RaceSource::open("");
  CHECK(source.ok());
  host::ControlState held;
  held.left = true;
  held.throttle = 0xFF;
  const auto live = source.value.input(5, held), quiet = source.value.input(5, std::nullopt);
  CHECK(live.ok() && quiet.ok() && live.value.pads[0].buttons == host::controllerSamples(held)[0].buttons && quiet.value.pads[0].buttons == 0);
  CHECK(source.value.setups()[0].vibrationOff == 1);   // the vibration is off unless a run played by hand asks
  const auto felt = host::RaceSource::open("", host::Vibration::On);
  CHECK(felt.ok() && felt.value.setups()[0].vibrationOff == 0 && felt.value.setups()[1].vibrationOff == 0);
}

static void theSoundReportComesFromTheSourceElseTheMixer() {
  const auto opened = host::RaceSource::open("");
  CHECK(opened.ok());
  if (!opened.ok()) return;
  CHECK(!opened.value.soundReport(0).has_value());   // the default race brings none
  sim::SoundReport given;
  given.voices[7] = sim::kReportOn;
  sim::SoundReport second;
  second.voices[8] = sim::kReportKeyDisagrees;
  const host::RaceSource withReports = opened.value.withSoundReports({given, second});
  CHECK(withReports.soundReport(0) && withReports.soundReport(0)->voices[7] == sim::kReportOn);
  CHECK(withReports.soundReport(1) && withReports.soundReport(1)->voices[8] == sim::kReportKeyDisagrees);
  CHECK(!withReports.soundReport(2).has_value());   // past the list: the mixer's
  CHECK(!opened.value.soundReport(0).has_value());  // the original is unchanged

  // A mixer that has said something: a voice started on a sample it does not have is on and ended at once.
  host::RaceSound sound{host::SoundAssets{}};
  sim::Events events;
  sim::VoiceChange change{};
  change.voice = 3;
  change.fields = {true, true, true, true, true, true, true};
  events.sound = {change, sim::VoiceKey{3, true}};
  sound.step(events);
  sound.step(sim::Events{});   // the game reads a tick late (SoundAdapter::readBack): this tick's report is the first block's
  const sim::SoundReport mixers = host::soundReadBackFor(opened.value, 5, &sound).report;
  CHECK(mixers.voices[3] == (sim::kReportOn | sim::kReportKeyDisagrees) && mixers.voices[7] == 0);   // no report from the source: the mixer's
  CHECK(host::soundReadBackFor(withReports, 0, &sound).report.voices[7] == sim::kReportOn && host::soundReadBackFor(withReports, 0, &sound).report.voices[3] == 0);   // the source's wins
  CHECK(host::soundReadBackFor(opened.value, 5, nullptr).report.voices[3] == 0);   // no sound at all: silent

  // The streams' progress follows the same rule: the mixer's (a slot with nothing to play goes on at the pitch's clock), the source's when it brings the reply (none), none without sound.
  CHECK(host::soundReadBackFor(opened.value, 5, &sound).progress.pagesPlayed[2] == 2);   // the second tick of the clock (1.64 pages a tick: 1, then 2)
  CHECK(host::soundReadBackFor(withReports, 0, &sound).progress.pagesPlayed[2] == 0);
  CHECK(host::soundReadBackFor(opened.value, 5, nullptr).progress.pagesPlayed[2] == 0);
}

// The sound load is seeded from the frame word of the first call to the cars' sound less the lead the load ran before it (a race's, the demo's), and a race starts its generator where the loader
// leaves it only when the host designed it, it is heard and it has tables (docs/behaviour/audio-host.md 9).
static void theSoundLoadsFrameWordAndTheGeneratorsStartAreChosenByTheRaceKind() {
  host::RaceStart start;
  start.frameWordStart = 500;
  CHECK(host::soundLoadFrameWord(start, core::RaceMode::GrandPrix) == 500 + 1 - host::kRaceLoadLeadFrames);
  CHECK(host::soundLoadFrameWord(start, core::RaceMode::Demo) == 500 + 1 - host::kDemoLoadLeadFrames);
  start.frameWordStart = 10;   // before the lead: the arithmetic is unsigned and wraps
  CHECK(host::soundLoadFrameWord(start, core::RaceMode::GrandPrix) == 10u + 1u - host::kRaceLoadLeadFrames);

  start.config.libraryRandom = 111;
  sim::SoundData tables;
  tables.enabled = true;
  tables.libraryAfterLoad = 222;
  CHECK(host::libraryRandomAtStart(start, false, true, tables) == 222);    // a designed race that is heard: where the loader left it
  CHECK(host::libraryRandomAtStart(start, true, true, tables) == 111);     // a replay keeps its start block's
  CHECK(host::libraryRandomAtStart(start, false, false, tables) == 111);   // the demo (not heard): the flow replaces it
  tables.enabled = false;
  CHECK(host::libraryRandomAtStart(start, false, true, tables) == 111);    // no tables, no draws of the loader
}

// The options' volume settings reach the race's tables as the game's bytes (0x334380): the record's volumes plus one for ramps 0 to 2, ramp 3 untouched; a step beyond the 16 of the tables is refused and changes nothing.
static void theOptionsVolumesReachTheRacesTables() {
  career::Record record{};
  record.volume_0 = 3;
  record.volume_1 = 14;
  record.volume_2 = 0;
  const core::LiveSoundSteps steps = host::soundStepsOf(record);
  CHECK(steps[0] == 4 && steps[1] == 15 && steps[2] == 1);
  sim::RampLevels levels;
  levels.selector = {13, 13, 13, 7};
  levels.table[0][4] = 0x1234;
  CHECK(host::applySoundSteps(levels, steps).ok());
  CHECK(levels.selector[0] == 4 && levels.selector[1] == 15 && levels.selector[2] == 1 && levels.selector[3] == 7);
  const sim::SoundLevelOptions options = sim::soundLevelOptionsOf(levels);   // the cars' sound reads the same words
  CHECK(options.choice == levels.selector && sim::optionLevel(options, 0) == 0x1234);
  record.volume_1 = 40;   // a corrupt save's byte: the last step, for the menus' sound and the races alike
  CHECK(host::soundStepsOf(record)[1] == 15);
  const core::LiveSoundSteps beyond{4, 16, 1};
  const core::Status refused = host::applySoundSteps(levels, beyond);
  CHECK(!refused.ok() && refused.error.find("ramp 1") != std::string::npos && levels.selector[0] == 4);
}

int main() {
  theOptionsVolumesReachTheRacesTables();
  theSoundLoadsFrameWordAndTheGeneratorsStartAreChosenByTheRaceKind();
  theSoundReportComesFromTheSourceElseTheMixer();
  theCommandLineIsRead();
  aBadCommandLineIsRefusedAndNamed();
  theStandingsJumpIsAcceptedWithItsShots();
  theScriptHoldsEachPressForAFewTicks();
  theRecordingOptionsAreReadAndTheirCombinationsChecked();
  aScriptedViewPressReachesThePadsOfTheSource();
  theRangeNamesTheLastPictureOfEachTickAndTheirFiles();
  aViewPressIsCheckedAgainstTheRun();
  theDefaultRaceIsOneTheLoaderAccepts();
  theInputOfATickCountsTheFrameWord();
  aReplayIsCheckedAgainstTheComputedEndOfTheFlyover();
  aReplayIsOpenedAndReadByTick();
  aRecordedPauseChoiceIsRead();
  theRecordedPauseChoiceIsAuthoritative();
  aReplayThatIsNotTheirsIsRefused();
  theSourceIsTheDefaultRaceWithNoReplay();
  theSourceIsAReplayFileWhenOneIsNamed();
  aPathIsCheckedBeforeARunWritesIt();
  theCarsAreDrawnAsTheirEntriesModels();
  theMeshAndTheAnchorsComeFromTheSameModel();
  theFrameBuilderBuildsNothingWithoutACamera();
  theFrameBuilderStreamSlotsDoNotAlias();
  theFrameBuilderReleasesItsTexelsAndBuildsTheSameFrames();
  thePacingFollowsTheRateTheDisplayOrTheClock();
  theFallbackPacingIsSixtyOnTheOwnClockWithCatchUp();
  theExitCodeSaysWhatHappened();
  theDefaultRaceTakesTheControlsItIsGiven();
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
