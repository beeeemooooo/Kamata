// Phase 0 of the wheel plan (RRV-arcade/FFB-IMPLEMENTATION-PLAN.md): does SDL3 see the wheel, what does it
// report, does it expose haptics, and which effect direction turns the steering column?
//
// It is deliberately small and standalone. It opens every joystick SDL lists, prints the device and its
// haptic features, and then, when asked, plays a weak constant force along X, then Y, then Z, and a 20 Hz
// sine. Every effect is destroyed and stopped on the way out, including on the failure paths, so a run that
// is ended with Ctrl+C leaves the wheel at rest.
//
// Usage:
//   ffb_probe                  enumerate, then ask before each test
//   ffb_probe --test           enumerate and run the axis tests without asking
//   ffb_probe --test --sine    also run the 20 Hz sine test
//   ffb_probe --percent 15     the test strength (1..50; 20 by default)
//   ffb_probe --seconds 3      how long each direction runs (1..10; 2 by default)
//   ffb_probe --hold 5         hold a steady constant at --percent for 5 s (torque measurement)
//   ffb_probe --device NAME    only test the device whose name contains NAME (case-insensitive)
//   ffb_probe --no-prompt      same as --test
//
// The output is meant to be pasted into RRV-arcade/FFB-PROBE.md.

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct Options {
  bool test = false;
  bool sine = false;
  bool direction = false;
  bool prompt = true;
  int percent = 20;
  int seconds = 2;
  int hold = 0;    // seconds of a steady constant at --percent (torque measurement)
  int steerAxis = 0;
  int watch = 0;   // seconds of axis watching (pedal identification)
  std::string device;
};

