#pragma once
// The command line of `kamata` (K3 plan section 1): `kamata --race` runs a race, headless or in a window; `kamata` alone starts the game's flow in a window, at the logo, and runs the
// default race after the title (src/flow, register D489). Parsing only: no file is opened and no environment variable is read here.
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <vector>

#include "core/outcome.h"
#include "host/character_skin_policy.h"
#include "host/control_script.h"
#include "host/hold_script.h"
#include "host/menu_jump.h"
#include "host/menu_script.h"
#include "host/pad_layout.h"
#include "host/shot_range.h"
#include "host/player_settings.h"
#include "host/vibration.h"
#include "host/view_choices.h"
#include "host/wheel_device.h"
#include "host/wheel_ffb.h"

namespace kamata::host {

// A developer's choice of the pixel shader's stencil reference (`RaceOptions::devStencilRef`): the adapter's report, never, or always.
enum class StencilRefChoice : std::uint8_t { Auto, Off, On };

// After `afterPictures` pictures the window is made `width` x `height`.
struct ResizeAt {
  std::uint64_t afterPictures = 0;
  std::uint32_t width = 0, height = 0;
};

// After `pictures` pictures the rate is changed to `rate` while the run goes (a developer's check of `LiveSettings::setPacing`).
struct LiveRateAt {
  std::uint64_t pictures = 0;
  RateChoice rate;
};

struct RaceOptions {
  std::string replay;           // the replay file; empty: the designed default race with idle pads
  // The designed race `--race` runs when it is given no replay (K6 H1b): the mode (an index into `host::raceModes()`; none: the default race, the Grand Prix), and what the mode's screen lets the player choose. A replay carries its own start.
  std::optional<std::size_t> mode;   // --mode <slug>; --two-players is --mode two-players
  bool reverse = false;          // --reverse: the reverse course
  std::optional<int> timeOfDay;  // --time-of-day day|evening|night
  std::optional<int> laps;       // --laps N
  std::string disc;              // the user's disc (a CHD or a folder of its files); empty: the environment's
  bool flow = false;             // no --race: the windowed flow (the logo, the title, the demo and the title again until Start, then the game's menus), not the race alone; implies `menus`
  std::optional<std::uint64_t> pressStartAt;   // --press-start-at N: the flow presses Start itself from its tick N (a run that no one plays); the flow's option only
  std::vector<ScriptedPress> script;   // --press BUTTON@TICK (repeatable): the flow's controls when it has none of its own (a hidden window); the flow's option only, ours (control_script.h)
  bool headless = false;         // no window, no device: the race is run, its facts and frames built and hashed
  std::string expect;            // the replay hash the run must give (16 hex digits); empty: none asked
  std::uint64_t maxTicks = UINT64_MAX;  // stop after this many ticks (the whole replay by default)
  unsigned threads = kDefaultThreads;          // the threads that lift the course and the cars at load
  std::uint32_t width = kDefaultWindowWidth;    // the size of the picture the frames are built for
  std::uint32_t height = kDefaultWindowHeight;
  // The deterministic run (a device, no window): the display is a counter clock, one picture to a tick or N, every picture into an offscreen target; `--shot` writes one of them.
  bool deterministic = false;        // --deterministic (implied by --shot); the picture is 640 x 448, the game's own screen, unless --size says otherwise
  std::optional<std::uint64_t> shot; // --shot T: the last picture of tick T (T + 1 ticks run) is written to `out` as a PNG
  std::string out;                   // --out: where the shot goes (default shot.png); with --shot-range, its stem (a trailing .png is dropped): <stem>-<tick, 6 digits>.png
  // The recording options of the deterministic run, for trailer footage (ours, developer-only, `--race` only; none changes a run that does not use them). --autodrive and --race-press view@T go with the deterministic run and the headless run only:
  std::optional<ShotRange> shotRange;   // --shot-range A-B (implies the deterministic run like --shot; not with --shot): the last picture of every tick A to B is written to <--out stem>-<tick>.png, and the run stops after B
  std::string soundOut;              // --sound-out file.wav: the race's mixed sound of every tick the deterministic run ran (16-bit stereo, 48 kHz) is written to this WAV
  bool autodrive = false;            // --autodrive: the game's autopilot drives the player's car with full throttle (`SimData::testing.autodrive`: the oracle's own autodrive); refused with --record (`checkDebugOptions`) and in a windowed run
  std::vector<std::uint64_t> viewPressTicks;   // --race-press view@T on --race (repeatable): the race's view button pressed at race tick T (`RaceSource::withViewPresses`; checked by `checkViewPresses`)
  bool temporal = true;              // --taa / --no-taa: the temporal resolve; a --shot is drawn without it unless --taa is given (the owner's decision 2026-11-08: comparisons are of the scene pass's own picture)
  bool checkInputs = false;          // --check-inputs: the temporal resolve's inputs of every picture are read back and checked (slow; the gate's first-frame item)
  std::optional<std::uint32_t> picturesPerTick;   // --pictures-per-tick: 1 to 4 (alpha from the pacer's table); 1 when not given
  // The windowed run's options (refused with --headless, which makes no window and no device):
  bool hidden = false;           // the window is made and never shown: the swap chain and the loop run with no flip on a display (the tests, the automated runs)
  // The window covers the display (borderless, at the desktop's size; Alt+Enter or F11 switches while it runs). By default a run played by hand with no --size or --resize-at is full screen; --fullscreen and --windowed say it.
  bool fullScreen = false;
  FullScreenMode fullScreenMode;   // the display's mode in full screen (kamata.ini fullscreen_resolution only, no command-line switch): the desktop's by default, and in every run nobody plays
  RateChoice rate = kDefaultRate;           // host/rate_choice.h: the display's rate, pictures a second on the presenter's own timeline whatever the display says, or uncapped (as fast as the machine draws, tearing)
  std::optional<ResizeAt> resizeAt;   // --resize-at: the check of the resize, which no one drags a hidden window for
  std::optional<std::uint64_t> removeDeviceAt;   // --remove-device-at N (a developer's test of the device-lost path): the graphics device is removed for real after N pictures, and the run must end as a lost device
  std::optional<LiveRateAt> liveRateAt;   // --live-rate P:RATE (a developer's switch, settings plan S1b): after P pictures the rate is changed to RATE through the settings menu's call (`LiveSettings::setPacing`), once
  std::optional<HoldPlan> settingsHold;   // --settings-hold T:N (a developer's switch, settings plan S1): the run is held at tick T (the flow's, as --press counts; --race's own) for N pictures, as the settings menu will hold it (host/run_hold.h)
  std::optional<MenuPlan> settingsMenuAt;   // --settings-menu-at T:N[:PAGE] (a developer's switch, settings plan S3): the settings menu is opened at tick T for N pictures (host/menu_script.h), as Select and Back would; the deterministic run takes it too (its --shot is then the menu's picture)
  std::uint32_t sceneMinWeight = 400;   // --scene-part-weight N (a developer's option, tests): the least weight of a part (`render::kMinWeightPerPart`); a small one cuts a small scene, to check that parts draw the same picture
  std::optional<unsigned> sceneParts;   // --scene-parts N (K10 deck pacing): at most N command lists for a picture's scene pass (0 or 1: one list); none: the windowed run's race, menu, cinematic and demo recorders take `render::kDefaultSceneParts` on Direct3D 12 and one list on Metal (`host::live::defaultSceneParts`), and every other recorder, the deterministic run included, one list
  // The swap chain's maximum frame latency asked for (K10 demo race; the number is `live::frameLatencyFor` of this, `runningUnderWine` and the built backend, host/live/device_support.h): auto unless kamata.ini's `[display] frame_latency` (a run
  // played by hand) or --frame-latency 1|2 (a developer's override, which wins over the ini) says. 1: CPU and GPU in series (no added input latency); 2: the next picture's CPU work overlaps this one's GPU work, up to one picture more
  // of input latency; auto: 2 under Wine or Proton (the Steam Deck, owner 2026-11-30) and on the Mac (Metal), 1 on Windows. The recorders have two frame slots, so no more than 2. Only the windowed run makes a swap chain, so only it reads this.
  FrameLatencyRequest frameLatency;
  std::uint32_t displayLatency = 2;  // --latency: refresh periods the compositor holds a picture after the next refresh (2 measured on the RTX, windowed flip model)
  bool fastForward = false;      // --fast-forward (a developer's option of the windowed run): a tick a picture as fast as the machine goes, no display sync, silent; the run is much faster than real time
  bool vrr = kDefaultVrr;              // a variable-refresh panel: Tearing presents, as fast as the machine draws them, capped under the panel's top rate (`kVrrCapPercent`); an explicit rate is the top of its range
  bool noFocusWatch = false;     // --no-focus-watch: a window without input focus does not suspend the run (a measurement run never suspends: `watchFocus`)
  std::string frameLog;          // write the frame log (CSV, render/present/plan/frame_log.h) to this file
  std::string adapter;           // the graphics adapter, by position or part of its name; empty: the high-performance adapter (Windows' ranking)
  bool debug = false;            // the graphics API's debug layer
  bool debugReport = false;      // with it (`--debug-report` sets both): the layer's errors do not end the run; every message is listed at its end (`FlushOnExit`)
  bool gpuCrashReport = false;   // --gpu-crash-report: record the command lists' breadcrumbs for a lost device's report (about 5% of the GPU frame time; the one home of the switch)
  bool gpuValidation = false;    // with it (`--gpu-validation` sets both): the layer's validation on the GPU timeline too (slow; K10 H1's hunt for invalid calls)
  bool sound = kDefaultSound;             // --no-sound: the windowed run opens no audio device (the mixer still runs: the simulation reads what it says, so the replay hash is one)
  bool rumble = kDefaultRumble;            // --no-rumble: the race plays with the game's vibration switch off and the controller is never told to vibrate (every test launch has it)
  PadLayout padLayout = kDefaultPadLayout;  // --pad-layout game|analog: the gamepads' layout (host/pad_layout.h)
  // The wheel and its force feedback (kamata.ini [controls] and [ffb]; ours, RRV-arcade/FFB-IMPLEMENTATION-PLAN.md
  // Phase 4). They reach a run played by hand only: the window makes the wheel and its haptic thread there.
  WheelConfig wheel;                        // how the wheel is read: device, axes, calibration, dead zone, range
  bool ffb = true;                          // the wheel's haptic device and torque are made
  FfbTuning ffbTuning;                      // the model's gains and components
  std::string ffbLogPath;                   // the force feedback's diagnostic log ([ffb] log or KAMATA_FFB_LOG), empty for none
  bool extraChaseCamera = false;            // --extra-chase-camera / --no-extra-chase-camera (kamata.ini extra_chase_camera; ours): the view button has a farther chase camera after the game's (`RaceStart::extraChaseCamera`)
  // K9's graphics options (kamata.ini [graphics]): always off / Taa in a run nobody plays unless the switch is given (`applyPlayerSettings` never fills them there).
  bool rayShadows = false;                  // --ray-shadows / --no-ray-shadows
  bool rayReflections = false;              // --ray-reflections / --no-ray-reflections
  bool textureFiltering = false;            // --texture-filtering on|off: the world's textures at 16x anisotropic filtering (kamata.ini texture_filtering); off in a run nobody plays unless the switch says on
  bool textureCompression = false;          // --texture-compression on|off: the scene's textures held as BC7 with an exact alpha (render/texture_codec); off in a run nobody plays unless the switch says on
  render::Lighting lighting = render::Lighting::Game;   // --rt-lighting / --no-rt-lighting (RT piece S; kamata.ini lighting): rt implies the ray-traced shadows, `render::rtOptionsOf`
  bool rtDebugMaterials = false;            // --rt-debug materials (RT M4, a developer's switch of --shot: the picture is the ray tracer's material-class view; it turns --ray-shadows on)
  render::AntiAliasing antiAliasing = render::AntiAliasing::Taa;   // --anti-aliasing taa|dlaa|fsr: a run played by hand only
  bool devAntiAliasing = false;             // --dev-anti-aliasing (a developer's switch, K9 V5): lets --anti-aliasing take effect in a --deterministic run and a --shot, whose pictures and hashes are then not the replay's (the own TAA's are the pins)
  std::optional<bool> devCarSplit;          // --dev-car-split on|off (a developer's switch, K13 round 9; the A/B): the car bodies' runs of triangles whose alpha is one everywhere drawn solid (`rhi::DeviceOptions::carSplit`); not given, the backend's default (on for Metal, off for Direct3D 12)
  StencilRefChoice devStencilRef = StencilRefChoice::Auto;   // --dev-stencil-ref auto|off|on (a developer's switch, K10 draw steps): whether the scene's band pairs are one step with the stencil reference written by the pixel shader. auto: when the adapter says it may; off: never (the A/B of the Deck run); on: whatever the adapter says (a test of the fallback when the driver refuses the pipeline)
  ViewChoices view;                         // --draw-distance N: what the picture shows beyond the game's (host/view_choices.h); the simulation and its hashes are the game's whatever they say
  // The game's menus in the window (K8 H0, a developer's switch: the menus are not complete, so a run without `--menus` is exactly what it was):
  bool menus = false;            // the game's menus: always on in the flow (the title's Start leads to them, a race's exits back to them; fast boot C); --menus with --shot: the menus alone on the deterministic run (--shot T is the menus' own tick T)
  bool browse = false;           // --browse (with --menus): the screen browser, ours: F1/F2 the screen before/after, F3 hold, F4 one tick, F5 enter again; an overlay line says the screen and its counts
  std::optional<MenuJump> jump;   // --jump <name> (host/menu_jump.h): a menus' picture with no race (`--menus --shot T --shots ...`; the results' award scenes: host/results_jump.h; the turntable: host/live/turntable_shot.h)
  std::string menuScreen;        // --screen <name>: the screen the menus start in (a registry name); empty: the main menu
  std::vector<std::uint64_t> shotList;   // --shots T1,T2,...: with --menus --shot, the pictures of those menus ticks of one run, written to <--out stem>-<tick>.png
  std::vector<std::uint64_t> flowShots;   // --flow-shots T1,T2,... (a hidden flow, --hidden): the window's picture after the flow's tick T, read from the swap chain's buffer before it is shown, written to <--out stem>-<tick>.png
  bool shotTimes = false;       // --shot-times (with --shots): each picture's drawing time is printed (K8 R1 part 3)
  bool shotAsync = false;       // --shot-async (with --shots): the scenes' cars are built in the background as in the window, and a picture does not wait for them
  bool logStates = false;       // --menus-states (with --menus): a line on standard error whenever the machine's group, screen or state changes (to script --press by the tick)
  std::optional<std::uint64_t> shotRace;   // --shot-race N (with --menus --shot T): the menus run up to T ticks until they choose a race, which is then loaded and run on the deterministic run and its tick N is the picture (K8 H1)
  std::vector<std::uint64_t> raceShotList;   // --race-shots T1,T2,...: with --shot-race N, also the pictures of those race ticks (K8 H3: a race with the player's screen, so its pause can be shown), to <--out stem>-r<tick>.png
  std::vector<ScriptedPress> raceScript;     // --race-press BUTTON@TICK (repeatable): the player's controls in the race of --shot-race, by race tick (K8 H3: the press that pauses it); with it the race runs through the player's race screen.
  std::string save;              // --save <file>: the career the menus show, a slot-0 entry of Kamata's career file (kamatatool save-presets makes three); empty: a fresh record
  std::string record;            // --record <file>: the windowed run writes the pad samples its ticks consumed as a replay (docs/formats/REPLAY.md) when it ends
  std::string recordFlow;        // --record-flow <file> (ours): the flow run played by hand writes the controls of every flow tick, with what a replay needs, when it ends (host/flow_track.h, docs/formats/FLOW_TRACK.md)
  std::string playFlow;          // --play-flow <file> (ours, a hidden flow): the flow is fed a recorded run's controls instead of --press, and ends at the last of them
  // A developer's option (V8, register D2013), by the command line alone (never kamata.ini): F9 in a race the player plays ends it as a win, in first place, and everything after goes the way a win goes (host/race_stage.h).
  // The race it was used in is not recorded (no last_race.krpl, no --record file). A run with no window and the deterministic run refuse it: nobody presses a key there.
  bool devWinKey = false;        // --dev-win-key
  // OURS, not an argument: the debug cycle of the camera button, set once from KAMATA_DEBUG_CAMERA_CYCLE by `resolveEnvironment` (prepared_race.h) beside the disc's variables, or by a test. The view button (which reaches the pad of a
  // race the player plays in any case: the game's toggle) then steps the race camera through every ported mode. Never applied to a race that runs from a replay file; refused together with a recording (`checkDebugOptions`).
  bool debugCameraCycle = false;
  // OURS, not an argument: where the opening cinematic's character may be skinned, set once from KAMATA_CHARACTER_SKIN (`auto` or `cpu`) by `resolveEnvironment`; a test sets the field.
  CharacterSkinPolicy characterSkin = CharacterSkinPolicy::Auto;
  // OURS, not arguments: the player's files in the data root beside the exe (host/live/portable_launch.h), set by the entry point in a run played by hand (host/launch_policy.h); empty in any other run and in a test's options (no career is read or written and
  // no last race recorded).
  std::string careerFile;        // kamata.ini `career`: the career the menus' save store is over (K8 H0), made only when a screen saves
  std::string lastRaceFile;      // last_race.krpl: the race last played by hand
  std::string dlssFolder;        // the `dlss` folder of the player's files, where NVIDIA's DLSS files for DLAA are kept (K9 AA2; host/live/dlss_launch.h)
  // OURS, not arguments: the settings menu's launch (settings plan S3/S4), set by the entry point from kamata.ini in a run played by hand, and by a test; not enabled otherwise (a run nobody plays has no menu unless --settings-menu-at asks).
  struct SettingsMenuSetup {
    bool enabled = false;                          // Select and F1 open the menu
    std::string iniFile;                           // where the menu writes its changes when it closes (kamata.ini beside the exe); empty: nowhere
    bool firstStart = false;                       // `settings_shown` is not true: the menu opens by itself once, over the logo
    std::map<std::string, std::string> written;    // `section.key` -> the text kamata.ini holds (a key not here has its default)
    std::vector<std::string> byCommandLine;        // `section.key`s a command-line switch set in this run
  } settingsMenu;

