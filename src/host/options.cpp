#include "host/options.h"

#include <cstdlib>

#include "host/ini_document.h"
#include "host/race_modes.h"
#include "host/rate_choice.h"

namespace kamata::host {

namespace {

bool parseCount(std::string_view text, std::uint64_t& value) {
  const std::string copy(text);
  char* end = nullptr;
  const unsigned long long v = std::strtoull(copy.c_str(), &end, 10);
  if (copy.empty() || end != copy.c_str() + copy.size() || copy[0] == '-') return false;
  value = v;
  return true;
}

// "WxH" as two positive numbers.
bool parseSize(std::string_view text, std::uint32_t& width, std::uint32_t& height) {
  const std::size_t x = text.find('x');
  std::uint64_t w = 0, h = 0;
  if (x == std::string_view::npos || !parseCount(text.substr(0, x), w) || !parseCount(text.substr(x + 1), h)) return false;
  if (w == 0 || h == 0 || w > 16384 || h > 16384) return false;
  width = static_cast<std::uint32_t>(w);
  height = static_cast<std::uint32_t>(h);
  return true;
}

// 16 hexadecimal digits, in either case, as the lower case a hash is written in.
bool lowerHash(std::string_view text, std::string& out) {
  if (text.size() != 16) return false;
  out.assign(text);
  for (char& c : out) {
    if (c >= 'A' && c <= 'F') c = static_cast<char>(c - 'A' + 'a');
    if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
  }
  return true;
}

// The slugs of the modes, for a refusal's message.
std::string modeSlugs() {
  std::string out;
  for (const RaceModeEntry& entry : raceModes()) out += (out.empty() ? "" : ", ") + std::string(entry.slug);
  return out;
}

// A switch and its opposite (`--sound` and `--no-sound`): the first one given sets `given`; the opposite after it is refused.
std::string setOnce(std::optional<bool>& given, bool wanted, std::string_view on, std::string_view off) {
  if (given && *given != wanted) return std::string(on) + " and " + std::string(off) + " were both given";
  given = wanted;
  return {};
}

// What one family of options made of the argument being read. `taken`: `args[i]` was one of them (and `i` is past its value); `problem` is not empty when it was refused.
struct OptionTaken {
  bool taken = false;
  std::string problem;
};

// K9's graphics switches (--ray-shadows, --no-ray-shadows, --ray-reflections, --no-ray-reflections, --anti-aliasing taa|dlaa|fsr). The opposite after a switch is refused as `setOnce` does.
OptionTaken takeGraphicsSwitch(std::span<const std::string_view> args, std::size_t& i, RaceOptions& o, GivenOnCommandLine& given) {
  const std::string_view a = args[i];
  const auto onOff = [&](std::string_view on, std::string_view off, bool& field, bool& wasGiven) -> OptionTaken {
    if (a != on && a != off) return {};
    const bool wanted = a == on;
    if (wasGiven && field != wanted) return {true, std::string(on) + " and " + std::string(off) + " were both given"};
    field = wanted;
    wasGiven = true;
    return {true, {}};
  };
  if (OptionTaken s = onOff("--ray-shadows", "--no-ray-shadows", o.rayShadows, given.rayShadows); s.taken) return s;
  if (OptionTaken s = onOff("--ray-reflections", "--no-ray-reflections", o.rayReflections, given.rayReflections); s.taken) return s;
  if (a == "--dev-anti-aliasing") {   // a developer's switch (K9 V5): see RaceOptions::devAntiAliasing
    o.devAntiAliasing = true;
    return {true, {}};
  }
  if (a == "--dev-stencil-ref") {   // a developer's switch (K10 draw steps): see RaceOptions::devStencilRef
    if (i + 1 >= args.size() || (args[i + 1] != "auto" && args[i + 1] != "off" && args[i + 1] != "on")) return {true, "the value of --dev-stencil-ref is auto, off or on"};
    o.devStencilRef = args[i + 1] == "auto" ? StencilRefChoice::Auto : args[i + 1] == "off" ? StencilRefChoice::Off : StencilRefChoice::On;
    ++i;
    return {true, {}};
  }
  if (a == "--gpu-validation" || a == "--debug-report") {   // the debug layer with its validation on the GPU timeline too (slow), and its messages listed at the end of the run instead of the first error ending it (K10 H1, scripts/debug_layer_flow.ps1)
    o.debug = true;
    (a == "--gpu-validation" ? o.gpuValidation : o.debugReport) = true;
    return {true, {}};
  }
  if (a == "--gpu-crash-report") {   // the breadcrumbs of a lost device's report (K10 H1: they cost about 5% of the GPU frame time, so they are asked for)
    o.gpuCrashReport = true;
    return {true, {}};
  }
  if (a != "--anti-aliasing") return {};
  const std::optional<render::AntiAliasing> aa = i + 1 < args.size() ? antiAliasingNamed(args[i + 1]) : std::nullopt;
  if (!aa) return {true, "the value of --anti-aliasing is taa, dlaa or fsr"};
  if (given.antiAliasing && o.antiAliasing != *aa) return {true, "--anti-aliasing was given two different values"};
  o.antiAliasing = *aa;
  given.antiAliasing = true;
  ++i;
  return {true, {}};
}

// What K9's graphics switches do not go with, once the whole line is read. Empty: none. A run nobody plays is drawn with the own TAA (the pins and the replay's hashes are of it; PLAN 7.1), and ray tracing
// enters it only by its own switches, so --anti-aliasing is refused there; a run with no device has nothing to trace.
std::string graphicsRefusal(const RaceOptions& o) {
  if (o.antiAliasing != render::AntiAliasing::Taa && !o.vendorAntiAliasingAllowed()) return "--anti-aliasing dlaa and fsr are for a run played by hand: --headless, --deterministic, --shot, --hidden, --fast-forward and --expect draw with the own TAA (a developer's --dev-anti-aliasing allows them in --deterministic, --shot, --hidden and --expect)";
  if ((o.rayShadows || o.rayReflections) && o.headless) return "--ray-shadows and --ray-reflections need a device, and --headless makes none";
  if (o.devStencilRef != StencilRefChoice::Auto && o.headless) return "--dev-stencil-ref needs a device, and --headless makes none";
  if (o.devStencilRef == StencilRefChoice::On && (o.debug || o.gpuValidation)) return "--dev-stencil-ref on does not go with --debug or --gpu-validation: on a device that refuses the shader the debug layer reports the refusal and ends the run at the first submit, before the fallback can take over";
  return {};
}

// What `--fast-forward` (an unpaced windowed run, nobody playing) does not go with: a pace of its own, a display's sync, a window-less run, a recording. Empty: none.
std::string fastForwardRefusal(const RaceOptions& o) {
  if (!o.fastForward) return {};
  if (o.headless) return "--fast-forward is an option of the windowed run, and --headless makes no window";
  if (!o.record.empty()) return "--fast-forward is not a race anyone plays, so it has nothing to --record";
  if (!o.rate.isDisplay() || o.vrr) return "--fast-forward paces nothing, so it takes neither --rate nor --vrr";
  return {};
}

// What `--dev-win-key` (a key of a race played in a window) does not go with. Empty: none.
std::string devWinRefusal(const RaceOptions& o) {
  if (o.devWinKey && (o.headless || o.deterministic || !o.replay.empty() || o.fastForward)) return "--dev-win-key is a key of a race played in a window: not with --headless, --deterministic, --fast-forward or a replay";
  return {};
}

// What the windowed run's options do not go with `--headless` (no window, no device, no frames). Empty: none.
std::string headlessRefusal(const RaceOptions& o) {
  if (!o.headless) return {};
  if (o.hidden) return "--hidden is an option of the windowed run, and --headless makes no window";
  if (!o.rate.isDisplay()) return "--rate is an option of the windowed run, and --headless makes no window";
  if (!o.frameLog.empty()) return "--frame-log is an option of the windowed run, and --headless makes no frames to log";
  if (o.resizeAt.has_value()) return "--resize-at is an option of the windowed run, and --headless makes no window";
  if (o.removeDeviceAt.has_value()) return "--remove-device-at is an option of the windowed run, and --headless makes no device";
  if (o.vrr) return "--vrr is an option of the windowed run, and --headless makes no window";
  if (o.frameLatency.setting != FrameLatencySetting::Auto) return "--frame-latency is an option of the windowed run, and --headless makes no swap chain";
  if (o.sceneParts) return "--scene-parts is an option of the windowed and the deterministic run, and --headless makes no frames";
  if (!o.adapter.empty() || o.debug) return "--adapter and --debug are options of the windowed run, and --headless makes no device";
  return {};
}

// The first refusal of the developer's options, the graphics switches and the options of the windowed run that do not go with --headless.
std::string developerRefusal(const RaceOptions& o) {
  for (const std::string& why : {fastForwardRefusal(o), devWinRefusal(o), graphicsRefusal(o), headlessRefusal(o)}) {
    if (!why.empty()) return why;
  }
  return {};
}

// The argument being read, and the ones after it. `i` is moved past a value that is taken.
struct Argument {
  std::span<const std::string_view> args;
  std::size_t i = 0;
  std::string_view a;
  bool hasValue = false;
  std::string_view value;
  void read() {
    a = args[i];
    hasValue = i + 1 < args.size();
    value = hasValue ? args[i + 1] : std::string_view();
  }
};

// What the command line has given so far, and the options it has made.
struct LineState {
  RaceOptions o;
  GivenOnCommandLine given;
  bool temporalGiven = false, race = false, sizeGiven = false;
  std::optional<bool> fullScreenGiven, vrrGiven, soundGiven, rumbleGiven, rearMirrorGiven;
};

OptionTaken accepted() { return {true, {}}; }
OptionTaken refused(std::string problem) { return {true, std::move(problem)}; }
OptionTaken missingValue(const Argument& arg) { return refused("the argument " + std::string(arg.a) + " needs a value"); }

// "BUTTON@TICK" added to a script of presses; false when it is not one.
bool parsePress(std::string_view value, std::vector<ScriptedPress>& script) {
  std::uint64_t n = 0;
  const std::size_t at = value.find('@');
  const auto button = at == std::string_view::npos ? std::nullopt : scriptedButtonOf(value.substr(0, at));
  if (!button || !parseCount(value.substr(at + 1), n)) return false;
  script.push_back({*button, n});
  return true;
}

// "T1,T2,..." added to a list of ticks; false when it is not one.
bool parseTickList(std::string_view value, std::vector<std::uint64_t>& list) {
  std::uint64_t n = 0;
  std::string_view rest = value;
  while (!rest.empty()) {
    const std::size_t comma = rest.find(',');
    if (!parseCount(rest.substr(0, comma), n)) return false;
    list.push_back(n);
    rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
  }
  return true;
}

// The race the run is of: --race, the mode, its direction, its time of day and its laps.
OptionTaken takeRaceChoiceOption(Argument& arg, LineState& s) {
  const std::string_view a = arg.a;
  const std::string_view value = arg.value;
  RaceOptions& o = s.o;
  std::uint64_t n = 0;
  if (a == "--race") {
    s.race = true;
  } else if (a == "--two-players") {
    if (o.mode && *o.mode != *raceModeIndexOf("two-players")) return refused("--two-players is --mode two-players, and another mode was given");
    o.mode = raceModeIndexOf("two-players");
  } else if (a == "--mode") {
    if (!arg.hasValue) return missingValue(arg);
    const std::optional<std::size_t> mode = raceModeIndexOf(value);
    if (!mode) return refused("the value of --mode is not a race mode: " + std::string(value) + " (" + modeSlugs() + ")");
    if (o.mode && *o.mode != *mode) return refused("two different race modes were given (--mode and --two-players)");
    o.mode = mode;
    ++arg.i;
  } else if (a == "--reverse") {
    o.reverse = true;
  } else if (a == "--time-of-day") {
    if (!arg.hasValue) return missingValue(arg);
    if (value == "day") o.timeOfDay = 0;
    else if (value == "evening") o.timeOfDay = 1;
    else if (value == "night") o.timeOfDay = 2;
    else return refused("the value of --time-of-day is not day, evening or night: " + std::string(value));
    ++arg.i;
  } else if (a == "--laps") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n) || n == 0 || n > 99) return refused("the value of --laps is not a lap count from 1 to 99: " + std::string(value));
    o.laps = static_cast<int>(n);
    ++arg.i;
  } else {
    return {};
  }
  return accepted();
}