std::string lower(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

std::string featuresText(Uint32 features) {
  struct Named {
    Uint32 bit;
    const char* name;
  };
  static const Named kNames[] = {
      {SDL_HAPTIC_CONSTANT, "constant"}, {SDL_HAPTIC_SINE, "sine"},         {SDL_HAPTIC_SQUARE, "square"},
      {SDL_HAPTIC_TRIANGLE, "triangle"}, {SDL_HAPTIC_SAWTOOTHUP, "saw-up"}, {SDL_HAPTIC_SAWTOOTHDOWN, "saw-down"},
      {SDL_HAPTIC_RAMP, "ramp"},         {SDL_HAPTIC_SPRING, "spring"},     {SDL_HAPTIC_DAMPER, "damper"},
      {SDL_HAPTIC_INERTIA, "inertia"},   {SDL_HAPTIC_FRICTION, "friction"}, {SDL_HAPTIC_LEFTRIGHT, "leftright"},
      {SDL_HAPTIC_CUSTOM, "custom"},     {SDL_HAPTIC_GAIN, "gain"},         {SDL_HAPTIC_AUTOCENTER, "autocenter"},
      {SDL_HAPTIC_PAUSE, "pause"},       {SDL_HAPTIC_STATUS, "status"},
  };
  std::string out;
  for (const Named& named : kNames) {
    if ((features & named.bit) == 0) continue;
    if (!out.empty()) out += ", ";
    out += named.name;
  }
  return out.empty() ? "none" : out;
}

const char* typeText(SDL_JoystickType type) {
  switch (type) {
    case SDL_JOYSTICK_TYPE_UNKNOWN: return "unknown";
    case SDL_JOYSTICK_TYPE_GAMEPAD: return "gamepad";
    case SDL_JOYSTICK_TYPE_WHEEL: return "wheel";
    case SDL_JOYSTICK_TYPE_ARCADE_STICK: return "arcade stick";
    case SDL_JOYSTICK_TYPE_FLIGHT_STICK: return "flight stick";
    case SDL_JOYSTICK_TYPE_DANCE_PAD: return "dance pad";
    case SDL_JOYSTICK_TYPE_GUITAR: return "guitar";
    case SDL_JOYSTICK_TYPE_DRUM_KIT: return "drum kit";
    case SDL_JOYSTICK_TYPE_ARCADE_PAD: return "arcade pad";
    case SDL_JOYSTICK_TYPE_THROTTLE: return "throttle";
    default: return "other";
  }
}

// One joystick as it was found and what opening it gave. The joystick stays open for the tests; the
// haptic, if any, is opened from it and closed with it.
struct Device {
  SDL_JoystickID id = 0;
  std::string name;
  std::string hint;   // "wheel", "pedals" or empty, from the name
  SDL_Joystick* joystick = nullptr;
  SDL_Haptic* haptic = nullptr;
  Uint32 features = 0;
  int axes = 0;
  int buttons = 0;
  int hats = 0;
};

// A name that looks like a steering wheel base or a pedal box. Used only to choose the device to test and to
// put a line in the report; the game itself also lets the player name the device.
std::string classify(const std::string& name) {
  const std::string text = lower(name);
  static const char* kWheelWords[] = {"wheel", "moza", "fanatec", "thrustmaster", "simucube", "simagic", "cammus", "asetek", "vrs", "direct drive", "logitech g"};
  static const char* kPedalWords[] = {"pedal", "sr-p", "srp", "load cell", "csl", "clubSport", "csv", "v3"};
  for (const char* word : kWheelWords)
    if (text.find(lower(word)) != std::string::npos) return "wheel";
  for (const char* word : kPedalWords)
    if (text.find(lower(word)) != std::string::npos) return "pedals";
  return {};
}

bool ask(const std::string& question) {
  std::printf("%s [y/N] ", question.c_str());
  std::fflush(stdout);
  std::string line;
  if (!std::getline(std::cin, line)) return false;
  return !line.empty() && (line[0] == 'y' || line[0] == 'Y');
}

SDL_HapticDirection directionOf(int axis) {
  SDL_HapticDirection direction{};
  direction.type = SDL_HAPTIC_CARTESIAN;
  direction.dir[0] = direction.dir[1] = direction.dir[2] = 0;
  if (axis >= 0 && axis < 3) direction.dir[axis] = 1;
  return direction;
}

// Plays one constant effect at `level` (Sint16) along `axis` for `seconds`, then stops and destroys it. False
// when SDL refused the effect.
bool runConstant(SDL_Haptic* haptic, int axis, Sint16 level, int seconds) {
  SDL_HapticEffect effect{};
  effect.type = SDL_HAPTIC_CONSTANT;
  effect.constant.direction = directionOf(axis);
  effect.constant.length = SDL_HAPTIC_INFINITY;
  effect.constant.level = level;
  const SDL_HapticEffectID id = SDL_CreateHapticEffect(haptic, &effect);
  if (id < 0) {
    std::printf("    constant along %c: refused (%s)\n", "XYZ"[axis], SDL_GetError());
    return false;
  }
  if (!SDL_RunHapticEffect(haptic, id, 1)) {
    std::printf("    constant along %c: would not run (%s)\n", "XYZ"[axis], SDL_GetError());
    SDL_DestroyHapticEffect(haptic, id);
    return false;
  }
  SDL_Delay(static_cast<Uint32>(seconds) * 1000u);
  SDL_StopHapticEffect(haptic, id);
  SDL_DestroyHapticEffect(haptic, id);
  return true;
}

// A 20 Hz sine, the periodic path the road texture and the engine will use.
bool runSine(SDL_Haptic* haptic, int axis, Sint16 magnitude, int seconds, int hertz) {
  SDL_HapticEffect effect{};
  effect.type = SDL_HAPTIC_SINE;
  effect.periodic.direction = directionOf(axis);
  effect.periodic.length = SDL_HAPTIC_INFINITY;
  effect.periodic.period = static_cast<Uint16>(1000 / hertz);
  effect.periodic.magnitude = magnitude;
  const SDL_HapticEffectID id = SDL_CreateHapticEffect(haptic, &effect);
  if (id < 0) {
    std::printf("    sine %d Hz along %c: refused (%s)\n", hertz, "XYZ"[axis], SDL_GetError());
    return false;
  }
  if (!SDL_RunHapticEffect(haptic, id, 1)) {
    std::printf("    sine %d Hz along %c: would not run (%s)\n", hertz, "XYZ"[axis], SDL_GetError());
    SDL_DestroyHapticEffect(haptic, id);
    return false;
  }
  SDL_Delay(static_cast<Uint32>(seconds) * 1000u);
  SDL_StopHapticEffect(haptic, id);
  SDL_DestroyHapticEffect(haptic, id);
  return true;
}

// What the steering axis did while one constant effect ran: the value before, the furthest either way, and
// the value after. A direct-drive wheel that is free to turn moves enough at 10% for the sign to show.
struct AxisMove {
  Sint16 before = 0;
  Sint16 lowest = 0;
  Sint16 highest = 0;
  Sint16 after = 0;
};

Sint16 readAxis(SDL_Joystick* joystick, int axis) {
  SDL_PumpEvents();   // the joystick's state is updated by the event pump, not by the force
  return SDL_GetJoystickAxis(joystick, axis);
}

// Runs one constant effect for `seconds`, reading `axis` of `joystick` on the way. `direction` says which
// encoding to use: a Cartesian axis, or SDL's steering-axis encoding.
AxisMove runConstantAndWatch(SDL_Haptic* haptic, SDL_Joystick* joystick, int axis, SDL_HapticDirection direction, Sint16 level, int seconds) {
  AxisMove move;
  move.before = readAxis(joystick, axis);
  move.lowest = move.highest = move.before;
  SDL_HapticEffect effect{};
  effect.type = SDL_HAPTIC_CONSTANT;
  effect.constant.direction = direction;
  effect.constant.length = SDL_HAPTIC_INFINITY;
  effect.constant.level = level;
  const SDL_HapticEffectID id = SDL_CreateHapticEffect(haptic, &effect);
  if (id < 0) {
    std::printf("    refused (%s)\n", SDL_GetError());
    move.after = move.before;
    return move;
  }
  if (!SDL_RunHapticEffect(haptic, id, 1)) {
    std::printf("    would not run (%s)\n", SDL_GetError());
    SDL_DestroyHapticEffect(haptic, id);
    move.after = move.before;
    return move;
  }
  const int steps = std::max(1, seconds * 50);
  for (int step = 0; step < steps; ++step) {
    SDL_Delay(20);
    const Sint16 now = readAxis(joystick, axis);
    move.lowest = std::min(move.lowest, now);
    move.highest = std::max(move.highest, now);
  }
  SDL_StopHapticEffect(haptic, id);
  SDL_DestroyHapticEffect(haptic, id);
  SDL_Delay(250);
  move.after = readAxis(joystick, axis);
  return move;
}

Options parseOptions(int argc, char** argv) {
  Options options;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--test" || arg == "--no-prompt") {
      options.test = true;
      options.prompt = false;
    } else if (arg == "--sine") {
      options.sine = true;
    } else if (arg == "--direction") {
      options.direction = true;
      options.test = true;
      options.prompt = false;
    } else if (arg == "--steer-axis" && i + 1 < argc) {
      options.steerAxis = std::clamp(std::atoi(argv[++i]), 0, 31);
    } else if (arg == "--watch" && i + 1 < argc) {
      options.watch = std::clamp(std::atoi(argv[++i]), 1, 60);
    } else if (arg == "--hold" && i + 1 < argc) {
      options.hold = std::clamp(std::atoi(argv[++i]), 1, 60);
    } else if (arg == "--percent" && i + 1 < argc) {
      options.percent = std::clamp(std::atoi(argv[++i]), 1, 100);
    } else if (arg == "--seconds" && i + 1 < argc) {
      options.seconds = std::clamp(std::atoi(argv[++i]), 1, 10);
    } else if (arg == "--device" && i + 1 < argc) {
      options.device = argv[++i];
    } else if (arg == "--help" || arg == "-h") {
      std::printf(
          "ffb_probe [--test] [--sine] [--percent N] [--seconds N] [--device NAME]\n"
          "  --test      run the axis tests without asking (same as --no-prompt)\n"
          "  --sine      also run a 20 Hz sine test\n"
          "  --direction read the steering axis while torque is applied and report which way it moves\n"
          "  --steer-axis N  the joystick axis that is the steering column (0 by default)\n"
          "  --watch N   print the axes that move for N seconds (press each pedal in turn)\n"
          "  --hold N    hold a steady constant at --percent for N seconds (measure the torque: 25, 50, 100 %%)\n"
          "  --percent N test strength, 1..100 (default 20; 100 is the full base, be ready to let go)\n"
          "  --seconds N seconds each test runs, 1..10 (default 2)\n"
          "  --device N  only test a device whose name contains N\n");
      std::exit(0);
    } else {
      std::fprintf(stderr, "ffb_probe: unknown argument '%s' (--help)\n", argv[i]);
      std::exit(2);
    }
  }
  return options;
}

