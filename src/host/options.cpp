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

// "T:N" as two counts (a tick and a number of pictures).
bool parseHoldPlan(std::string_view text, HoldPlan& plan) {
  const std::size_t colon = text.find(':');
  return colon != std::string_view::npos && parseCount(text.substr(0, colon), plan.tick) && parseCount(text.substr(colon + 1), plan.pictures);
}

// "T:N" or "T:N:PAGE" as counts (a tick, the pictures the menu is up for after its page turns, and the pages turned on).
bool parseMenuPlan(std::string_view text, MenuPlan& plan) {
  const std::size_t first = text.find(':');
  if (first == std::string_view::npos) return false;
  const std::size_t second = text.find(':', first + 1);
  std::uint64_t pictures = 0, page = 0;
  if (!parseCount(text.substr(0, first), plan.tick)) return false;
  if (!parseCount(text.substr(first + 1, second == std::string_view::npos ? std::string_view::npos : second - first - 1), pictures) || pictures == 0) return false;
  if (second != std::string_view::npos && (!parseCount(text.substr(second + 1), page) || page > 8)) return false;
  plan.pictures = pictures;
  plan.page = static_cast<std::uint32_t>(page);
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

// K9's graphics switches (--ray-shadows, --no-ray-shadows, --ray-reflections, --no-ray-reflections, --rt-lighting, --no-rt-lighting, --anti-aliasing taa|dlaa|fsr). The opposite after a switch is refused as `setOnce` does.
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
  if (a == "--rt-lighting" || a == "--no-rt-lighting") {   // RT piece S: the ray-traced look
    bool traced = o.lighting == render::Lighting::Rt;
    const OptionTaken s = onOff("--rt-lighting", "--no-rt-lighting", traced, given.lighting);
    if (s.problem.empty()) o.lighting = traced ? render::Lighting::Rt : render::Lighting::Game;
    return s;
  }
  if (a == "--dev-anti-aliasing") {   // a developer's switch (K9 V5): see RaceOptions::devAntiAliasing
    o.devAntiAliasing = true;
    return {true, {}};
  }
  if (a == "--rt-debug") {   // RT M4: the material-class view as the shot's picture
    if (i + 1 >= args.size() || args[i + 1] != "materials") return {true, "the value of --rt-debug is materials"};
    o.rtDebugMaterials = true;
    o.rayShadows = true;   // (the view traces the ray-traced world, which only a ray-tracing switch builds)
    given.rayShadows = true;
    ++i;
    return {true, {}};
  }
  if (bool refused = false, on = false; readOnOff(args, i, "--texture-filtering", on, refused)) {   // the world's textures at 16x anisotropic filtering: on or off, once
    if (refused) return {true, "the value of --texture-filtering is on or off"};
    if (given.textureFiltering && o.textureFiltering != on) return {true, "--texture-filtering was given two different values"};
    o.textureFiltering = on;
    given.textureFiltering = true;
    return {true, {}};
  }
  if (bool refused = false, on = false; readOnOff(args, i, "--texture-compression", on, refused)) {   // the scene's textures as BC7 with an exact alpha: on or off, once
    if (refused) return {true, "the value of --texture-compression is on or off"};
    if (given.textureCompression && o.textureCompression != on) return {true, "--texture-compression was given two different values"};
    o.textureCompression = on;
    given.textureCompression = true;
    return {true, {}};
  }
  if (bool refused = false, on = false; readOnOff(args, i, "--dev-car-split", on, refused)) {   // a developer's switch (K13 round 9): see RaceOptions::devCarSplit
    if (!refused) o.devCarSplit = on;
    return {true, refused ? "the value of --dev-car-split is on or off" : std::string{}};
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
  if ((o.rayShadows || o.rayReflections || o.lighting == render::Lighting::Rt) && o.headless) return "--ray-shadows, --ray-reflections and --rt-lighting need a device, and --headless makes none";
  if (o.textureFiltering && o.headless) return "--texture-filtering needs a device, and --headless makes none";
  if (o.textureCompression && o.headless) return "--texture-compression needs a device, and --headless makes none";
  if (o.rtDebugMaterials && (!o.shot || o.menus)) return "--rt-debug materials is an option of a race's --shot (the picture is the view's)";
  if (o.devCarSplit.has_value() && o.headless) return "--dev-car-split needs a device, and --headless makes none";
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

// The two checks of the windowed run that act once, through the run's per-picture call, are not given together. Empty: they are not.
std::string perPictureRefusal(const RaceOptions& o) {
  if (o.liveRateAt && o.removeDeviceAt) return "--live-rate and --remove-device-at are checks of the windowed run that are not given together";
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
  if (o.settingsHold.has_value()) return "--settings-hold is an option of the windowed run, and --headless makes no pictures to hold";
  if (o.settingsMenuAt.has_value()) return "--settings-menu-at is an option of the windowed and the deterministic run, and --headless makes no pictures to draw the menu on";
  if (o.liveRateAt.has_value()) return "--live-rate is an option of the windowed run, and --headless makes no pictures to pace";
  if (o.vrr) return "--vrr is an option of the windowed run, and --headless makes no window";
  if (o.frameLatency.setting != FrameLatencySetting::Auto) return "--frame-latency is an option of the windowed run, and --headless makes no swap chain";
  if (o.sceneParts) return "--scene-parts is an option of the windowed and the deterministic run, and --headless makes no frames";
  if (!o.adapter.empty() || o.debug) return "--adapter and --debug are options of the windowed run, and --headless makes no device";
  return {};
}

// The first refusal of the developer's options, the graphics switches and the options of the windowed run that do not go with --headless.
std::string developerRefusal(const RaceOptions& o) {
  for (const std::string& why : {fastForwardRefusal(o), devWinRefusal(o), graphicsRefusal(o), perPictureRefusal(o), headlessRefusal(o)}) {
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
  std::optional<bool> fullScreenGiven, vrrGiven, soundGiven, rumbleGiven, rearMirrorGiven, extraChaseGiven;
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

// "A-B" as two ticks, A not after B; false when it is not one.
bool parseTickRange(std::string_view value, ShotRange& range) {
  const std::size_t dash = value.find('-');
  std::uint64_t first = 0, last = 0;
  if (dash == std::string_view::npos || !parseCount(value.substr(0, dash), first) || !parseCount(value.substr(dash + 1), last) || first > last) return false;
  range = {first, last};
  return true;
}

// Whether every press of a script is the race's view button (the one press the `--race` run takes).
bool onlyViewPresses(const std::vector<ScriptedPress>& script) {
  for (const ScriptedPress& press : script)
    if (press.button != ScriptedButton::View) return false;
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
    if (!parsePress(value, o.script)) return refused("--press wants BUTTON@TICK (start, confirm, back, escape, up, down, left, right, square or circle, and a flow tick; escape is the cancel only: the music player is left with circle, though a "
                                                        "played window's Escape sends both): " + std::string(value));
    if (o.script.back().button == ScriptedButton::View) return refused("--press view is the race's button, which the flow's screens ignore: it is --race-press view@T of --race");
    ++arg.i;
  } else if (a == "--deterministic") {
    o.deterministic = true;
  } else if (a == "--shot") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseCount(value, n)) return refused("the value of --shot is not a tick: " + std::string(value));
    o.shot = n;
    ++arg.i;
  } else if (a == "--shot-range") {
    if (!arg.hasValue) return missingValue(arg);
    ShotRange range;
    if (!parseTickRange(value, range)) return refused("the value of --shot-range is not A-B (two ticks, A not after B): " + std::string(value));
    o.shotRange = range;
    ++arg.i;
  } else if (a == "--sound-out") {
    if (!arg.hasValue) return missingValue(arg);
    o.soundOut = std::string(value);
    ++arg.i;
  } else if (a == "--autodrive") {
    o.autodrive = true;
  } else if (a == "--taa" || a == "--no-taa") {
    o.temporal = a == "--taa";
    s.temporalGiven = true;
    s.given.temporal = true;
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
  } else if (a == "--live-rate") {
    if (!arg.hasValue) return missingValue(arg);
    const std::size_t colon = value.find(':');
    LiveRateAt at;
    if (colon == std::string_view::npos || !parseCount(value.substr(0, colon), at.pictures) || !readRate(value.substr(colon + 1), at.rate)) {
      return refused("--live-rate wants PICTURES:RATE (a picture count, then " + std::string(kRateProblem) + "): " + std::string(value));
    }
    o.liveRateAt = at;
    ++arg.i;
  } else if (a == "--settings-hold") {
    if (!arg.hasValue) return missingValue(arg);
    HoldPlan plan;
    if (!parseHoldPlan(value, plan)) return refused("--settings-hold wants TICK:PICTURES (two counts: the tick the hold starts at, and how many pictures it lasts): " + std::string(value));
    o.settingsHold = plan;
    ++arg.i;
  } else if (a == "--settings-menu-at") {
    if (!arg.hasValue) return missingValue(arg);
    MenuPlan plan;
    if (!parseMenuPlan(value, plan)) return refused("--settings-menu-at wants TICK:PICTURES or TICK:PICTURES:PAGE (counts: the tick the menu opens at, at least one picture it is up for, and up to 8 pages turned on): " + std::string(value));
    o.settingsMenuAt = plan;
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
  } else if (a == "--extra-chase-camera" || a == "--no-extra-chase-camera") {
    if (const std::string both = setOnce(s.extraChaseGiven, a == "--extra-chase-camera", "--extra-chase-camera", "--no-extra-chase-camera"); !both.empty()) return refused(both);
    o.extraChaseCamera = a == "--extra-chase-camera";
    s.given.extraChaseCamera = true;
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
  } else if (a == "--record-flow" || a == "--play-flow") {
    if (!arg.hasValue) return missingValue(arg);
    (a == "--record-flow" ? o.recordFlow : o.playFlow) = std::string(value);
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
  } else if (a == "--flow-shots") {
    if (!arg.hasValue) return missingValue(arg);
    if (!parseTickList(value, o.flowShots)) return refused("the value of --flow-shots is not a list of tick numbers: " + std::string(value));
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
  if (!race && (o.shotRange || !o.soundOut.empty() || o.autodrive)) return "--shot-range, --sound-out and --autodrive are options of --race";
  if (race && (o.jump || o.browse || !o.menuScreen.empty() || !o.save.empty() || o.logStates)) return "--browse, --screen, --jump, --save and --menus-states are options of the game's menus (the flow, and --menus --shot): not of --race";
  if (o.jump && (!o.menus || !o.shot || o.shotList.empty() || o.shotRace || o.shotAsync || o.shotTimes || !o.menuScreen.empty())) return "--jump goes with --menus --shot T --shots T1,T2,... (the results' ticks, or the turntable's frames) and not with --screen, --shot-race, --shot-async or --shot-times";
  if (!o.menus && (o.shotRace || !o.shotList.empty() || o.shotTimes || o.shotAsync)) return "--shots, --shot-times, --shot-async and --shot-race are options of --menus --shot";
  if ((o.shotTimes || o.shotAsync) && o.shotList.empty()) return "--shot-times and --shot-async go with --shots";
  if (!o.shotList.empty() && (!o.shot || o.shotRace)) return "--shots T1,T2,... goes with --shot T (T is the last tick run) and not with --shot-race";
  if ((!o.raceShotList.empty() || (!o.raceScript.empty() && !(race && onlyViewPresses(o.raceScript)))) && !o.shotRace) return "--race-shots and --race-press go with --menus --shot T --shot-race N (the race the menus chose, run through the player's race screen); of --race, --race-press takes view@T only (the race's view button)";
  if (o.shotRace && !o.shot) return "--shot-race N needs --shot T (the menus' own tick budget: the race is the menus' choice)";
  if (o.menus && (race || o.headless || !o.replay.empty() || !o.expect.empty())) return "--menus is an option of the flow (the title's Start leads to the game's menus) and of --shot: not of --race, --headless, --expect or a replay";
  return {};
}

// What `--record-flow` (a flow played by hand writes its controls) and `--play-flow` (a hidden flow plays them again) do not go with: whatever feeds the flow controls or changes its ticks by another way than the recording
// keeps (the scripted presses and Start, the screen browser, the developer's holds and win key, a race the pads do not reproduce), and a run of the other kind. Empty: none.
std::string flowTrackRefusal(const RaceOptions& o, bool menusShot) {
  if (o.recordFlow.empty() && o.playFlow.empty()) return {};
  if (menusShot) return "--record-flow and --play-flow are options of the flow, and the menus' shot starts in the menus";
  if (!o.recordFlow.empty() && !o.playFlow.empty()) return "--record-flow records a run played by hand and --play-flow plays a recording in a hidden run: not both";
  if (!o.recordFlow.empty()) {
    if (o.fastForward) return "--record-flow records a flow someone plays (or, with --hidden, a --press script: the tests' way): not with --fast-forward";
    if (o.pressStartAt || o.browse) return "--record-flow records the flow's controls: not with --press-start-at or --browse, whose Start it would not keep";
    if (o.settingsHold || o.settingsMenuAt || o.devWinKey || !o.padsReproduceRace()) return "--record-flow cannot be reproduced with --settings-hold, --settings-menu-at, --dev-win-key, --debug-camera-cycle or --autodrive";
    return {};
  }
  if (!o.hidden) return "--play-flow is an option of a hidden flow (--hidden): the pictures of its ticks are --flow-shots";
  if (o.settingsHold || o.settingsMenuAt || o.devWinKey || !o.padsReproduceRace()) return "--play-flow cannot be reproduced with --settings-hold, --settings-menu-at, --dev-win-key, --debug-camera-cycle or --autodrive";
  if (!o.script.empty() || o.pressStartAt) return "--play-flow gives the flow its controls: not with --press or --press-start-at";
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
    if (o.hidden && !o.pressStartAt && o.script.empty() && o.playFlow.empty()) return "a hidden flow has no one to press Start: give --press-start-at N, --press start@N or --play-flow file";
    if (const std::string why = flowTrackRefusal(o, menusShot); !why.empty()) return why;
    if (!o.flowShots.empty() && (menusShot || !o.hidden)) return "--flow-shots is an option of a hidden flow (--hidden): the pictures of its ticks, as the window draws them";
    if (!o.flowShots.empty() && o.out.empty()) o.out = "shot.png";   // (the stem of the pictures)
    o.flow = !menusShot;
    if (o.flow) o.menus = true;   // the game's menus are the flow's (fast boot C): `--menus` is accepted and changes nothing there
  } else if (!o.recordFlow.empty() || !o.playFlow.empty()) {
    return "--record-flow and --play-flow are options of the flow (kamata without --race)";
  } else if (!o.flowShots.empty()) {
    return "--flow-shots is an option of a hidden flow (kamata without --race, with --hidden)";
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
  if (o.shot && o.shotRange) return "--shot T and --shot-range A-B are two ways to ask for pictures: give one";
  const bool pictures = o.shot || o.shotRange;   // the run that writes pictures
  if (pictures) o.deterministic = true;
  const bool flowPictures = !o.flowShots.empty();   // a hidden flow's pictures (--flow-shots) are named by --out too
  if (!o.deterministic && ((!o.out.empty() && !flowPictures) || o.picturesPerTick)) return "--out and --pictures-per-tick are options of the deterministic run (--deterministic, --shot or --shot-range); --out also of --flow-shots";
  if (o.checkInputs && !o.deterministic) return "--check-inputs is an option of the deterministic run (--deterministic, --shot or --shot-range)";
  if (!o.soundOut.empty() && !o.deterministic) return "--sound-out is an option of the deterministic run (--deterministic, --shot or --shot-range)";
  if (!pictures && !flowPictures && !o.out.empty()) return "--out names the file of a --shot (the stem of the pictures of a --shot-range or of --flow-shots)";
  if (o.shot && o.maxTicks != UINT64_MAX) return "--shot T runs ticks 0 to T: it does not take --ticks";
  if (o.shotRange && o.maxTicks != UINT64_MAX) return "--shot-range A-B runs ticks 0 to B: it does not take --ticks";
  if ((o.autodrive || !o.viewPressTicks.empty()) && !o.deterministic && !o.headless) return "--autodrive and --race-press view@T are options of the deterministic run (--deterministic, --shot or --shot-range) and of --headless: not of a run played in a window";
  if (o.deterministic) {
    if (o.headless) return "--deterministic draws on a device, and --headless makes none";
    if (o.hidden || !o.rate.isDisplay() || o.vrr || o.fastForward || !o.frameLog.empty() || o.resizeAt || o.removeDeviceAt || o.settingsHold || o.liveRateAt) return "--hidden, --rate, --vrr, --fast-forward, --frame-log, --resize-at, --remove-device-at, --settings-hold and --live-rate are options of the windowed run, and --deterministic makes no window";
    if (!s.sizeGiven) {
      o.width = 640;   // the game's own screen: what a Fukami frame is (K3 plan 3.8)
      o.height = 448;
    }
    if (pictures && o.out.empty()) o.out = "shot.png";   // (the stem of a range is "shot")
    if (pictures && !s.temporalGiven) o.temporal = false;   // a shot is the scene pass's own picture unless --taa asks for the resolve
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
  if (s.race) {   // --race-press on --race is the race's view button (menusOptionsRefusal let nothing else through)
    for (const ScriptedPress& press : o.raceScript) o.viewPressTicks.push_back(press.tick);
    o.raceScript.clear();
  }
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
#ifdef __APPLE__
         "       kamata <disc.chd> [options]: the first start with that CHD (it is checked and unpacked once into the folder disc of the player's files)\n"
         "  kamata.app keeps everything in ~/Library/Application Support/Kamata: kamata.ini (the player's settings, made with comments at the first start), career.kcar, last_race.krpl, kamata.log,\n"
         "  disc/ (a kamata built and run outside an .app keeps them beside itself when that folder can be written); a run played by hand takes the display, sound, rumble and threads from kamata.ini\n"
         "  where no switch is given\n"
         "  the disc is --disc, else KAMATA_DISC_FOLDER, else KAMATA_DISC_CHD, else (a windowed run) the disc kamata.ini names, else the unpacked disc in that folder, else a run played by hand asks\n"
#else
         "       kamata <disc.chd> [options]: the first start with the CHD dropped on kamata.exe (it is checked and unpacked once into the folder disc beside kamata.exe)\n"
         "  kamata keeps everything beside kamata.exe: kamata.ini (the player's settings, made with comments at the first start), career.kcar, last_race.krpl, kamata.log, disc\\\n"
         "  (%APPDATA%\\Kamata\\Kamata when that folder cannot be written); a run played by hand takes the display, sound, rumble and threads from kamata.ini where no switch is given\n"
         "  the disc is --disc, else KAMATA_DISC_FOLDER, else KAMATA_DISC_CHD, else (a windowed run) the disc kamata.ini names, else the unpacked disc beside kamata.exe, else a run played by hand asks\n"
#endif
         "  for the CHD once; without a replay the designed default race runs with idle pads\n"
         "  --mode <slug>, --reverse, --time-of-day day|evening|night, --laps N: the designed race is another mode (grand-prix, oval, duel, battle-royal, time-attack, free-run, trial-99, pac-man, two-players, two-players-cars), where its own screen allows each; --two-players is --mode two-players\n"
         "  the two-player race is a split screen: player 1 the arrows or WASD, Q and E the gears, a gamepad; player 2 I J K L, U and O the gears, P Start, or a second gamepad\n"
         "  --headless runs the race and builds its frames with no window or device; --expect makes the exit code say whether the replay hash is equal\n"
         "  windowed run (no --headless): [--fullscreen|--windowed] [--hidden] [--rate N|uncapped] [--vrr] [--fast-forward] [--latency N] [--frame-latency N] [--scene-parts N] [--resize-at N WxH] [--remove-device-at N] [--settings-hold TICK:PICTURES] [--settings-menu-at TICK:PICTURES[:PAGE]] [--frame-log file.csv] [--adapter name] [--debug] [--gpu-validation] [--debug-report] [--gpu-crash-report]\n"
         "  the settings menu: Select on a gamepad or F1 opens it anywhere in a run played by hand (with --browse F1 stays the browser's), the game held behind it; it opens by itself at the first start. --settings-menu-at TICK:PICTURES[:PAGE] (a developer's option, windowed and deterministic runs) opens it at that tick for that many pictures, PAGE pages on, as Select and Back would; with --shot at the next tick it is the shot's picture; no replay or audio hash changes\n"
         "  a run played by hand covers the display (borderless full screen) unless --windowed, --size or --resize-at is given; Alt+Enter or F11 switches between full screen and a window while it runs\n"
         "  a window played by hand that has had the input focus and lost it suspends the run (nothing steps, no sound) until it is focused again; --no-focus-watch turns that off, and a run with --frame-log or --ticks never suspends\n"
         "  --hidden makes the window and never shows it; --rate N paces pictures on the program's own clock at N a second (60 to 1000) instead of the display's refresh (0: the display's); --rate uncapped draws as fast as the machine goes, tearing allowed (the game stays at 60 ticks a second)\n"
         "  --sound, --rumble, --no-vrr, --rate 0 (the display's): undo what kamata.ini says for a run played by hand (the command line always wins over it)\n"
         "  --no-sound: the windowed run opens no audio device (the sound is still made and hashed: every run prints its audio hash, and the replay hash does not depend on it)\n"
         "  --no-rumble: the race's vibration switch is off and the controller is never told to vibrate; --record file.krpl writes the pad samples of a race played by hand as a replay\n"
         "  --pad-layout game|analog: a gamepad as the game's DualShock (Cross and Square the pedals, L2 and R2 look back; the default) or with analog pedals on R2 and L2 and the look back on Circle (wins over kamata.ini)\n"
         "  --extra-chase-camera, --no-extra-chase-camera (win over kamata.ini's extra_chase_camera): the race's view button goes from the view from the car to the chase camera, then to a chase camera farther back, then back; the race's recording keeps it (a version 5 file)\n"
         "  --rear-mirror, --no-rear-mirror: (developer, parked: docs/status/k8/rear-mirror.md) the one-player race's rear-view mirror in the view from the car, or none (the default)\n"
         "  --draw-distance N (0 to 16): the course blocks of N sections on each side of yours are drawn too, 0 is the game's; it is what the picture shows and changes nothing of the race or its hashes (win over kamata.ini)\n"
         "  --ray-shadows, --ray-reflections (and --no-ray-shadows, --no-ray-reflections): ray tracing on or off (K9; off by default; win over kamata.ini [graphics]). A run nobody plays (--deterministic, --shot, --hidden, --expect) ignores kamata.ini and has them off unless a switch says so\n"
         "  --texture-filtering on|off: the world's textures (course, sky, cars) read with 16x anisotropic filtering over full mip chains, or as the game's own filtering (kamata.ini [graphics] texture_filtering, on by default; wins over it). A run nobody plays (--deterministic, --shot, --hidden, --expect) ignores kamata.ini and has it off unless the switch says on\n"
         "  --texture-compression on|off: the scene's textures (course, sky, cars) held on the GPU as BC7 with an exact alpha, about half the memory, encoded on the GPU at every load (kamata.ini [graphics] texture_compression, on by default). A run nobody plays has it off unless the switch says on\n"
         "  --rt-lighting (and --no-rt-lighting): the ray-traced lighting look on or off (RT; game's own by default; needs ray queries, else the game's is used; it turns --ray-shadows on; wins over kamata.ini [graphics] lighting; a run nobody plays has it off unless the switch is given)\n"
         "  --rt-debug materials (a developer's switch of a race's --shot, RT M4): the shot's picture is the ray tracer's material-class view, one colour per class, with its legend and the unclassified textures on stdout; it turns --ray-shadows on\n"
         "  --anti-aliasing taa|dlaa|fsr: the anti-aliasing of a run played by hand (kamata.ini anti_aliasing; wins over it); a run nobody plays always uses taa\n"
         "  deterministic run (a device, no window):--deterministic [--pictures-per-tick N] [--check-inputs] [--taa|--no-taa] [--adapter name] [--debug], and --shot T [--out file.png] (implies it): draws the whole race on a counter clock\n"
         "  into an offscreen 640x448 target (--size changes it) and writes the last picture of tick T\n"
         "  recording options of the deterministic run, for footage (ours, developer only, --race only; a run that does not use them is what it was):\n"
         "  --autodrive: the game's own autopilot drives the player's car with full throttle (the oracle's autodrive); only in the deterministic run (--deterministic, --shot, --shot-range) and --headless, not in a window; refused with --record, which could not reproduce it\n"
         "  --race-press view@T (repeatable; the same two runs as --autodrive): the race's view button pressed at race tick T, refused past the run's last tick and in the two-player race, in the designed race's idle pads and over a replay's pads; one press toggles the race camera 0 <-> 1 (the chase camera); T counts from the race's first tick, the race-start flyover's 720 ticks included, and a press during the flyover (the game's mode 0) does nothing (a warning): press after it (about tick 800)\n"
         "  --shot-range A-B (implies --deterministic; not with --shot or --ticks): the last picture of every tick A to B, both included, to <--out stem>-<tick in 6 digits>.png (--out defaults to shot.png: the stem is shot), the run stopping after B; a tick with no camera is written black and said once\n"
         "  --sound-out file.wav (needs the deterministic run): the race's mixed sound of every tick the run ran, 16-bit stereo at 48 kHz; the sample count and the file are printed\n"
         "  the flow's title Start leads to the game's menus (behind their \"Now Loading\" entry, loaded in the background from the entry's first tick), as far as they are ported (an unported screen says so and the main menu returns); --menus is accepted there and changes nothing; --browse adds the screen browser (F1 and F2 the screen before and after,\n"
         "  F3 hold, F4 one tick, F5 enter again, an overlay line with the group, screen, state and the counts), --screen <name> starts in that screen, --jump ") + menuJumpNames("|") + std::string(" draws a menus' picture with no race (with --menus --shot T --shots ...: the Grand Prix points page, the Duel winner (and against the fifth opponent), a lost Duel's page, the Eat It and 99 Trial trophies, NEXT the Cross of --press; the status report's turntable, car 0 or engine 0, at the --shots car or engine frames), --save <file> shows the career in a Kamata career file (kamatatool save-presets makes three); --menus --shot T [--out file.png]\n"
         "  [--size WxH] [--press BUTTON@TICK]... draws the menus alone: their tick T (0 is the first), pads from the --press script, one tick at a time on the deterministic run\n"
         "  --menus-states: a line whenever the machine's screen or state changes;\n"
         "  --shots T1,T2,... (with --menus --shot T): the pictures of those menus ticks of one run, each to <--out stem>-<tick>.png\n"
         "  --flow-shots T1,T2,... (a hidden flow: --hidden, --press): the window's picture after each of those flow ticks, read before it is shown, each to <--out stem>-<tick>.png (--rate 60 for one picture a tick)\n"
         "  --record-flow file.kflw (a flow played by hand): writes the flow's controls of every tick, the career it started from (the file holds the player's career bytes) and the changes of mode, every two minutes and when the run ends; the run waits for late loads as a hidden run does (a hitch, never a held tick), so that a replay has the same ticks. A change of the extra chase camera in the settings menu, or a race given up for want of memory, makes the file say it cannot be reproduced\n"
         "  --play-flow file.kflw (a hidden flow): plays a recording in place of --press, on the recorded career (a scratch copy: kamata.ini's career file is ignored and never touched) and extra chase camera, and ends at the last recorded tick, or at the last --flow-shots tick if that is sooner; fails, saying where, if the flow's modes or random state drift from the recording's\n"
         "  --shot-times (with --shots): the milliseconds each picture's drawing took are printed; --shot-async: the 3D scenes' cars are built in the background as in the window (a picture shows the 2D alone until they are ready) and do not hold the picture\n"
         "  --shot-race N (with --menus --shot T): the menus run up to T ticks until they choose a race, which is then loaded and run on the deterministic run, and its tick N is the picture\n"
         "  --resize-at N WxH makes the window WxH after N pictures (the resize's check)\n"
         "  --latency N sets the refresh periods the compositor holds a picture (default 2, measured): only the predicted display time follows it (the frame log's, and the pacing's alpha for rates that are not a whole number of pictures to a tick); it never holds a picture back\n"
         "  --frame-latency N (1 or 2; wins over kamata.ini's frame_latency; default auto: 2 under Wine or Proton and on the Mac, 1 on Windows) is how many pictures the CPU may be ahead of the display: 2 lets the next picture's CPU work overlap this one's GPU work, at up to one picture more of input latency\n"
         "  --fast-forward (a developer's option, not for play) runs a tick a picture as fast as the machine goes, no display sync and no sound, to reproduce long flows in a fraction of the time; not with --rate, --vrr (kamata.ini's are not applied) or --record\n"
         "  --settings-hold TICK:PICTURES (a developer's option, not for play, windowed run only) holds the run as the settings menu will, at that tick (the flow's, as --press counts them; with --race the race's own) for that many pictures: nothing steps, the sound and the controller's rumble stop, the last picture is drawn again; no replay or audio hash changes\n"
         "  --live-rate PICTURES:RATE (a developer's option, not for play, windowed run only) changes the rate once, after that many pictures, as the settings menu will (the display's own is 0; the pacing is chosen again and the presenter re-armed, the 60 ticks a second unchanged)\n"
         "  --scene-parts N (K10 deck pacing) records a picture's scene pass in at most N command lists, each submitted as soon as it is recorded, so the GPU starts while the CPU records the rest; a picture with few draws takes fewer, 0 or 1 is today's one list; the picture is the same (default 3; 1 on the Mac, where every list costs the scene's targets a store and a load)\n"
         "  --vrr is for a variable-refresh panel: pictures as fast as the machine draws them, presented with tearing allowed, capped at 97 % of the panel's top rate (an explicit --rate N is the top of its range instead)\n"
         "  --dev-win-key (a developer's option, not for play, off unless given): F9 in a race ends it at once as a win in first place (Grand Prix, Duel, Battle Royal, Time Attack), and the results, records, points, unlocks and ending go as for a real win;\n"
         "  the race is not recorded; refused in Free Run, the 99 trial, the two-player race and Pac-Man; with a window only (docs/status/k8/v8-dev-win.md)\n"
         "  exit codes: 0 ran (and equal when expected), 1 a different hash or a refusal by the simulation, 2 an error (usage, disc, replay, load)\n");
  return text.c_str();
}

bool readOnOff(std::span<const std::string_view> args, std::size_t& i, std::string_view name, bool& value, bool& refused) {
  if (args[i] != name) return false;
  refused = i + 1 >= args.size() || (args[i + 1] != "on" && args[i + 1] != "off");
  if (!refused) value = args[++i] == "on";
  return true;
}

}  // namespace kamata::host