// How the run goes: headless or deterministic, its disc, its hash, its ticks and threads, its presses, its shot and its pictures.
OptionTaken takeRunOption(Argument& arg, LineState& s) {
  const std::string_view a = arg.a;
  const std::string_view value = arg.value;
  RaceOptions& o = s.o;
  std::uint64_t n = 0;
  if (a == "--headless") {
    o.headless = true;
  } else if (a == "--disc") {
    if (!arg.hasValue) return missingValue(arg);
    o.disc = std::string(value);
    ++arg.i;
  } else if (a == "--expect") {
    if (!arg.hasValue) return missingValue(arg);
    if (!lowerHash(value, o.expect)) return refused("the value of --expect is not 16 hexadecimal digits: " + std::string(value));
    ++arg.i;
  } else if (a == "--ticks" || a == "--threads") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n) || (a == "--threads" && (n == 0 || n > 64))) return refused("the value of " + std::string(a) + " is not a count: " + std::string(value));
    if (a == "--ticks") {
      o.maxTicks = n;
    } else {
      o.threads = static_cast<unsigned>(n);
      s.given.threads = true;
    }
    ++arg.i;
  } else if (a == "--press-start-at") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n)) return refused("the value of --press-start-at is not a count: " + std::string(value));
    o.pressStartAt = n;
    ++arg.i;
  } else if (a == "--press") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parsePress(value, o.script)) return refused("--press wants BUTTON@TICK (start, confirm, back, escape, up, down, left, right or square, and a flow tick): " + std::string(value));
    ++arg.i;
  } else if (a == "--deterministic") {
    o.deterministic = true;
  } else if (a == "--shot") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n)) return refused("the value of --shot is not a tick: " + std::string(value));
    o.shot = n;
    ++arg.i;
  } else if (a == "--taa" || a == "--no-taa") {
    o.temporal = a == "--taa";
    s.temporalGiven = true;
  } else if (a == "--check-inputs") {
    o.checkInputs = true;
  } else if (a == "--out") {
    if (!arg.hasValue) return missingValue(arg);
    o.out = std::string(value);
    ++arg.i;
  } else if (a == "--pictures-per-tick") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n) || n < 1 || n > 4) return refused("the value of --pictures-per-tick is not 1 to 4: " + std::string(value));
    o.picturesPerTick = static_cast<std::uint32_t>(n);
    ++arg.i;
  } else {
    return {};
  }
  return accepted();
}