// Every joystick SDL lists, opened, with its axes and what haptics it gives from the joystick. The handles stay open
// for the tests; `closeDevices` closes them.
std::vector<Device> listDevices() {
  std::vector<Device> devices;
  int joystickCount = 0;
  SDL_JoystickID* ids = SDL_GetJoysticks(&joystickCount);
  std::printf("\nJoysticks SDL lists: %d\n", joystickCount);
  for (int i = 0; ids != nullptr && i < joystickCount; ++i) {
    const SDL_JoystickID id = ids[i];
    Device device;
    device.id = id;
    const char* name = SDL_GetJoystickNameForID(id);
    device.name = name != nullptr ? name : "(no name)";
    device.hint = classify(device.name);
    device.joystick = SDL_OpenJoystick(id);
    std::printf("\n[%d] id=%u  %s%s\n", i, static_cast<unsigned>(id), device.name.c_str(), device.hint.empty() ? "" : ("  (" + device.hint + ")").c_str());
    std::printf("    type: %s, gamepad: %s, vendor %04x product %04x\n", typeText(SDL_GetJoystickTypeForID(id)), SDL_IsGamepad(id) ? "yes" : "no",
                static_cast<unsigned>(SDL_GetJoystickVendorForID(id)), static_cast<unsigned>(SDL_GetJoystickProductForID(id)));
    if (device.joystick == nullptr) {
      std::printf("    open: failed (%s)\n", SDL_GetError());
      devices.push_back(device);
      continue;
    }
    device.axes = SDL_GetNumJoystickAxes(device.joystick);
    device.buttons = SDL_GetNumJoystickButtons(device.joystick);
    device.hats = SDL_GetNumJoystickHats(device.joystick);
    std::printf("    axes: %d, buttons: %d, hats: %d\n", device.axes, device.buttons, device.hats);
    // The axes' resting values tell the probe (and the player) which one is the steering column and which are
    // pedals: a wheel rests near the middle of its range, a pedal at one end.
    for (int axis = 0; axis < device.axes; ++axis) {
      const Sint16 value = SDL_GetJoystickAxis(device.joystick, axis);
      std::printf("      axis %d: %6d  (%+.1f%%)\n", axis, value, 100.0 * value / 32767.0);
    }
    device.haptic = SDL_OpenHapticFromJoystick(device.joystick);
    if (device.haptic == nullptr) {
      std::printf("    haptic from joystick: none (%s)\n", SDL_GetError());
    } else {
      device.features = SDL_GetHapticFeatures(device.haptic);
      std::printf("    haptic: %s\n", SDL_GetHapticName(device.haptic));
      std::printf("    features: 0x%08x (%s)\n", static_cast<unsigned>(device.features), featuresText(device.features).c_str());
      std::printf("    axes: %d\n", SDL_GetNumHapticAxes(device.haptic));
    }
    devices.push_back(device);
  }
  if (ids != nullptr) SDL_free(ids);
  return devices;
}