  // Whether someone plays the run: a window that is shown, no hash to reproduce, and not the deterministic run. Only such a run reads the controllers, is heard and vibrates.
  // Whether the pad samples a recording holds reproduce the race: false for a race that needs something else to run (the camera cycle, the autopilot). The one rule `checkDebugOptions` and the recordings' plan read.
  bool padsReproduceRace() const { return !debugCameraCycle && !autodrive; }
  bool playedByHand() const { return !headless && !deterministic && !hidden && expect.empty(); }
  // Whether a load that is late holds the run (the wait's black tick, the menus' entry, the garage's car gate): a run played by hand does, so that no picture stalls, but a held tick is a tick more than a run that waits has, and the
  // flow's random seeds are made from the tick. A run that is recorded (--record-flow) therefore waits as a hidden run does: its ticks are the ticks of the replay, and a late load is a hitch in the picture instead.
  bool holdsLateLoads() const { return playedByHand() && recordFlow.empty(); }
  // Whether DLAA or FSR may draw this run: the one rule (the parse's refusal and the settings' carry read it). A run played by hand (not a fast-forward, which nobody plays); a developer's --dev-anti-aliasing also
  // lets a run with a device that nobody plays (--deterministic, --shot, --hidden, --expect) draw with it, its pictures then not the replay's. Every other run is drawn with the own TAA.
  bool vendorAntiAliasingAllowed() const { return !fastForward && (playedByHand() || (devAntiAliasing && !headless)); }
  // Whether a ray-tracing request that the device cannot serve fails the run instead of being dropped with a line: a run nobody plays (its hashes and pictures are of what the command line asked for).
  bool refusesRayTracingDowngrade() const { return !playedByHand() || fastForward; }
  // Whether a window without input focus suspends the run (live_run.cpp, host/focus_watch.h): a run played by hand, unless it is a measurement (it writes a frame log or stops after --ticks) or --no-focus-watch says so.
  // A measurement launched from a script must not wait for a click.
  bool watchFocus() const { return playedByHand() && !noFocusWatch && frameLog.empty() && maxTicks == UINT64_MAX; }
  // Whether the race's pad setup has the vibration on: a run played by hand with the rumble not turned off.
  Vibration vibration() const { return playedByHand() && rumble ? Vibration::On : Vibration::Off; }
};

// `args` are the arguments after the program's name; without `--race` the options are the flow's. Fails, naming the argument, for one it does not know, a value it lacks or cannot read.
core::Outcome<RaceOptions> parseRaceOptions(std::span<const std::string_view> args);

// A developer's switch `name on|off` at `args[i]` (the window's and kamatatool's): true when `args[i]` is `name`; then `refused` says whether its value is missing or another word, and otherwise `value`
// is set and `i` left on the value.
bool readOnOff(std::span<const std::string_view> args, std::size_t& i, std::string_view name, bool& value, bool& refused);

// Which of the options the player's settings also hold (kamata.ini) the command line gave: those keep the command line's value over the ini's (host/apply_settings.h, the portable launch).
struct GivenOnCommandLine {
  bool threads = false, size = false, fullScreen = false, rate = false, vrr = false, adapter = false, sound = false, rumble = false, padLayout = false, extraChaseCamera = false, drawDistance = false, rayShadows = false, rayReflections = false, textureFiltering = false, textureCompression = false, lighting = false, antiAliasing = false, frameLatency = false, temporal = false;   // size: --size or --resize-at; temporal: --taa or --no-taa
};

// The options and what the command line gave of them.
struct CommandLine {
  RaceOptions options;
  GivenOnCommandLine given;
};
core::Outcome<CommandLine> parseCommandLine(std::span<const std::string_view> args);

// A first argument ending in `.chd` (in any case): Windows starts the exe with a dropped file's path as its one argument (the portable launch's first start). Returns it (UTF-8, as the arguments are)
// and takes it off `args`; empty and `args` unchanged otherwise.
std::string takeDroppedChd(std::vector<std::string_view>& args);

// The usage text, one line per option.
const char* raceUsage();

}  // namespace kamata::host