// The window and its display: its size, its mode, its latency, its sync, its rate, its adapter and the developer's switches of the windowed run.
OptionTaken takeWindowOption(Argument& arg, LineState& s) {
  const std::string_view a = arg.a;
  const std::string_view value = arg.value;
  RaceOptions& o = s.o;
  std::uint64_t n = 0;
  if (a == "--size") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseSize(value, o.width, o.height)) return refused("the value of --size is not WxH: " + std::string(value));
    s.sizeGiven = true;
    ++arg.i;
  } else if (a == "--resize-at") {
    if (arg.i + 2 >= arg.args.size()) return refused("the argument --resize-at needs a picture count and a size");
    ResizeAt at;
    if (!parseCount(value, at.afterPictures) || !parseSize(arg.args[arg.i + 2], at.width, at.height)) return refused("--resize-at wants a picture count and WxH: " + std::string(value) + " " + std::string(arg.args[arg.i + 2]));
    o.resizeAt = at;
    arg.i += 2;
  } else if (a == "--remove-device-at") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n)) return refused("the value of --remove-device-at is not a picture count: " + std::string(value));
    o.removeDeviceAt = n;
    ++arg.i;
  } else if (a == "--hidden") {
    o.hidden = true;
  } else if (a == "--fullscreen" || a == "--windowed") {
    if (const std::string both = setOnce(s.fullScreenGiven, a == "--fullscreen", "--fullscreen", "--windowed"); !both.empty()) return refused(both);
  } else if (a == "--latency") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n) || n > 8) return refused("the value of --latency is not 0 to 8 refresh periods: " + std::string(value));
    o.displayLatency = static_cast<std::uint32_t>(n);
    ++arg.i;
  } else if (a == "--frame-latency") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n) || n < 1 || n > 2) return refused("the value of --frame-latency is not 1 or 2 pictures: " + std::string(value));
    o.frameLatency = {n == 2 ? FrameLatencySetting::Two : FrameLatencySetting::One, FrameLatencySource::CommandLine};
    s.given.frameLatency = true;
    ++arg.i;
  } else if (a == "--scene-part-weight") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n) || n < 1 || n > 100000) return refused("the value of --scene-part-weight is not 1 to 100000: " + std::string(value));
    o.sceneMinWeight = static_cast<std::uint32_t>(n);
    ++arg.i;
  } else if (a == "--scene-parts") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n) || n > 8) return refused("the value of --scene-parts is not 0 to 8 command lists: " + std::string(value));
    o.sceneParts = static_cast<unsigned>(n);
    ++arg.i;
  } else if (a == "--vrr" || a == "--no-vrr") {
    if (const std::string both = setOnce(s.vrrGiven, a == "--vrr", "--vrr", "--no-vrr"); !both.empty()) return refused(both);
    o.vrr = a == "--vrr";
  } else if (a == "--debug" || a == "--fast-forward" || a == "--dev-win-key" || a == "--no-focus-watch") {
    (a == "--debug" ? o.debug : a == "--fast-forward" ? o.fastForward : a == "--dev-win-key" ? o.devWinKey : o.noFocusWatch) = true;
  } else if (a == "--frame-log" || a == "--adapter") {
    if (!arg.hasValue) return missingValue(arg);
    (a == "--frame-log" ? o.frameLog : o.adapter) = std::string(value);
    if (a == "--adapter") s.given.adapter = true;   // --adapter "" is the high-performance adapter, over the ini's
    ++arg.i;
  } else if (a == "--rate") {
    if (!arg.hasValue) return missingValue(arg);
    if (!readRate(value, o.rate)) return refused("the value of --rate is not " + std::string(kRateProblem) + ": " + std::string(value));
    s.given.rate = true;
    ++arg.i;
  } else {
    return {};
  }
  return accepted();
}