// A haptic device the joystick path did not give: list SDL's own haptics, and match one by name if the wheel is
// there but SDL would not open it from the joystick.
void listStandaloneHaptics(std::vector<Device>& devices) {
  if (std::any_of(devices.begin(), devices.end(), [](const Device& d) { return d.haptic != nullptr; })) return;
  int hapticCount = 0;
  SDL_HapticID* hapticIds = SDL_GetHaptics(&hapticCount);
  std::printf("\nHaptic devices SDL lists by itself: %d\n", hapticCount);
  for (int i = 0; hapticIds != nullptr && i < hapticCount; ++i) {
    const char* name = SDL_GetHapticNameForID(hapticIds[i]);
    std::printf("  [%d] id=%u  %s\n", i, static_cast<unsigned>(hapticIds[i]), name != nullptr ? name : "(no name)");
    SDL_Haptic* haptic = SDL_OpenHaptic(hapticIds[i]);
    if (haptic == nullptr) {
      std::printf("      open: failed (%s)\n", SDL_GetError());
      continue;
    }
    Device device;
    device.name = name != nullptr ? name : "(no name)";
    device.hint = classify(device.name);
    device.haptic = haptic;
    device.features = SDL_GetHapticFeatures(haptic);
    std::printf("      features: 0x%08x (%s), axes: %d\n", static_cast<unsigned>(device.features), featuresText(device.features).c_str(), SDL_GetNumHapticAxes(haptic));
    devices.push_back(device);
  }
  if (hapticIds != nullptr) SDL_free(hapticIds);
}

void closeDevices(std::vector<Device>& devices) {
  for (Device& device : devices) {
    if (device.haptic != nullptr) {
      SDL_StopHapticEffects(device.haptic);
      SDL_CloseHaptic(device.haptic);
    }
    if (device.joystick != nullptr) SDL_CloseJoystick(device.joystick);
  }
}

// The pedals' axes with no documentation: print the axes that move while the player presses each pedal in turn.
// False when watching was all the player asked for.
bool watchAxes(std::vector<Device>& devices, const Options& options) {
  if (options.watch <= 0) return true;
  std::vector<std::vector<Sint16>> last(devices.size()), low(devices.size()), high(devices.size());
  std::vector<std::vector<bool>> down(devices.size());
  for (std::size_t i = 0; i < devices.size(); ++i) {
    const int axes = devices[i].joystick != nullptr ? SDL_GetNumJoystickAxes(devices[i].joystick) : 0;
    last[i].assign(axes, 0);
    low[i].assign(axes, 32767);
    high[i].assign(axes, -32768);
    down[i].assign(devices[i].joystick != nullptr ? SDL_GetNumJoystickButtons(devices[i].joystick) : 0, false);
    for (int axis = 0; axis < axes; ++axis) last[i][axis] = SDL_GetJoystickAxis(devices[i].joystick, axis);
  }
  std::printf("\nWatching the axes and buttons for %d s: press and release each pedal and button in turn.\n", options.watch);
  for (int step = 0; step < options.watch * 10; ++step) {
    SDL_PumpEvents();
    for (std::size_t i = 0; i < devices.size(); ++i) {
      if (devices[i].joystick == nullptr) continue;
      for (std::size_t axis = 0; axis < last[i].size(); ++axis) {
        const Sint16 value = SDL_GetJoystickAxis(devices[i].joystick, static_cast<int>(axis));
        low[i][axis] = std::min(low[i][axis], value);
        high[i][axis] = std::max(high[i][axis], value);
        if (std::abs(static_cast<int>(value) - static_cast<int>(last[i][axis])) > 800) {
          std::printf("  %s: axis %zu = %6d (%+.1f%%)\n", devices[i].name.c_str(), axis, value, 100.0 * value / 32767.0);
          last[i][axis] = value;
        }
      }
      for (std::size_t button = 0; button < down[i].size(); ++button) {
        const bool held = SDL_GetJoystickButton(devices[i].joystick, static_cast<int>(button));
        if (held != down[i][button]) {
          down[i][button] = held;
          std::printf("  %s: button %zu %s\n", devices[i].name.c_str(), button, held ? "down" : "up");
        }
      }
    }
    SDL_Delay(100);
  }
  std::printf("Axes' range while watching:\n");
  for (std::size_t i = 0; i < devices.size(); ++i)
    for (std::size_t axis = 0; axis < low[i].size(); ++axis)
      std::printf("  %s: axis %zu  %6d .. %6d  (%d)\n", devices[i].name.c_str(), axis, low[i][axis], high[i][axis], static_cast<int>(high[i][axis]) - static_cast<int>(low[i][axis]));
  std::printf("Put the ends in wheel_min/wheel_max (or throttle_min/throttle_max, brake_min/brake_max), and a button's number in wheel_buttons.\n");
  return options.test || options.direction || options.sine;
}