// What the player's settings also hold, on the command line: sound, rumble, the pad's layout, the rear mirror, the draw distance, and the recording.
OptionTaken takePlayerOption(Argument& arg, LineState& s) {
  const std::string_view a = arg.a;
  const std::string_view value = arg.value;
  RaceOptions& o = s.o;
  std::uint64_t n = 0;
  if (a == "--sound" || a == "--no-sound") {
    if (const std::string both = setOnce(s.soundGiven, a == "--sound", "--sound", "--no-sound"); !both.empty()) return refused(both);
    o.sound = a == "--sound";
  } else if (a == "--rumble" || a == "--no-rumble") {
    if (const std::string both = setOnce(s.rumbleGiven, a == "--rumble", "--rumble", "--no-rumble"); !both.empty()) return refused(both);
    o.rumble = a == "--rumble";
  } else if (a == "--pad-layout") {
    if (!arg.hasValue) return missingValue(arg);
    const auto layout = padLayoutNamed(value);
    if (!layout) return refused("the value of --pad-layout is game or analog: " + std::string(value));
    o.padLayout = *layout;
    s.given.padLayout = true;
    ++arg.i;
  } else if (a == "--rear-mirror" || a == "--no-rear-mirror") {
    if (const std::string both = setOnce(s.rearMirrorGiven, a == "--rear-mirror", "--rear-mirror", "--no-rear-mirror"); !both.empty()) return refused(both);
    o.view.rearMirror = a == "--rear-mirror";
  } else if (a == "--draw-distance") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n) || n > kMaxDrawDistance) return refused("the value of --draw-distance is not 0 to " + std::to_string(kMaxDrawDistance) + " sections: " + std::string(value));
    o.view.drawDistance = static_cast<unsigned>(n);
    s.given.drawDistance = true;
    ++arg.i;
  } else if (a == "--record") {
    if (!arg.hasValue) return missingValue(arg);
    o.record = std::string(value);
    ++arg.i;
  } else {
    return {};
  }
  return accepted();
}