// The device to test: the one named on the command line, else a wheel-like one, else the first with haptics.
Device* chooseDevice(std::vector<Device>& devices, const Options& options) {
  for (Device& device : devices)
    if (!options.device.empty() && lower(device.name).find(lower(options.device)) != std::string::npos && device.haptic != nullptr) return &device;
  for (Device& device : devices)
    if (device.haptic != nullptr && device.hint == "wheel") return &device;
  for (Device& device : devices)
    if (device.haptic != nullptr) return &device;
  return nullptr;
}

// The automatic direction test: the steering axis is read while a known torque runs, so the sign of the effect's
// mapping is measured rather than guessed. Both SDL encodings are tried, because a wheel driver may take only one.
void directionTest(Device& device, const Options& options, Sint16 level) {
  if (device.joystick == nullptr || device.axes <= options.steerAxis) {
    std::printf("ffb_probe: the device has no joystick axis %d to read; the direction test is skipped.\n", options.steerAxis);
    return;
  }
  std::printf("\nDirection test on joystick axis %d (leave the wheel free to turn, do not hold it):\n", options.steerAxis);
  const SDL_HapticDirection cartesian = directionOf(0);
  SDL_HapticDirection steering{};
  steering.type = static_cast<SDL_HapticDirectionType>(SDL_HAPTIC_STEERING_AXIS);
  for (const auto& encoding : {std::pair<const char*, SDL_HapticDirection>{"cartesian +X", cartesian}, {"steering-axis", steering}}) {
    for (const int sign : {1, -1}) {
      std::printf("  %s, level %+d (%d%%):\n", encoding.first, sign * level, options.percent);
      const AxisMove move = runConstantAndWatch(device.haptic, device.joystick, options.steerAxis, encoding.second, static_cast<Sint16>(sign * level), options.seconds);
      std::printf("    axis %d: before %6d, low %6d, high %6d, after %6d (after-before %+d)\n", options.steerAxis, move.before, move.lowest, move.highest, move.after,
                  static_cast<int>(move.after) - static_cast<int>(move.before));
    }
  }
  std::printf("  Read the pair that moved: if a positive level raises the axis, a positive torque turns it the same way as the axis' positive reading.\n");
}