// The game's menus: the flow's menus, the browser, the screens and shots of the menus and of the race they choose, the career and the jump.
OptionTaken takeMenusOption(Argument& arg, LineState& s) {
  const std::string_view a = arg.a;
  const std::string_view value = arg.value;
  RaceOptions& o = s.o;
  std::uint64_t n = 0;
  if (a == "--menus") {
    o.menus = true;
  } else if (a == "--browse") {
    o.browse = true;
  } else if (a == "--shots") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseTickList(value, o.shotList)) return refused("the value of --shots is not a list of tick numbers: " + std::string(value));
    ++arg.i;
  } else if (a == "--race-shots") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseTickList(value, o.raceShotList)) return refused("the value of --race-shots is not a list of tick numbers: " + std::string(value));
    ++arg.i;
  } else if (a == "--race-press") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parsePress(value, o.raceScript)) return refused("--race-press wants BUTTON@TICK (a race tick): " + std::string(value));
    ++arg.i;
  } else if (a == "--menus-states") {
    o.logStates = true;
  } else if (a == "--shot-times") {
    o.shotTimes = true;
  } else if (a == "--shot-async") {
    o.shotAsync = true;
  } else if (a == "--shot-race") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n)) return refused("the value of --shot-race is not a tick number: " + std::string(value));
    o.shotRace = n;
    ++arg.i;
  } else if (a == "--screen" || a == "--save") {
    if (!arg.hasValue) return missingValue(arg);
    (a == "--screen" ? o.menuScreen : o.save) = std::string(value);
    ++arg.i;
  } else if (a == "--jump") {
    if (!arg.hasValue) return missingValue(arg);
    o.jump = menuJumpNamed(value);
    if (!o.jump) return refused("the value of --jump is not a jump the menus have (" + menuJumpNames(", ") + "): " + std::string(value));
    ++arg.i;
  } else {
    return {};
  }
  return accepted();
}

// The first family of options that knows the argument takes it; the graphics switches are the last (an argument none of them knows is the replay's path, or unknown).
OptionTaken takeOption(Argument& arg, LineState& s) {
  if (OptionTaken t = takeRaceChoiceOption(arg, s); t.taken) return t;
  if (OptionTaken t = takeRunOption(arg, s); t.taken) return t;
  if (OptionTaken t = takeWindowOption(arg, s); t.taken) return t;
  if (OptionTaken t = takePlayerOption(arg, s); t.taken) return t;
  if (OptionTaken t = takeMenusOption(arg, s); t.taken) return t;
  return takeGraphicsSwitch(arg.args, arg.i, s.o, s.given);
}

// What the menus' options do not go with, once the whole line is read. Empty: none.
std::string menusOptionsRefusal(const RaceOptions& o, bool race) {
  if (race && (o.jump || o.browse || !o.menuScreen.empty() || !o.save.empty() || o.logStates)) return "--browse, --screen, --jump, --save and --menus-states are options of the game's menus (the flow, and --menus --shot): not of --race";
  if (o.jump && (!o.menus || !o.shot || o.shotList.empty() || o.shotRace || o.shotAsync || o.shotTimes || !o.menuScreen.empty())) return "--jump goes with --menus --shot T --shots T1,T2,... (the results' ticks, or the turntable's frames) and not with --screen, --shot-race, --shot-async or --shot-times";
  if (!o.menus && (o.shotRace || !o.shotList.empty() || o.shotTimes || o.shotAsync)) return "--shots, --shot-times, --shot-async and --shot-race are options of --menus --shot";
  if ((o.shotTimes || o.shotAsync) && o.shotList.empty()) return "--shot-times and --shot-async go with --shots";
  if (!o.shotList.empty() && (!o.shot || o.shotRace)) return "--shots T1,T2,... goes with --shot T (T is the last tick run) and not with --shot-race";
  if ((!o.raceShotList.empty() || !o.raceScript.empty()) && !o.shotRace) return "--race-shots and --race-press go with --menus --shot T --shot-race N (the race the menus chose, run through the player's race screen)";
  if (o.shotRace && !o.shot) return "--shot-race N needs --shot T (the menus' own tick budget: the race is the menus' choice)";
  if (o.menus && (race || o.headless || !o.replay.empty() || !o.expect.empty())) return "--menus is an option of the flow (the title's Start leads to the game's menus) and of --shot: not of --race, --headless, --expect or a replay";
  return {};
}

// What the flow (kamata without --race) and the menus' shot do not go with. The flow takes the game's menus as its own (`o.flow`, `o.menus`). Empty: none.
std::string flowRefusal(RaceOptions& o, bool race, bool menusShot) {
  if (menusShot && !o.shot) return "--menus --deterministic needs --shot T";
  if (menusShot && o.pressStartAt) return "--press-start-at is an option of the flow, and the menus' shot starts in the menus";
  if (!race) {   // the flow: windowed, and the race it ends in is the default one
    if (o.headless || (!menusShot && (o.shot || o.deterministic)) || !o.replay.empty() || !o.expect.empty()) {
      return "--headless, --deterministic, --shot, --expect and a replay are options of --race (--shot and --deterministic also of --menus); without it kamata starts at the logo in a window and runs the default race after the title";
    }
    if (!o.script.empty() && !o.hidden && !menusShot) return "--press is for a window that is never shown (--hidden): in a window someone plays, it would be ignored";
    if (o.hidden && !o.pressStartAt && o.script.empty()) return "a hidden flow has no one to press Start: give --press-start-at N or --press start@N";
    o.flow = !menusShot;
    if (o.flow) o.menus = true;   // the game's menus are the flow's (fast boot C): `--menus` is accepted and changes nothing there
  } else if (o.pressStartAt || !o.script.empty()) {
    return "--press-start-at and --press are options of the flow (kamata without --race)";
  }
  return {};
}

// What the choices of the race (mode, direction, time of day, laps) do not go with, and what the mode's own screen does not let the player choose. Empty: none.
std::string raceChoiceRefusal(const RaceOptions& o, bool race) {
  if ((o.mode || o.reverse || o.timeOfDay || o.laps) && (!race || !o.replay.empty())) return "--mode, --two-players, --reverse, --time-of-day and --laps are options of --race without a replay (a replay carries its own start; the flow's picker has a line for each)";
  if (o.mode || o.reverse || o.timeOfDay || o.laps) {   // what the mode's own screen does not let the player choose is refused, not ignored
    const RaceModeEntry& entry = raceModes()[o.mode.value_or(0)];
    if (o.reverse && !entry.reverseAllowed) return std::string("--reverse: the mode ") + std::string(entry.slug) + " has no reverse course";
    if (o.timeOfDay && !entry.timeOfDayAllowed) return std::string("--time-of-day: the mode ") + std::string(entry.slug) + " has its own course and time of day";
    if (o.laps && (*o.laps < entry.minLaps || *o.laps > entry.maxLaps)) return std::string("--laps: the mode ") + std::string(entry.slug) + " takes " + std::to_string(entry.minLaps) + (entry.minLaps == entry.maxLaps ? "" : " to " + std::to_string(entry.maxLaps)) + " laps";
  }
  return {};
}

// `--shot` is a deterministic run; what the deterministic run does not go with, and its own defaults (the game's screen size, the scene pass's own picture for a shot). Empty: none.
std::string deterministicRefusal(RaceOptions& o, const LineState& s) {
  if (o.shot) o.deterministic = true;
  if (!o.deterministic && (!o.out.empty() || o.picturesPerTick)) return "--out and --pictures-per-tick are options of the deterministic run (--deterministic or --shot)";
  if (o.checkInputs && !o.deterministic) return "--check-inputs is an option of the deterministic run (--deterministic or --shot)";
  if (!o.shot && !o.out.empty()) return "--out names the file of a --shot";
  if (o.shot && o.maxTicks != UINT64_MAX) return "--shot T runs ticks 0 to T: it does not take --ticks";
  if (o.deterministic) {
    if (o.headless) return "--deterministic draws on a device, and --headless makes none";
    if (o.hidden || !o.rate.isDisplay() || o.vrr || o.fastForward || !o.frameLog.empty() || o.resizeAt || o.removeDeviceAt) return "--hidden, --rate, --vrr, --fast-forward, --frame-log, --resize-at and --remove-device-at are options of the windowed run, and --deterministic makes no window";
    if (!s.sizeGiven) {
      o.width = 640;   // the game's own screen: what a Fukami frame is (K3 plan 3.8)
      o.height = 448;
    }
    if (o.shot && o.out.empty()) o.out = "shot.png";
    if (o.shot && !s.temporalGiven) o.temporal = false;   // a shot is the scene pass's own picture unless --taa asks for the resolve
  }
  return {};
}

// Full screen: a window someone looks at, at the display's size. Asked for, it refuses what has no such window (--headless, --deterministic, --hidden) and a size of its own. Empty: none.
std::string fullScreenRefusal(const RaceOptions& o, const LineState& s) {
  if (s.fullScreenGiven == true) {
    if (o.headless || o.deterministic || o.hidden || !o.expect.empty()) return "--fullscreen is an option of a run played by hand: not of --headless, --deterministic (or --shot), --hidden or --expect";
    if (s.sizeGiven || o.resizeAt) return "--fullscreen takes the display's size: it does not go with --size or --resize-at";
  }
  return {};
}

}  // namespace

core::Outcome<RaceOptions> parseRaceOptions(std::span<const std::string_view> args) {
  auto line = parseCommandLine(args);
  if (!line.ok()) return core::Outcome<RaceOptions>::failure(line.error);
  return core::Outcome<RaceOptions>::success(std::move(line.value.options));
}