// The constant and sine tests, and the summary of what the device supports.
void interactionTest(Device& device, const Options& options, Sint16 level) {
  const bool constant = (device.features & SDL_HAPTIC_CONSTANT) != 0;
  bool turned[3] = {false, false, false};
  if (!constant) {
    std::printf("ffb_probe: the device does not support a constant effect; the axis test is skipped.\n");
  } else {
    for (int axis = 0; axis < 3; ++axis) {
      if (options.prompt && !ask("play a constant force along " + std::string(1, "XYZ"[axis]) + " for " + std::to_string(options.seconds) + " s?")) continue;
      std::printf("  constant along %c at %d%%...\n", "XYZ"[axis], options.percent);
      if (!runConstant(device.haptic, axis, level, options.seconds)) continue;
      if (options.prompt) turned[axis] = ask("    did the wheel turn?");
      SDL_Delay(300);
    }
  }
  if (options.sine || (!options.prompt && (device.features & SDL_HAPTIC_SINE) != 0)) {
    for (int axis = 0; axis < 3; ++axis) {
      if (constant && options.prompt && !turned[axis]) continue;   // ask only about the axis that turned
      if (options.prompt && !ask("play a 20 Hz sine along " + std::string(1, "XYZ"[axis]) + "?")) continue;
      std::printf("  sine 20 Hz along %c...\n", "XYZ"[axis]);
      runSine(device.haptic, axis, static_cast<Sint16>(level / 2), options.seconds, 20);
      SDL_Delay(300);
    }
  }
  std::printf("\nResult: %s\n", options.prompt ? "record the answers in RRV-arcade/FFB-PROBE.md" : "the probe ran; run it without --test to answer the direction questions");
  std::printf("  constant %s, sine %s, spring %s, damper %s, friction %s, ramp %s\n", (device.features & SDL_HAPTIC_CONSTANT) ? "yes" : "no",
              (device.features & SDL_HAPTIC_SINE) ? "yes" : "no", (device.features & SDL_HAPTIC_SPRING) ? "yes" : "no",
              (device.features & SDL_HAPTIC_DAMPER) ? "yes" : "no", (device.features & SDL_HAPTIC_FRICTION) ? "yes" : "no",
              (device.features & SDL_HAPTIC_RAMP) ? "yes" : "no");
}

}  // namespace

int main(int argc, char** argv) {
  const Options options = parseOptions(argc, argv);
  if (!SDL_Init(SDL_INIT_JOYSTICK | SDL_INIT_HAPTIC)) {
    std::fprintf(stderr, "ffb_probe: SDL could not start its joystick and haptic systems: %s\n", SDL_GetError());
    return 1;
  }
  std::atexit(SDL_Quit);

  const int version = SDL_GetVersion();
  std::printf("ffb_probe: SDL %d.%d.%d\n", SDL_VERSIONNUM_MAJOR(version), SDL_VERSIONNUM_MINOR(version), SDL_VERSIONNUM_MICRO(version));
  std::printf("ffb_probe: hint SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS=%s\n", SDL_GetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS) ? "set" : "unset");

  std::vector<Device> devices = listDevices();
  listStandaloneHaptics(devices);
  if (devices.empty()) {
    std::printf("\nffb_probe: no joystick. Plug the wheel in, close Moza Pit House's own effect settings, and run again.\n");
    return 1;
  }
  if (!watchAxes(devices, options)) {
    closeDevices(devices);
    return 0;
  }

  Device* const chosen = chooseDevice(devices, options);
  if (chosen == nullptr) {
    std::printf("\nffb_probe: the device(s) above expose no haptic effect through SDL. This is the Phase 0 fallback case:\n");
    std::printf("  - check Moza Pit House is not holding the device exclusively, and that its own spring/damper are off;\n");
    std::printf("  - a DirectInput 8 effect path is the next thing to try (RRV-arcade/FFB-RESEARCH-AND-PLAN.md 8.3);\n");
    std::printf("  - SDL_RumbleJoystick is the last resort (vibration only, no torque).\n");
    closeDevices(devices);
    return 2;
  }

  std::printf("\nTesting '%s'.\n", chosen->name.c_str());
  SDL_SetHapticAutocenter(chosen->haptic, 0);   // the game provides its own spring: an autocenter would add a second one
  SDL_SetHapticGain(chosen->haptic, 100);       // the full gain; SDL_HAPTIC_GAIN_MAX is the environment's ceiling, not a constant
  const Sint16 level = static_cast<Sint16>(32767.0 * options.percent / 100.0);
  if (options.hold > 0) {
    std::printf("Holding %d%% along axis %d for %d s; measure the rim force now (a lever and a scale gives Nm).\n", options.percent, options.steerAxis,
                options.hold);
    runConstant(chosen->haptic, std::clamp(options.steerAxis, 0, 2), level, options.hold);
    closeDevices(devices);
    return 0;
  }
  if (options.direction) directionTest(*chosen, options, level);
  interactionTest(*chosen, options, level);
  closeDevices(devices);
  return 0;
}