core::Outcome<CommandLine> parseCommandLine(std::span<const std::string_view> args) {
  using Result = core::Outcome<CommandLine>;
  LineState s;
  RaceOptions& o = s.o;
  Argument arg{.args = args};
  for (arg.i = 0; arg.i < args.size(); ++arg.i) {
    arg.read();
    if (const OptionTaken taken = takeOption(arg, s); taken.taken) {
      if (!taken.problem.empty()) return Result::failure(taken.problem);
    } else if (!arg.a.empty() && arg.a.substr(0, 2) != "--" && o.replay.empty()) {
      o.replay = std::string(arg.a);
    } else {
      return Result::failure("unknown argument " + std::string(arg.a));
    }
  }
  if (const std::string why = menusOptionsRefusal(o, s.race); !why.empty()) return Result::failure(why);
  const bool menusShot = o.menus && (o.shot || o.deterministic);   // the menus alone on the deterministic run: the picture of the menus' tick T, whose pads are the --press script's
  if (const std::string why = flowRefusal(o, s.race, menusShot); !why.empty()) return Result::failure(why);
  if (const std::string why = raceChoiceRefusal(o, s.race); !why.empty()) return Result::failure(why);
  if (const std::string why = deterministicRefusal(o, s); !why.empty()) return Result::failure(why);
  if (!o.record.empty() && (o.headless || o.deterministic || !o.replay.empty())) return Result::failure("--record writes the pad samples of a race played in a window: it is not an option of --headless, --deterministic or a replay");
  if (const std::string why = developerRefusal(o); !why.empty()) return Result::failure(why);
  // Full screen: a window someone looks at, at the display's size. By default a run played by hand is full screen unless it was given a size (the size is then the window's).
  if (const std::string why = fullScreenRefusal(o, s); !why.empty()) return Result::failure(why);
  o.fullScreen = s.fullScreenGiven.value_or(o.playedByHand() && !s.sizeGiven && !o.resizeAt);
  s.given.size = s.sizeGiven || o.resizeAt.has_value();
  s.given.fullScreen = s.fullScreenGiven.has_value();
  s.given.vrr = s.vrrGiven.has_value();
  s.given.sound = s.soundGiven.has_value();
  s.given.rumble = s.rumbleGiven.has_value();
  return Result::success(CommandLine{std::move(o), s.given});
}

std::string takeDroppedChd(std::vector<std::string_view>& args) {
  if (args.empty()) return {};
  std::string first(args.front());
  if (!lowerAscii(first).ends_with(".chd")) return {};
  args.erase(args.begin());
  return first;
}

const char* raceUsage() {
  static const std::string text = std::string(
         "usage: kamata [--press-start-at N] [windowed options]: the game from its start (the logo, the title, the demo from its time-out and the title again, then the default race after a Start in a title; Enter or Space is Start), in a window\n"
         "       kamata --race [replay.krpl] [--headless] [--disc <CHD or folder>] [--expect <replay hash>] [--ticks N] [--threads N] [--size WxH]\n"
         "       kamata <disc.chd> [options]: the first start with the CHD dropped on kamata.exe (it is checked and unpacked once into the folder disc beside kamata.exe)\n"
         "  kamata keeps everything beside kamata.exe: kamata.ini (the player's settings, made with comments at the first start), career.kcar, last_race.krpl, kamata.log, disc\\\n"
         "  (%APPDATA%\\Kamata\\Kamata when that folder cannot be written); a run played by hand takes the display, sound, rumble and threads from kamata.ini where no switch is given\n"
         "  the disc is --disc, else KAMATA_DISC_FOLDER, else KAMATA_DISC_CHD, else (a windowed run) the disc kamata.ini names, else the unpacked disc beside kamata.exe, else a run played by hand asks\n"
         "  for the CHD once; without a replay the designed default race runs with idle pads\n"
         "  --mode <slug>, --reverse, --time-of-day day|evening|night, --laps N: the designed race is another mode (grand-prix, oval, duel, battle-royal, time-attack, free-run, trial-99, pac-man, two-players, two-players-cars), where its own screen allows each; --two-players is --mode two-players\n"
         "  the two-player race is a split screen: player 1 the arrows or WASD, Q and E the gears, a gamepad; player 2 I J K L, U and O the gears, P Start, or a second gamepad\n"
         "  --headless runs the race and builds its frames with no window or device; --expect makes the exit code say whether the replay hash is equal\n"
         "  windowed run (no --headless): [--fullscreen|--windowed] [--hidden] [--rate N|uncapped] [--vrr] [--fast-forward] [--latency N] [--frame-latency N] [--scene-parts N] [--resize-at N WxH] [--remove-device-at N] [--frame-log file.csv] [--adapter name] [--debug] [--gpu-validation] [--debug-report] [--gpu-crash-report]\n"
         "  a run played by hand covers the display (borderless full screen) unless --windowed, --size or --resize-at is given; Alt+Enter or F11 switches between full screen and a window while it runs\n"
         "  a window played by hand that has had the input focus and lost it suspends the run (nothing steps, no sound) until it is focused again; --no-focus-watch turns that off, and a run with --frame-log or --ticks never suspends\n"
         "  --hidden makes the window and never shows it; --rate N paces pictures on the program's own clock at N a second (60 to 1000) instead of the display's refresh (0: the display's); --rate uncapped draws as fast as the machine goes, tearing allowed (the game stays at 60 ticks a second)\n"
         "  --sound, --rumble, --no-vrr, --rate 0 (the display's): undo what kamata.ini says for a run played by hand (the command line always wins over it)\n"
         "  --no-sound: the windowed run opens no audio device (the sound is still made and hashed: every run prints its audio hash, and the replay hash does not depend on it)\n"
         "  --no-rumble: the race's vibration switch is off and the controller is never told to vibrate; --record file.krpl writes the pad samples of a race played by hand as a replay\n"
         "  --pad-layout game|analog: a gamepad as the game's DualShock (Cross and Square the pedals, L2 and R2 look back; the default) or with analog pedals on R2 and L2 and the look back on Circle (wins over kamata.ini)\n"
         "  --rear-mirror, --no-rear-mirror: (developer, parked: docs/status/k8/rear-mirror.md) the one-player race's rear-view mirror in the view from the car, or none (the default)\n"
         "  --draw-distance N (0 to 16): the course blocks of N sections on each side of yours are drawn too, 0 is the game's; it is what the picture shows and changes nothing of the race or its hashes (win over kamata.ini)\n"
         "  --ray-shadows, --ray-reflections (and --no-ray-shadows, --no-ray-reflections): ray tracing on or off (K9; off by default; win over kamata.ini [graphics]). A run nobody plays (--deterministic, --shot, --hidden, --expect) ignores kamata.ini and has them off unless a switch says so\n"
         "  --anti-aliasing taa|dlaa|fsr: the anti-aliasing of a run played by hand (kamata.ini anti_aliasing; wins over it); a run nobody plays always uses taa\n"
         "  deterministic run (a device, no window):--deterministic [--pictures-per-tick N] [--check-inputs] [--taa|--no-taa] [--adapter name] [--debug], and --shot T [--out file.png] (implies it): draws the whole race on a counter clock\n"
         "  into an offscreen 640x448 target (--size changes it) and writes the last picture of tick T\n"
         "  the flow's title Start leads to the game's menus (behind their \"Now Loading\" entry, loaded in the background from the entry's first tick), as far as they are ported (an unported screen says so and the main menu returns); --menus is accepted there and changes nothing; --browse adds the screen browser (F1 and F2 the screen before and after,\n"
         "  F3 hold, F4 one tick, F5 enter again, an overlay line with the group, screen, state and the counts), --screen <name> starts in that screen, --jump ") + menuJumpNames("|") + std::string(" draws a menus' picture with no race (with --menus --shot T --shots ...: the Grand Prix points page, the Duel winner (and against the fifth opponent), a lost Duel's page, the Eat It and 99 Trial trophies, NEXT the Cross of --press; the status report's turntable, car 0 or engine 0, at the --shots car or engine frames), --save <file> shows the career in a Kamata career file (kamatatool save-presets makes three); --menus --shot T [--out file.png]\n"
         "  [--size WxH] [--press BUTTON@TICK]... draws the menus alone: their tick T (0 is the first), pads from the --press script, one tick at a time on the deterministic run\n"
         "  --menus-states: a line whenever the machine's screen or state changes;\n"
         "  --shots T1,T2,... (with --menus --shot T): the pictures of those menus ticks of one run, each to <--out stem>-<tick>.png\n"
         "  --shot-times (with --shots): the milliseconds each picture's drawing took are printed; --shot-async: the 3D scenes' cars are built in the background as in the window (a picture shows the 2D alone until they are ready) and do not hold the picture\n"
         "  --shot-race N (with --menus --shot T): the menus run up to T ticks until they choose a race, which is then loaded and run on the deterministic run, and its tick N is the picture\n"
         "  --resize-at N WxH makes the window WxH after N pictures (the resize's check)\n"
         "  --latency N sets the refresh periods the compositor holds a picture (default 2, measured): only the frame log's predicted display time follows it\n"
         "  --frame-latency N (1 or 2; wins over kamata.ini's frame_latency; default auto: 2 under Wine or Proton, 1 on Windows) is how many pictures the CPU may be ahead of the display: 2 lets the next picture's CPU work overlap this one's GPU work, at up to one picture more of input latency\n"
         "  --fast-forward (a developer's option, not for play) runs a tick a picture as fast as the machine goes, no display sync and no sound, to reproduce long flows in a fraction of the time; not with --rate, --vrr (kamata.ini's are not applied) or --record\n"
         "  --scene-parts N (K10 deck pacing) records a picture's scene pass in at most N command lists, each submitted as soon as it is recorded, so the GPU starts while the CPU records the rest; a picture with few draws takes fewer, 0 or 1 is today's one list; the picture is the same (default 3)\n"
         "  --vrr presents with tearing allowed on the program's own clock for a variable-refresh panel (the rate, else the compositor's period, is the top of its range)\n"
         "  --dev-win-key (a developer's option, not for play, off unless given): F9 in a race ends it at once as a win in first place (Grand Prix, Duel, Battle Royal, Time Attack), and the results, records, points, unlocks and ending go as for a real win;\n"
         "  the race is not recorded; refused in Free Run, the 99 trial, the two-player race and Pac-Man; with a window only (docs/status/k8/v8-dev-win.md)\n"
         "  exit codes: 0 ran (and equal when expected), 1 a different hash or a refusal by the simulation, 2 an error (usage, disc, replay, load)\n");
  return text.c_str();
}

}  // namespace kamata::host
