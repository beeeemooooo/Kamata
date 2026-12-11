#include "host/live/window.h"

#include <SDL3/SDL.h>
#if defined(__APPLE__)
#include <SDL3/SDL_metal.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "host/gamepad_mapping.h"
#include "host/rumble_sender.h"
#include "host/wheel_ffb_log.h"
#include "host/wheel_ffb_model.h"
#include "host/wheel_ffb_sender.h"
#include "host/wheel_profile.h"

namespace kamata::host::live {

namespace {

// How long the platform keeps a rumble going: as long as it lets (SDL clamps it to 65.5 s). The motors are stopped by a zero pair that is sent (`RumbleSender`), not by this running out, and an
// unchanged pair is never said again: Fukami's note is that re-sending the same level pulsed on the Steam Deck, and a call costs about 1.8 ms there under Proton. A level that no tick changes for
// 65 s (the large motor's changes nearly every tick while the car moves, the small one's lasts 30 ticks at most) would lapse.
constexpr Uint32 kRumbleDurationMs = 0xFFFF;

// The first player's gamepad as the sender's thread reaches it. SDL says SDL_RumbleGamepad is safe from any thread, but not that the gamepad outlives the call: the handle is opened and closed on the
// main thread, which `use`s null (that waits for a call in flight) before it closes the handle, so the thread never has a closed one.
class FirstGamepadMotors final : public RumbleDevice {
 public:
  void use(SDL_Gamepad* pad) {
    const std::lock_guard<std::mutex> lock(mutex_);
    pad_ = pad;
  }
  void send(const RumbleLevels& levels) override {
    const std::lock_guard<std::mutex> lock(mutex_);
    // The large motor is the low-frequency one. The small motor of the original's is on or off; the platform's is a level: on is its full.
    if (pad_ != nullptr) SDL_RumbleGamepad(pad_, static_cast<Uint16>(levels.large * 257u), levels.small != 0 ? 0xFFFF : 0, kRumbleDurationMs);   // false when the controller cannot: the race plays on
  }

 private:
  std::mutex mutex_;
  SDL_Gamepad* pad_ = nullptr;
};

#if defined(__APPLE__)
// A window that can carry a Metal view, and is density-scaled: SDL3 sizes a window in points, and without the flag a Retina display would show the pixels of the swap chain at twice their size (a window
// of the display's points in a full screen of twice the pixels). With it the swap chain has the native pixels (`SDL_GetWindowSizeInPixels`) and `width`/`height`/`resize` here mean pixels, as on Windows.
constexpr SDL_WindowFlags kPlatformWindowFlags = SDL_WINDOW_METAL | SDL_WINDOW_HIGH_PIXEL_DENSITY;
#else
constexpr SDL_WindowFlags kPlatformWindowFlags = 0;
#endif

DisplayModeValue valueOf(const SDL_DisplayMode* mode) {
  DisplayModeValue value;
  if (mode != nullptr) value = {mode->w, mode->h, mode->refresh_rate, mode->pixel_density};
  return value;
}

// What the window's display says now, read from SDL: the display is the window's at the time of the read.
class SdlDisplayReads final : public DisplayReads {
 public:
  explicit SdlDisplayReads(SDL_Window* window) : window_(window) {}
  float windowScale() const override { return SDL_GetWindowDisplayScale(window_); }
  float contentScale() const override { return SDL_GetDisplayContentScale(SDL_GetDisplayForWindow(window_)); }
  DisplayModeValue currentMode() const override { return valueOf(SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_))); }
  DisplayModeValue desktopMode() const override { return valueOf(SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window_))); }

 private:
  SDL_Window* window_;
};

}  // namespace

class SdlWheelFfb;   // the haptic device and the torque thread (defined below, after the wheel's environment)

struct Window::Impl {
  SDL_Window* window = nullptr;
#if defined(__APPLE__)
  SDL_MetalView metalView = nullptr;   // the view whose layer is the window's native handle (a CAMetalLayer), made with the window and destroyed before it
#endif
  std::array<SDL_Gamepad*, 2> pads{};   // the first gamepad plugged in is the first player's, the second the second player's (K6 H1b); a gamepad pulled out gives its place to the next one plugged in
  SDL_Joystick* wheel = nullptr;         // the steering base (host/wheel_device.h), opened as a joystick: a wheel is not a gamepad
  SDL_Joystick* pedals = nullptr;        // a pedal box of its own, when the wheel base does not hold the pedals
  WheelConfig wheelConfig;               // how the wheel is read (`KAMATA_WHEEL_*`, until the settings page)
  FfbState wantedFfb;                    // what the race last asked of the wheel
  std::unique_ptr<SdlWheelFfb> ffb;      // the haptic device and its thread; null until the window is made
  bool videoStarted = false;
  RumbleLevels wanted;     // what the race last asked for
  SDL_Gamepad* boundPad = nullptr;      // the gamepad `motors` has now
  FirstGamepadMotors motors;           // the first gamepad, for the sender's thread
  RumbleSender sender{motors};          // makes the platform calls, off the tick; after `motors`, which it uses
  PadLayout padLayout = kDefaultPadLayout;   // the gamepads' layout (`setPadLayout`)
  bool enterSwallowed = false;   // Enter switched full screen (Alt+Enter): it is not Start until it is released, whenever Alt is released
  std::unique_ptr<SdlDisplayReads> displayReads;       // made with the window
  std::unique_ptr<DisplayEventFilter> displayFilter;   // what the window's display said last, to tell a repeat from a change; reads through `displayReads`
  std::vector<DisplayEvent> displayEvents;   // seen by `pump`, taken by `takeDisplayEvents`
  int windowedWidth = 0, windowedHeight = 0;   // a window made full screen: the size it takes, centred, the first time it is switched to a window (then zero)
  std::string fullScreenModeReport;   // `create`'s line on the full-screen mode asked for (empty: the desktop's)
  std::vector<OverlayKey> overlayKeys;   // seen by `pump`, taken by `takeOverlayKeys`
  std::vector<int> wheelButtonPresses;   // wheel buttons seen by `pump`, taken by `takeWheelButtonPresses`
  bool browserOwnsF1 = false;            // `--browse`: F1 is the screen browser's, not the settings menu's
  std::array<int, 2> stick{};            // the left stick's pushes past the threshold (x, y: -1, 0 or 1), to tell a push from a hold
};

namespace {

std::string sizeText(int width, int height) { return std::to_string(width) + "x" + std::to_string(height); }

// ---- the wheel's environment, until the settings page (Phase 4 of the plan) holds these keys ----------------

std::string lowered(std::string_view text) {
  std::string out(text);
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

bool envFlag(const char* name, bool fallback) {
  const char* value = SDL_getenv(name);
  if (value == nullptr || *value == '\0') return fallback;
  const std::string text = lowered(value);
  if (text == "1" || text == "on" || text == "true" || text == "yes") return true;
  if (text == "0" || text == "off" || text == "false" || text == "no") return false;
  std::printf("wheel: %s=%s is not a switch (1/0); using %s\n", name, value, fallback ? "on" : "off");
  return fallback;
}

int envInt(const char* name, int fallback) {
  const char* value = SDL_getenv(name);
  if (value == nullptr || *value == '\0') return fallback;
  char* end = nullptr;
  const long number = std::strtol(value, &end, 10);
  if (end == value || *end != '\0') {
    std::printf("wheel: %s=%s is not a number; using %d\n", name, value, fallback);
    return fallback;
  }
  return static_cast<int>(number);
}

float envFloat(const char* name, float fallback) {
  const char* value = SDL_getenv(name);
  if (value == nullptr || *value == '\0') return fallback;
  char* end = nullptr;
  const double number = std::strtod(value, &end);
  if (end == value || *end != '\0') {
    std::printf("wheel: %s=%s is not a number; using %.3f\n", name, value, static_cast<double>(fallback));
    return fallback;
  }
  return static_cast<float>(number);
}

WheelConfig wheelConfigFromEnvironment(const WheelConfig& base) {
  WheelConfig config = base;
  if (const char* enabled = SDL_getenv("KAMATA_WHEEL"); enabled != nullptr && *enabled != '\0') config.enabled = lowered(enabled) != "off";
  if (const char* name = SDL_getenv("KAMATA_WHEEL_DEVICE"); name != nullptr && *name != '\0') config.deviceName = name;
  if (const char* name = SDL_getenv("KAMATA_PEDAL_DEVICE"); name != nullptr && *name != '\0') config.pedalDeviceName = name;
  config.steeringAxis = envInt("KAMATA_WHEEL_AXIS", config.steeringAxis);
  config.throttleAxis = envInt("KAMATA_THROTTLE_AXIS", config.throttleAxis);
  config.brakeAxis = envInt("KAMATA_BRAKE_AXIS", config.brakeAxis);
  config.clutchAxis = envInt("KAMATA_CLUTCH_AXIS", config.clutchAxis);
  config.pedalsOnWheel = envFlag("KAMATA_PEDALS_ON_WHEEL", config.pedalsOnWheel);
  config.invertSteering = envFlag("KAMATA_WHEEL_INVERT", config.invertSteering);
  config.invertThrottle = envFlag("KAMATA_THROTTLE_INVERT", config.invertThrottle);
  config.invertBrake = envFlag("KAMATA_BRAKE_INVERT", config.invertBrake);
  config.deadzone = envFloat("KAMATA_WHEEL_DEADZONE", config.deadzone);
  config.linearity = envFloat("KAMATA_WHEEL_LINEARITY", config.linearity);
  return config;
}

bool nameMatches(const char* name, const std::string& wanted) {
  if (wanted.empty()) return true;
  if (name == nullptr) return false;
  return lowered(name).find(lowered(wanted)) != std::string::npos;
}

bool ffbEnabledFromEnvironment(bool fallback) {
  const char* value = SDL_getenv("KAMATA_FFB");
  if (value == nullptr || *value == '\0') return fallback;
  return lowered(value) != "off";
}

// How far the steering axis moved under each of two gentle constant pushes, one positive and one negative
// (`directionSignFromTest` reads them). Each push stops as soon as the axis has moved far enough to say, so a free
// wheel turns only a few degrees and comes most of the way back; a held rim, or a base that ignores the effect, moves
// too little and the test says nothing. Runs on the window's thread before the haptic is handed to the sender.
struct PushMoves {
  int positive = 0;
  int negative = 0;
};

constexpr int kDirectionStopAt = 2500;    // raw axis units (of 65536): enough to read past a gear's play
constexpr int kDirectionThreshold = 800;  // less than this is a held or blocked rim
constexpr Uint32 kDirectionPushMs = 400;

int pushAndWatch(SDL_Haptic* haptic, SDL_HapticEffectID id, SDL_HapticEffect& effect, SDL_Joystick* joystick, int axis, Sint16 level) {
  effect.constant.level = level;
  if (!SDL_UpdateHapticEffect(haptic, id, &effect) || !SDL_RunHapticEffect(haptic, id, 1)) return 0;
  SDL_UpdateJoysticks();
  const int start = SDL_GetJoystickAxis(joystick, axis);
  int moved = 0;
  const Uint64 until = SDL_GetTicks() + kDirectionPushMs;
  while (SDL_GetTicks() < until) {
    SDL_Delay(5);
    SDL_UpdateJoysticks();
    moved = SDL_GetJoystickAxis(joystick, axis) - start;
    if (moved >= kDirectionStopAt || moved <= -kDirectionStopAt) break;
  }
  SDL_StopHapticEffect(haptic, id);
  SDL_Delay(80);   // let the rim settle before the other push
  return moved;
}

// `fraction` is the share of full level each push uses (the caller sizes it to under a newton-metre at the rim).
PushMoves directionTest(SDL_Haptic* haptic, SDL_Joystick* joystick, int axis, const SDL_HapticDirection& direction, float fraction) {
  PushMoves moves;
  SDL_HapticEffect effect{};
  effect.type = SDL_HAPTIC_CONSTANT;
  effect.constant.direction = direction;
  effect.constant.length = SDL_HAPTIC_INFINITY;
  effect.constant.level = 0;
  const SDL_HapticEffectID id = SDL_CreateHapticEffect(haptic, &effect);
  if (id < 0) return moves;
  const Sint16 level = static_cast<Sint16>(std::lround(std::clamp(fraction, 0.0f, 1.0f) * 32767.0f));
  moves.positive = pushAndWatch(haptic, id, effect, joystick, axis, level);
  moves.negative = pushAndWatch(haptic, id, effect, joystick, axis, static_cast<Sint16>(-level));
  SDL_DestroyHapticEffect(haptic, id);
  return moves;
}

// The haptic features SDL reports, as words for the log.
std::string hapticFeatureWords(Uint32 features) {
  static const struct {
    Uint32 bit;
    const char* word;
  } kFeatures[] = {{SDL_HAPTIC_CONSTANT, "constant"}, {SDL_HAPTIC_SINE, "sine"},         {SDL_HAPTIC_SQUARE, "square"},     {SDL_HAPTIC_TRIANGLE, "triangle"},
                   {SDL_HAPTIC_SAWTOOTHUP, "sawtooth-up"}, {SDL_HAPTIC_SAWTOOTHDOWN, "sawtooth-down"}, {SDL_HAPTIC_RAMP, "ramp"}, {SDL_HAPTIC_SPRING, "spring"},
                   {SDL_HAPTIC_DAMPER, "damper"},     {SDL_HAPTIC_INERTIA, "inertia"},   {SDL_HAPTIC_FRICTION, "friction"}, {SDL_HAPTIC_LEFTRIGHT, "left-right"},
                   {SDL_HAPTIC_CUSTOM, "custom"},     {SDL_HAPTIC_GAIN, "gain"},         {SDL_HAPTIC_AUTOCENTER, "autocenter"}, {SDL_HAPTIC_STATUS, "status"},
                   {SDL_HAPTIC_PAUSE, "pause"}};
  std::string words;
  for (const auto& f : kFeatures) {
    if ((features & f.bit) == 0) continue;
    if (!words.empty()) words += ' ';
    words += f.word;
  }
  return words.empty() ? "none" : words;
}

// Whether this Windows program runs under Wine or Proton (its ntdll says so): the force then goes through Linux's
// drivers, whose quirks differ from Windows'.
const char* wineVersion() {
  SDL_SharedObject* ntdll = SDL_LoadObject("ntdll.dll");
  if (ntdll == nullptr) return nullptr;
  using GetVersion = const char* (*)();
  const auto get = reinterpret_cast<GetVersion>(SDL_LoadFunction(ntdll, "wine_get_version"));
  const char* version = get != nullptr ? get() : nullptr;   // a static string of Wine's: kept after the unload
  SDL_UnloadObject(ntdll);
  return version;
}

// What the platform says about a wheel and its haptic, for the diagnostic log (`haptic` may be null: none opened).
void logWheelDevice(WheelFfbLog& log, SDL_Joystick* joystick, SDL_Haptic* haptic) {
  const char* name = SDL_GetJoystickName(joystick);
  char guid[64] = {};
  SDL_GUIDToString(SDL_GetJoystickGUID(joystick), guid, static_cast<int>(sizeof guid));
  const int version = SDL_GetVersion();
  const char* wine = wineVersion();
  log.line("platform: %s, SDL %d.%d.%d (%s)%s%s", SDL_GetPlatform(), SDL_VERSIONNUM_MAJOR(version), SDL_VERSIONNUM_MINOR(version), SDL_VERSIONNUM_MICRO(version), SDL_GetRevision(),
           wine != nullptr ? ", Wine/Proton " : "", wine != nullptr ? wine : "");
  log.line("device: %s; vendor 0x%04x product 0x%04x version 0x%04x firmware 0x%04x; guid %s; type %d; %d axes, %d buttons, %d hats", name != nullptr ? name : "(no name)",
           SDL_GetJoystickVendor(joystick), SDL_GetJoystickProduct(joystick), SDL_GetJoystickProductVersion(joystick), SDL_GetJoystickFirmwareVersion(joystick), guid,
           static_cast<int>(SDL_GetJoystickType(joystick)), SDL_GetNumJoystickAxes(joystick), SDL_GetNumJoystickButtons(joystick), SDL_GetNumJoystickHats(joystick));
  if (haptic == nullptr) return;
  const Uint32 features = SDL_GetHapticFeatures(haptic);
  log.line("haptic: %s; features 0x%08x (%s); %d effects stored, %d playing at once, %d axes", SDL_GetHapticName(haptic), static_cast<unsigned>(features),
           hapticFeatureWords(features).c_str(), SDL_GetMaxHapticEffects(haptic), SDL_GetMaxHapticEffectsPlaying(haptic), SDL_GetNumHapticAxes(haptic));
}

bool envSet(const char* name) {
  const char* value = SDL_getenv(name);
  return value != nullptr && *value != '\0';
}

}  // namespace

// The wheel's haptic device (the SDL half of host/wheel_ffb_sender.h): a constant effect on the steering axis and a
// periodic one for the texture, opened from the joystick the wheel was bound as. The torque thread runs the model and
// calls `apply` about a thousand times a second; `bind` and `unbind` only happen on the window's thread, and the mutex
// keeps the two apart. At `bind` the base's profile (host/wheel_profile.h) scales the ini's tuning to it, and the
// direction comes from, in order: `KAMATA_FFB_INVERT`, the ini's `direction`, the profile's measured sign (the R5: a
// positive SDL level turns its axis negative), a test already run on this model in this run, or a short test now. A
// direction nothing could tell is limited to `kUnknownDirectionTorqueNm`.
class SdlWheelFfb final : public FfbDevice {
 public:
  // The wait: SDL's precise delay (a high-resolution waitable timer on Windows), so the loop is a kilohertz and not the
  // standard timer's 64 Hz. The condition variable is the sender's own fallback for tests and for an older system.
  // `logPath`: the diagnostic log's file ([ffb] log), empty for none.
  SdlWheelFfb(bool enabled, const FfbTuning& tuning, const std::string& logPath)
      : enabled_(enabled), iniTuning_(tuning), log_(logPath.empty() ? nullptr : WheelFfbLog::open(logPath)),
        sender_(*this, wheelFfbTuningFromEnvironment(tuning), +[](std::uint32_t microseconds) { SDL_DelayPrecise(static_cast<Uint64>(microseconds) * 1000u); }) {
    sender_.setObserver(log_.get());
  }
  ~SdlWheelFfb() override { stop(); }

  // `steeringAxis` and `invertSteering` are the wheel's config: the direction test reads that axis.
  bool bind(SDL_Joystick* joystick, int steeringAxis, bool invertSteering) {
    if (joystick == nullptr) return false;
    const SDL_JoystickID id = SDL_GetJoystickID(joystick);
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      if (haptic_ != nullptr && boundTo_ == id) return true;
    }
    unbind();
    if (!ffbEnabledFromEnvironment(enabled_)) {
      std::printf("ffb: off (the settings' [ffb] enabled, or KAMATA_FFB=off)\n");
      return false;
    }
    SDL_Haptic* haptic = SDL_OpenHapticFromJoystick(joystick);
    if (haptic == nullptr) {
      std::printf("ffb: the wheel exposes no haptic through SDL (%s): it steers without force\n", SDL_GetError());
      if (log_) {
        logWheelDevice(*log_, joystick, nullptr);
        log_->line("WARN no haptic through SDL: %s", SDL_GetError());
      }
      return false;
    }
    const Uint32 features = SDL_GetHapticFeatures(haptic);
    if ((features & SDL_HAPTIC_CONSTANT) == 0) {
      std::printf("ffb: the wheel's haptic has no constant effect (features 0x%08x): it steers without force\n", static_cast<unsigned>(features));
      if (log_) {
        logWheelDevice(*log_, joystick, haptic);
        log_->line("WARN the haptic has no constant effect");
      }
      SDL_CloseHaptic(haptic);
      return false;
    }
    if (log_) logWheelDevice(*log_, joystick, haptic);
    const bool centreOff = SDL_SetHapticAutocenter(haptic, 0);   // the model's spring is the only centring force
    const bool gainSet = SDL_SetHapticGain(haptic, 100);
    if (log_ && (!centreOff || !gainSet)) {   // a driver that keeps its own centring spring fights the model's
      log_->line("WARN the driver did not take %s%s%s: %s", centreOff ? "" : "autocentre off", !centreOff && !gainSet ? " or " : "", gainSet ? "" : "gain 100", SDL_GetError());
    }

    SDL_HapticDirection direction{};
    direction.type = SDL_HAPTIC_CARTESIAN;
    direction.dir[0] = 1;   // the steering axis; SDL's steering-axis encoding behaves the same on the R5 (FFB-PROBE.md)

    // The base's profile, then its direction; the tuning goes to the sender before any active snapshot can.
    float sign = -1.0f;
    const FfbTuning finalTuning = tuningFor(haptic, joystick, steeringAxis, invertSteering, direction, sign);

    SDL_HapticEffect constant{};
    constant.type = SDL_HAPTIC_CONSTANT;
    constant.constant.direction = direction;
    constant.constant.length = SDL_HAPTIC_INFINITY;
    constant.constant.level = 0;
    const SDL_HapticEffectID constantId = SDL_CreateHapticEffect(haptic, &constant);
    if (constantId < 0) {
      std::printf("ffb: the wheel refused the constant effect (%s): it steers without force\n", SDL_GetError());
      if (log_) log_->line("WARN the driver refused to make the constant effect: %s", SDL_GetError());
      SDL_CloseHaptic(haptic);
      return false;
    }
    // The road and kerb texture and the engine (the model's frequencies replace these).
    SDL_HapticEffect texture{}, engine{};
    const SDL_HapticEffectID textureId = makeSine(haptic, features, direction, 42, "the texture sine (the road and kerb cues are silent)", texture);
    const SDL_HapticEffectID engineId = makeSine(haptic, features, direction, 30, "the engine sine (the engine cue is silent)", engine);
    startEffect(haptic, "constant", constantId);
    startEffect(haptic, "texture", textureId);
    startEffect(haptic, "engine", engineId);
    const bool hasStatus = (features & SDL_HAPTIC_STATUS) != 0;
    if (log_) {
      log_->line(hasStatus ? "status: the device reports whether each effect plays; checked every second, a stopped one is started again"
                           : "status: the device cannot report whether an effect plays, so a stopped effect cannot be seen");
    }

    // At rest until the race's first snapshot: a wheel plugged in mid-race does not jump. The thread sees the inactive
    // state before the new haptic exists, so the next active snapshot goes through the soft start.
    sender_.setTuning(finalTuning);
    sender_.post(FfbState{});
    sender_.settle();
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      haptic_ = haptic;
      boundTo_ = id;
      constant_ = constantId;
      texture_ = textureId;
      engine_ = engineId;
      constantEffect_ = constant;
      textureEffect_ = texture;
      engineEffect_ = engine;
      lastLevel_ = 0;
      sign_ = sign;
      hasStatus_ = hasStatus;
      lastStatusCheck_ = SDL_GetTicks();
    }
    std::printf("ffb: %s, constant%s%s\n", SDL_GetHapticName(haptic), (features & SDL_HAPTIC_SINE) ? " and two sines" : "",
                (features & SDL_HAPTIC_SPRING) ? ", spring" : "");
    return true;
  }

  // The ini's tuning fitted to the bound base (its profile, then its direction, then the environment), with `sign` the
  // haptic level's sign. Logs what it chose.
  FfbTuning tuningFor(SDL_Haptic* haptic, SDL_Joystick* joystick, int steeringAxis, bool invertSteering, const SDL_HapticDirection& direction, float& sign) {
    const char* name = SDL_GetJoystickName(joystick);
    const std::uint16_t vendor = SDL_GetJoystickVendor(joystick);
    const std::uint16_t product = SDL_GetJoystickProduct(joystick);
    const WheelProfile profile = iniTuning_.wheelProfile ? wheelProfileOf(vendor, product, name != nullptr ? name : "") : WheelProfile{};
    FfbTuning tuning = tuningForWheel(iniTuning_, profile);
    const SignChoice chosen = chooseSign(haptic, joystick, steeringAxis, invertSteering, direction, profile, tuning, vendor, product, name);
    int signValue = chosen.sign;
    const char* signFrom = chosen.from;
    if (signValue == 0) {
      tuning = tuningForUnknownDirection(tuning);
      signValue = -1;
      std::printf("ffb: the direction is not known: the force is limited to %.1f Nm. Set [ffb] direction = normal or inverted in kamata.ini\n"
                  "     (inverted if the wheel pulls away from the centre now), or restart with hands off the rim.\n",
                  static_cast<double>(kUnknownDirectionTorqueNm));
      signFrom = "unknown, limited";
    }
    sign = static_cast<float>(signValue);
    const FfbTuning finalTuning = wheelFfbTuningFromEnvironment(tuning);
    if (log_) {
      log_->line("profile: %s (%s drive); direction %s (%s)", profile.known ? profile.label : "none",
                 profile.drive == WheelDrive::Gear ? "gear" : profile.drive == WheelDrive::Belt ? "belt" : "direct", signValue > 0 ? "normal" : "inverted", signFrom);
      log_->line("tuning: peak %.2f Nm, cap %.2f Nm, gain %.2f, rotation %.0f; sat %.2f damping %.2f friction %.2f spring %.2f impact %.2f landing %.2f engine %.2f "
                 "texture %.2f (%.2f/%.2f Nm) understeer %.2f; smoothing %.0f Hz, slew %.0f Nm/s; sat invert %s",
                 static_cast<double>(finalTuning.devicePeakTorqueNm), static_cast<double>(finalTuning.maxTorqueNm), static_cast<double>(finalTuning.gain),
                 static_cast<double>(finalTuning.wheelRotationDegrees), static_cast<double>(finalTuning.satNm), static_cast<double>(finalTuning.dampingNm),
                 static_cast<double>(finalTuning.frictionNm), static_cast<double>(finalTuning.springNm), static_cast<double>(finalTuning.impactNm),
                 static_cast<double>(finalTuning.landingNm), static_cast<double>(finalTuning.engineNm), static_cast<double>(finalTuning.texture),
                 static_cast<double>(finalTuning.textureNm), static_cast<double>(finalTuning.kerbNm), static_cast<double>(finalTuning.understeer),
                 static_cast<double>(finalTuning.smoothingHz), static_cast<double>(finalTuning.slewNmPerSec), finalTuning.satInvert ? "on" : "off");
    }
    std::printf("ffb: profile %s; peak %.1f Nm, cap %.1f Nm, rotation %.0f deg; direction %s (%s)\n", profile.known ? profile.label : "none (the ini's values)",
                static_cast<double>(finalTuning.devicePeakTorqueNm), static_cast<double>(finalTuning.maxTorqueNm), static_cast<double>(finalTuning.wheelRotationDegrees),
                signValue > 0 ? "normal" : "inverted", signFrom);
    return finalTuning;
  }

  // Where a bound base's direction comes from (the class comment's order); 0 when nothing could tell it.
  struct SignChoice {
    int sign = 0;
    const char* from = "";
  };
  SignChoice chooseSign(SDL_Haptic* haptic, SDL_Joystick* joystick, int steeringAxis, bool invertSteering, const SDL_HapticDirection& direction, const WheelProfile& profile,
                        const FfbTuning& tuning, std::uint16_t vendor, std::uint16_t product, const char* name) {
    SignChoice out;
    if (envSet("KAMATA_FFB_INVERT")) {
      out.sign = envFlag("KAMATA_FFB_INVERT", true) ? -1 : 1;
      out.from = "KAMATA_FFB_INVERT";
    } else if (iniTuning_.direction != 0) {
      out.sign = iniTuning_.direction > 0 ? 1 : -1;
      out.from = "the ini's direction";
    } else if (profile.sign != 0) {
      out.sign = profile.sign;
      out.from = "measured on this base";
    } else {
      const std::uint32_t model = (static_cast<std::uint32_t>(vendor) << 16) | product;
      if (const auto found = measured_.find(model); found != measured_.end() && model != 0) {
        out.sign = found->second;
        out.from = "tested earlier in this run";
      } else {
        // Under a newton-metre at the rim, and never more than a quarter of the base: enough to turn a free wheel.
        const float fraction = std::clamp(0.8f / std::max(tuning.devicePeakTorqueNm, 1.0f), 0.03f, 0.25f);
        std::printf("ffb: testing which way %s pushes (two short pushes; keep hands off the rim)\n", name != nullptr ? name : "the wheel");
        const PushMoves moves = directionTest(haptic, joystick, steeringAxis, direction, fraction);
        out.sign = directionSignFromTest(moves.positive, moves.negative, kDirectionThreshold, invertSteering);
        if (log_) {
          log_->line("direction test: %.0f%% level on axis %d, moved %+d then %+d (threshold %d), steering invert %s: %s", static_cast<double>(fraction) * 100.0, steeringAxis,
                     moves.positive, moves.negative, kDirectionThreshold, invertSteering ? "on" : "off", out.sign > 0 ? "normal" : out.sign < 0 ? "inverted" : "not clear");
        }
        std::printf("ffb: the test moved the axis %+d then %+d: %s\n", moves.positive, moves.negative,
                    out.sign > 0 ? "normal" : out.sign < 0 ? "inverted" : "not clear");
        if (out.sign != 0) {
          measured_[model] = out.sign;
          out.from = "tested";
        }
      }
    }
    return out;
  }

  void unbind() {
    SDL_Haptic* haptic = nullptr;
    SDL_HapticEffectID constantId = -1, textureId = -1, engineId = -1;
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      haptic = haptic_;
      constantId = constant_;
      textureId = texture_;
      engineId = engine_;
      haptic_ = nullptr;
      constant_ = texture_ = engine_ = -1;
      boundTo_ = 0;
    }
    if (haptic == nullptr) return;
    if (log_) log_->line("unbound: the wheel's haptic is closed (unplugged, or the run ends)");
    SDL_StopHapticEffects(haptic);
    if (constantId >= 0) SDL_DestroyHapticEffect(haptic, constantId);
    if (textureId >= 0) SDL_DestroyHapticEffect(haptic, textureId);
    if (engineId >= 0) SDL_DestroyHapticEffect(haptic, engineId);
    SDL_CloseHaptic(haptic);
  }

  void post(const FfbState& state) { sender_.post(state); }
  void stop() {
    sender_.stop();   // the thread applies zero before it ends
    unbind();
  }

  // A setup step the driver refused, on the console and in the log.
  void reportSetupFailure(const char* what) {
    std::printf("ffb: the driver %s: %s\n", what, SDL_GetError());
    if (log_) log_->line("WARN the driver %s: %s", what, SDL_GetError());
  }

  // A silent infinite sine at `hertz` in `effect`, made on the device; -1 when the device has no sines, or (said, as
  // `what`) when the driver says it has them but will not make one.
  SDL_HapticEffectID makeSine(SDL_Haptic* haptic, Uint32 features, const SDL_HapticDirection& direction, int hertz, const char* what, SDL_HapticEffect& effect) {
    effect = SDL_HapticEffect{};
    effect.type = SDL_HAPTIC_SINE;
    effect.periodic.direction = direction;
    effect.periodic.length = SDL_HAPTIC_INFINITY;
    effect.periodic.period = static_cast<Uint16>(1000 / hertz);
    effect.periodic.magnitude = 0;
    if ((features & SDL_HAPTIC_SINE) == 0) return -1;
    const SDL_HapticEffectID id = SDL_CreateHapticEffect(haptic, &effect);
    if (id < 0) reportSetupFailure((std::string("could not make ") + what).c_str());
    return id;
  }

  // Starts a made effect (`id` -1: none), saying so when the driver will not.
  void startEffect(SDL_Haptic* haptic, const char* what, SDL_HapticEffectID id) {
    if (id < 0 || SDL_RunHapticEffect(haptic, id, 1)) return;
    const std::string step = std::string("would not start the ") + what + " effect";
    reportSetupFailure(step.c_str());
  }

  // Once a second, on a device that can say: each effect that should be playing and is not is started again (a wheel
  // that reset or woke from sleep, or a vendor's software that took the device). Called with the mutex held.
  void checkEffectsPlay() {
    if (!hasStatus_) return;
    const Uint64 now = SDL_GetTicks();
    if (now - lastStatusCheck_ < 1000) return;
    lastStatusCheck_ = now;
    const auto check = [&](const char* what, SDL_HapticEffectID id) {
      if (id < 0) return;
      SDL_ClearError();
      if (SDL_GetHapticEffectStatus(haptic_, id)) return;
      if (const char* error = SDL_GetError(); error != nullptr && *error != '\0') return;   // the query failed: no answer, not a stop
      const bool restarted = SDL_RunHapticEffect(haptic_, id, 1);
      if (log_) log_->effectStopped(what, restarted, restarted ? nullptr : SDL_GetError());
    };
    check("constant", constant_);
    check("texture", texture_);
    check("engine", engine_);
  }

  // One effect update, timed and checked for the diagnostic log. Called with the mutex held.
  void update(const char* what, SDL_HapticEffectID id, SDL_HapticEffect& effect) {
    if (!log_) {
      SDL_UpdateHapticEffect(haptic_, id, &effect);   // false when the driver refuses: the race plays on
      return;
    }
    const Uint64 start = SDL_GetTicksNS();
    const bool ok = SDL_UpdateHapticEffect(haptic_, id, &effect);
    const double micros = static_cast<double>(SDL_GetTicksNS() - start) / 1000.0;
    log_->deviceCall(what, ok, ok ? nullptr : SDL_GetError(), micros);
  }

  void apply(const FfbOutput& output) override {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (haptic_ == nullptr) return;
    const Sint16 level = static_cast<Sint16>(std::lround(std::clamp(output.constant, -1.0f, 1.0f) * 32767.0f * sign_));
    if (level != lastLevel_) {
      lastLevel_ = level;
      constantEffect_.constant.level = level;
      update("constant", constant_, constantEffect_);
    }
    const auto updatePeriodic = [&](SDL_HapticEffectID id, SDL_HapticEffect& effect, float magnitude, float hertz) {
      if (id < 0) return;
      const Sint16 wanted = static_cast<Sint16>(std::lround(std::clamp(magnitude, 0.0f, 1.0f) * 32767.0f));
      const Uint16 period = static_cast<Uint16>(std::clamp(std::lround(1000.0f / std::max(hertz, 1.0f)), 1L, 65535L));
      if (wanted != effect.periodic.magnitude || period != effect.periodic.period) {
        effect.periodic.magnitude = wanted;
        effect.periodic.period = period;
        update(id == texture_ ? "texture" : "engine", id, effect);
      }
    };
    updatePeriodic(texture_, textureEffect_, output.texture, output.textureHz);
    updatePeriodic(engine_, engineEffect_, output.engine, output.engineHz);
    checkEffectsPlay();
  }

 private:
  std::mutex mutex_;
  bool enabled_ = true;   // the setting's [ffb] enabled (the environment can still turn it off)
  FfbTuning iniTuning_;   // the ini's tuning, before a base's profile and the environment
  std::map<std::uint32_t, int> measured_;
  std::unique_ptr<WheelFfbLog> log_;   // the diagnostic log ([ffb] log), or null; declared before the sender, so it outlives its thread   // vendor << 16 | product: the sign a test found, so a replug is not tested again (window thread only)
  SDL_Haptic* haptic_ = nullptr;
  SDL_JoystickID boundTo_ = 0;
  SDL_HapticEffectID constant_ = -1, texture_ = -1, engine_ = -1;
  SDL_HapticEffect constantEffect_{}, textureEffect_{}, engineEffect_{};
  Sint16 lastLevel_ = 0;
  bool hasStatus_ = false;          // the device reports whether an effect plays (SDL_HAPTIC_STATUS)
  Uint64 lastStatusCheck_ = 0;      // SDL_GetTicks of the last check (the sender's thread)
  float sign_ = -1.0f;
  WheelFfbSender sender_;   // last: it starts when the rest is made, and `stop` ends it before the fields go
};

namespace {

// The display mode nearest `mode` on `display` (SDL: the same size or the next larger, at the desktop's refresh rate), or none with `report` saying why.
std::optional<SDL_DisplayMode> closestFullScreenMode(SDL_DisplayID display, FullScreenMode mode, std::string& report) {
  const std::string asked = "fullscreen_resolution " + sizeText(static_cast<int>(mode.width), static_cast<int>(mode.height));
  SDL_DisplayMode closest{};
  if (!SDL_GetClosestFullscreenDisplayMode(display, static_cast<int>(mode.width), static_cast<int>(mode.height), 0.0f, false, &closest)) {
    report = asked + ": the display has no mode of that size or larger (" + SDL_GetError() + "): full screen stays at the desktop's resolution";
    return std::nullopt;
  }
  report = asked + ": full screen switches the display to " + sizeText(closest.w, closest.h) + " at " + std::to_string(static_cast<int>(closest.refresh_rate + 0.5f)) + " Hz";
  return closest;
}

}  // namespace

core::Outcome<std::unique_ptr<Window>> Window::create(const char* title, std::uint32_t width, std::uint32_t height, bool fullScreen, FullScreenMode mode, bool wheelForce,
                                                      const WheelConfig& wheelConfig, bool ffbEnabled, const FfbTuning& ffbTuning, const std::string& ffbLogPath) {
  using Result = core::Outcome<std::unique_ptr<Window>>;
  std::unique_ptr<Window> out(new Window());
  out->impl_ = std::make_unique<Impl>();
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_HAPTIC)) return Result::failure(std::string("SDL could not start its video, gamepad and haptic systems: ") + SDL_GetError());
  out->impl_->videoStarted = true;
  out->impl_->wheelConfig = wheelConfigFromEnvironment(wheelConfig);
  // Full screen is SDL's borderless one at the desktop's mode unless `mode` asks for another (then SDL's full-screen mode: the display is switched to it while the window is full screen, and back when it is not). The window
  // is made at the full-screen size, so that the swap chain and the first pictures are made for it (a hidden window takes its full-screen size only when shown), and `width` x `height`, centred, is the size it takes the
  // first time it is switched to a window (`pump`).
  const std::optional<SDL_DisplayMode> switched = mode.desktop() ? std::nullopt : closestFullScreenMode(SDL_GetPrimaryDisplay(), mode, out->impl_->fullScreenModeReport);
  const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
#if defined(__APPLE__)
  const float density = desktop != nullptr && desktop->pixel_density > 0.0f ? desktop->pixel_density : 1.0f;   // pixels to the point on the primary display (2 on Retina)
#else
  const float density = 1.0f;
#endif
  int madeWidth = static_cast<int>(static_cast<float>(width) / density + 0.5f), madeHeight = static_cast<int>(static_cast<float>(height) / density + 0.5f);   // SDL's size is in points
  if (fullScreen) {
    if (switched) {
      madeWidth = switched->w;
      madeHeight = switched->h;
    } else if (desktop != nullptr && desktop->w > 0 && desktop->h > 0) {
      madeWidth = desktop->w;
      madeHeight = desktop->h;
    }
    out->impl_->windowedWidth = static_cast<int>(static_cast<float>(width) / density + 0.5f);   // points
    out->impl_->windowedHeight = static_cast<int>(static_cast<float>(height) / density + 0.5f);
  }
  out->impl_->window = SDL_CreateWindow(title, madeWidth, madeHeight, SDL_WINDOW_HIDDEN | kPlatformWindowFlags | (fullScreen ? SDL_WINDOW_FULLSCREEN : 0));
  if (out->impl_->window == nullptr) return Result::failure(std::string("SDL could not make the window: ") + SDL_GetError());
#if defined(__APPLE__)
  out->impl_->metalView = SDL_Metal_CreateView(out->impl_->window);   // the swap chain's CAMetalLayer; the window is density-scaled: the layer's drawable is the window's size in pixels
  if (out->impl_->metalView == nullptr) return Result::failure(std::string("SDL could not make the window's Metal view: ") + SDL_GetError());
#endif
  if (switched && !SDL_SetWindowFullscreenMode(out->impl_->window, &*switched)) {   // refused: the desktop's mode, at its size
    out->impl_->fullScreenModeReport += std::string(", but SDL refused it (") + SDL_GetError() + "): full screen stays at the desktop's resolution";
    if (fullScreen && desktop != nullptr && desktop->w > 0 && desktop->h > 0) SDL_SetWindowSize(out->impl_->window, desktop->w, desktop->h);
  }
#if defined(__APPLE__)
  if (fullScreen) {   // borderless desktop full screen (not Spaces: no animation, no new Space, as on Windows), asked for again once the window exists so that macOS covers the display, the menu bar's included
    SDL_SetWindowFullscreen(out->impl_->window, true);
    SDL_SyncWindow(out->impl_->window);
  }
#endif
  if (fullScreen) SDL_HideCursor();
  out->impl_->displayReads = std::make_unique<SdlDisplayReads>(out->impl_->window);
  out->impl_->displayFilter = std::make_unique<DisplayEventFilter>(*out->impl_->displayReads);   // seeded with the display as it is at the start: SDL's events at the window's creation that repeat it are not changes
  if (wheelForce) out->impl_->ffb = std::make_unique<SdlWheelFfb>(ffbEnabled, ffbTuning, ffbLogPath);
  out->bindWheel();   // the joysticks already plugged in: SDL's add events for them come at the first pump, and bind is idempotent
  return Result::success(std::move(out));
}

Window::~Window() {
  if (!impl_) return;
  impl_->sender.stop();   // the motors are at zero before the gamepad is closed (they would keep their last level: nothing makes them lapse)
  if (impl_->ffb) impl_->ffb->stop();   // the torque is zero and the haptic is closed before the joystick it came from
  if (impl_->wheel != nullptr) SDL_CloseJoystick(impl_->wheel);
  if (impl_->pedals != nullptr) SDL_CloseJoystick(impl_->pedals);
  for (SDL_Gamepad* pad : impl_->pads)
    if (pad != nullptr) SDL_CloseGamepad(pad);
#if defined(__APPLE__)
  if (impl_->metalView != nullptr) SDL_Metal_DestroyView(impl_->metalView);
#endif
  if (impl_->window != nullptr) SDL_DestroyWindow(impl_->window);
  if (impl_->videoStarted) SDL_Quit();
}

// Shown and given the focus: the launch window (launch_splash.h) held it until now, and when it closes the system would pass it to whatever window is next, often another program's.
void Window::show() {
  SDL_ShowWindow(impl_->window);
  SDL_RaiseWindow(impl_->window);
}

std::uint32_t Window::width() const {
  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(impl_->window, &w, &h);
  return static_cast<std::uint32_t>(w);
}

std::uint32_t Window::height() const {
  int w = 0, h = 0;
  SDL_GetWindowSizeInPixels(impl_->window, &w, &h);
  return static_cast<std::uint32_t>(h);
}

void Window::resize(std::uint32_t width, std::uint32_t height) {
  const float density = SDL_GetWindowPixelDensity(impl_->window);   // 1 where the window is not density-scaled
  const float per = density > 0.0f ? density : 1.0f;
  SDL_SetWindowSize(impl_->window, static_cast<int>(static_cast<float>(width) / per + 0.5f), static_cast<int>(static_cast<float>(height) / per + 0.5f));
  SDL_SyncWindow(impl_->window);
}

bool Window::hasFocus() const { return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_INPUT_FOCUS) != 0; }

std::string Window::geometryReport() const {
  int pw = 0, ph = 0, w = 0, h = 0;
  SDL_GetWindowSize(impl_->window, &w, &h);
  SDL_GetWindowSizeInPixels(impl_->window, &pw, &ph);
  const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(impl_->window));
  char text[256];
  std::snprintf(text, sizeof text, "window %dx%d points, %dx%d pixels, scale %.2f, display %dx%d points at %.2f Hz, %s", w, h, pw, ph, SDL_GetWindowPixelDensity(impl_->window),
                desktop != nullptr ? desktop->w : 0, desktop != nullptr ? desktop->h : 0, desktop != nullptr ? desktop->refresh_rate : 0.0f, isFullScreen() ? "full screen" : "windowed");
  return text;
}

core::Nanoseconds Window::displayModePeriod() const {
  const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(impl_->window));
  if (mode == nullptr || mode->refresh_rate_numerator <= 0 || mode->refresh_rate_denominator <= 0) return 0;
  return static_cast<core::Nanoseconds>(1'000'000'000LL * mode->refresh_rate_denominator / mode->refresh_rate_numerator);
}

const std::string& Window::fullScreenModeReport() const { return impl_->fullScreenModeReport; }

// The mode full screen has from now on, on the display the window is on: asked of SDL as `create` asks (the desktop's, or the nearest the display has), and when the window is full screen now the display is switched at
// once (SDL_SyncWindow waits for the system), which changes the window's size: the loop's size policy then remakes the swap chain and the recorders' sized parts as for any resize. A window that is not full screen keeps the
// mode for the next time. The mode in force is what the report says.
const std::string& Window::setFullScreenMode(FullScreenMode mode) {
  std::string& report = impl_->fullScreenModeReport;
  report.clear();
  const std::optional<SDL_DisplayMode> switched = mode.desktop() ? std::nullopt : closestFullScreenMode(SDL_GetDisplayForWindow(impl_->window), mode, report);
  if (!SDL_SetWindowFullscreenMode(impl_->window, switched ? &*switched : nullptr)) {   // refused (or no mode to ask for): SDL keeps the mode it had
    report += std::string(report.empty() ? "" : ", but ") + "SDL refused the full-screen mode (" + SDL_GetError() + ")";
  } else if ((SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0) {
    SDL_SyncWindow(impl_->window);
  }
  return report;
}

std::vector<std::pair<std::uint32_t, std::uint32_t>> Window::fullScreenSizes() const {
  std::vector<std::pair<std::uint32_t, std::uint32_t>> sizes;
  int count = 0;
  SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(impl_->window), &count);
  if (modes == nullptr) return sizes;
  for (int i = 0; i < count; ++i) {
    const std::pair<std::uint32_t, std::uint32_t> size{static_cast<std::uint32_t>(modes[i]->w), static_cast<std::uint32_t>(modes[i]->h)};
    if (std::find(sizes.begin(), sizes.end(), size) == sizes.end()) sizes.push_back(size);   // one entry a size: the modes differ by rate and density too
  }
  SDL_free(modes);
  return sizes;
}

void* Window::nativeHandle() const {
#if defined(__APPLE__)
  return impl_->metalView != nullptr ? SDL_Metal_GetLayer(impl_->metalView) : nullptr;   // the CAMetalLayer
#else
  return SDL_GetPointerProperty(SDL_GetWindowProperties(impl_->window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#endif
}

// Opens the gamepads in the free places: `added` (a device that was just plugged in) first, then the others still plugged in that no place holds. A place is the first or the second player's.
void Window::fillGamepadPlaces(std::uint32_t added) {
  const auto held = [&](SDL_JoystickID id) {
    return std::any_of(impl_->pads.begin(), impl_->pads.end(), [&](SDL_Gamepad* pad) { return pad != nullptr && SDL_GetGamepadID(pad) == id; });
  };
  const auto open = [&](SDL_JoystickID id) {
    if (id == 0 || held(id)) return;
    // A wheel is the player's pad through `bindWheel` (its raw axes, scheme 3), not SDL's gamepad mapping: it must not
    // take a player's place, where its sticks would be read as a DualShock's.
    const char* name = SDL_GetJoystickNameForID(id);
    if (SDL_GetJoystickTypeForID(id) == SDL_JOYSTICK_TYPE_WHEEL || (name != nullptr && nameLooksLikeWheel(name))) return;
    for (SDL_Gamepad*& place : impl_->pads) {
      if (place == nullptr) {
        place = SDL_OpenGamepad(id);
        return;
      }
    }
  };
  open(added);
  int count = 0;
  SDL_JoystickID* all = SDL_GetGamepads(&count);
  for (int i = 0; all != nullptr && i < count; ++i) open(all[i]);
  SDL_free(all);
  bindRumblePad();
}

// The wheel base and its pedal box (host/wheel_device.h): the first joystick whose name or type is a wheel is the base,
// and a separate device whose name is a pedal box is read for the pedals. A joystick already opened (a gamepad's place,
// the other device) is left alone; a device pulled out is closed by `pump`, which then calls this again.
void Window::bindWheel() {
  if (!impl_->wheelConfig.enabled) return;
  const WheelConfig& config = impl_->wheelConfig;
  int count = 0;
  SDL_JoystickID* ids = SDL_GetJoysticks(&count);
  const auto held = [&](SDL_JoystickID id) {
    if (impl_->wheel != nullptr && SDL_GetJoystickID(impl_->wheel) == id) return true;
    if (impl_->pedals != nullptr && SDL_GetJoystickID(impl_->pedals) == id) return true;
    for (SDL_Gamepad* pad : impl_->pads)
      if (pad != nullptr && SDL_GetGamepadID(pad) == id) return true;
    return false;
  };
  SDL_JoystickID wheelId = 0, pedalId = 0;
  if (impl_->wheel == nullptr) {
    SDL_JoystickID wheelLike = 0;
    for (int i = 0; ids != nullptr && i < count; ++i) {
      const SDL_JoystickID id = ids[i];
      if (held(id)) continue;
      const char* name = SDL_GetJoystickNameForID(id);
      if (name == nullptr) continue;
      if (!config.deviceName.empty() && nameMatches(name, config.deviceName)) {
        wheelId = id;
        break;
      }
      if (wheelLike == 0 && (SDL_GetJoystickTypeForID(id) == SDL_JOYSTICK_TYPE_WHEEL || nameLooksLikeWheel(name))) wheelLike = id;
    }
    if (wheelId == 0) wheelId = wheelLike;
  }
  if (impl_->pedals == nullptr && !config.pedalsOnWheel && (impl_->wheel != nullptr || wheelId != 0)) {
    for (int i = 0; ids != nullptr && i < count; ++i) {
      const SDL_JoystickID id = ids[i];
      if (id == wheelId || held(id)) continue;
      const char* name = SDL_GetJoystickNameForID(id);
      if (name == nullptr) continue;
      if (!config.pedalDeviceName.empty() ? nameMatches(name, config.pedalDeviceName) : nameLooksLikePedals(name)) {
        pedalId = id;
        break;
      }
    }
  }
  if (ids != nullptr) SDL_free(ids);

  if (wheelId != 0) {
    impl_->wheel = SDL_OpenJoystick(wheelId);
    if (impl_->wheel == nullptr) {
      std::printf("wheel: %s could not be opened as a joystick (%s): the keyboard and the gamepad are the controls\n", SDL_GetJoystickNameForID(wheelId), SDL_GetError());
    } else {
      std::printf("wheel: %s, %d axes; steering axis %d%s\n", SDL_GetJoystickName(impl_->wheel), SDL_GetNumJoystickAxes(impl_->wheel), config.steeringAxis,
                  config.invertSteering ? ", inverted" : "");
      if (impl_->ffb) impl_->ffb->bind(impl_->wheel, config.steeringAxis, config.invertSteering);
    }
  }
  if (pedalId != 0) {
    impl_->pedals = SDL_OpenJoystick(pedalId);
    if (impl_->pedals == nullptr) {
      std::printf("wheel: the pedal device %s could not be opened (%s): the keyboard's or the gamepad's pedals are used\n", SDL_GetJoystickNameForID(pedalId), SDL_GetError());
    } else {
      std::printf("wheel: pedals %s, %d axes; throttle axis %d, brake axis %d\n", SDL_GetJoystickName(impl_->pedals), SDL_GetNumJoystickAxes(impl_->pedals), config.throttleAxis,
                  config.brakeAxis);
    }
  } else if (impl_->wheel != nullptr && !config.pedalsOnWheel) {
    std::printf("wheel: no pedal box (the keyboard's or the gamepad's pedals are used; KAMATA_PEDALS_ON_WHEEL=1 with KAMATA_THROTTLE_AXIS/KAMATA_BRAKE_AXIS reads them on the base)\n");
  }
}

// The wheel's bytes over the keyboard's and gamepad's controls: the absolute steering byte, then the wheel's pedals
// when it has them (otherwise the keys' or the gamepad's pressures stay, and `controllerSamples` carries them in bytes
// 1 and 2). Buttons are the keyboard's and the gamepad's: a wheel's buttons need the calibration page (Phase 4).
void Window::applyWheel(ControlState& state) const {
  if (impl_->wheel == nullptr) return;
  const WheelConfig& config = impl_->wheelConfig;
  WheelReading reading;
  reading.present = true;
  reading.steering = SDL_GetJoystickAxis(impl_->wheel, config.steeringAxis);
  if (impl_->pedals != nullptr) {
    const int axes = SDL_GetNumJoystickAxes(impl_->pedals);
    if (config.throttleAxis < axes && config.brakeAxis < axes) {   // a configured axis the box does not have is no pedal at all
      reading.throttle = SDL_GetJoystickAxis(impl_->pedals, config.throttleAxis);
      reading.brake = SDL_GetJoystickAxis(impl_->pedals, config.brakeAxis);
      if (config.clutchAxis >= 0 && config.clutchAxis < axes) reading.clutch = SDL_GetJoystickAxis(impl_->pedals, config.clutchAxis);
      reading.pedals = true;
    }
  } else if (config.pedalsOnWheel) {
    const int axes = SDL_GetNumJoystickAxes(impl_->wheel);
    if (config.throttleAxis < axes && config.brakeAxis < axes) {
      reading.throttle = SDL_GetJoystickAxis(impl_->wheel, config.throttleAxis);
      reading.brake = SDL_GetJoystickAxis(impl_->wheel, config.brakeAxis);
      if (config.clutchAxis >= 0 && config.clutchAxis < axes) reading.clutch = SDL_GetJoystickAxis(impl_->wheel, config.clutchAxis);
      reading.pedals = true;
    }
  }
  const WheelAxes axes = wheelAxesOf(reading, config);
  state.wheel = true;
  state.wheelSteering = axes.steering;
  // The hand wheel's own angle, before the keyboard/gamepad fallback below can overwrite the steering byte: the force
  // feedback's spring follows the physical wheel, not a key that happened to steer while the wheel sat at centre.
  state.wheelPosition = axes.steeringPosition;
  state.wheelThrottle = axes.throttle;
  state.wheelBrake = axes.brake;
  state.wheelPedals = reading.pedals;
  // A wheel that is centred leaves the keys and the gamepad their steering (the player who has not touched the wheel yet
  // still drives with what he had); a wheel turned away from the centre is the absolute control and wins. The pedals are
  // each side's strongest, so a key and a pedal both work.
  if (std::abs(static_cast<int>(axes.steering) - 0x80) <= 2) {
    if (state.left != state.right) {
      state.wheelSteering = state.left ? 0 : 255;
    } else if (state.gamepad && std::abs(static_cast<int>(state.stickX) - 0x80) > 0x10) {
      state.wheelSteering = state.stickX;
    }
  }
  state.wheelThrottle = std::max(state.wheelThrottle, state.throttle);
  state.wheelBrake = std::max(state.wheelBrake, state.brake);
  // The wheel's buttons (the calibration/buttons Phase 4): an index the config names is ORed over the keyboard's and
  // the gamepad's buttons, so a paddle or the Start button works beside them. -1 leaves the action alone.
  const int buttons = SDL_GetNumJoystickButtons(impl_->wheel);
  const auto wheelButton = [&](std::size_t place) {
    const int index = config.buttons[place];
    return index >= 0 && index < buttons && SDL_GetJoystickButton(impl_->wheel, index);
  };
  state.start = state.start || wheelButton(0);
  state.confirm = state.confirm || wheelButton(1);
  state.back = state.back || wheelButton(2);
  state.escape = state.escape || wheelButton(2);
  state.l1 = state.l1 || wheelButton(3);
  state.r1 = state.r1 || wheelButton(4);
  state.triangle = state.triangle || wheelButton(5);
  state.lookBack = state.lookBack || wheelButton(6);
  state.square = state.square || wheelButton(7);
  state.circle = state.circle || wheelButton(8);
  // The wheel's d-pad is its first hat: the pad's directions, ORed like the buttons. After the steering fallback above, so a hat press is the menus' direction and
  // never the race's steering (scheme 3 steers by the analog byte alone).
  if (SDL_GetNumJoystickHats(impl_->wheel) > 0) {
    const Uint8 hat = SDL_GetJoystickHat(impl_->wheel, 0);
    state.up = state.up || (hat & SDL_HAT_UP) != 0;
    state.down = state.down || (hat & SDL_HAT_DOWN) != 0;
    state.left = state.left || (hat & SDL_HAT_LEFT) != 0;
    state.right = state.right || (hat & SDL_HAT_RIGHT) != 0;
  }
}

// The sender's thread reaches the first player's gamepad only through `motors`; a controller newly in that place is at rest, so what the race wants is sent to it again.
void Window::bindRumblePad() {
  SDL_Gamepad* first = impl_->pads[0];
  if (first == impl_->boundPad) return;
  impl_->boundPad = first;
  impl_->motors.use(first);
  impl_->sender.forget();
}

void Window::switchFullScreen() {
  const bool toWindow = (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0;
  SDL_SetWindowFullscreen(impl_->window, !toWindow);
  SDL_SyncWindow(impl_->window);   // the system has made the change before the window is placed
  if (toWindow && impl_->windowedWidth > 0) {   // made full screen: it has no window's size or place of its own yet
    SDL_SetWindowSize(impl_->window, impl_->windowedWidth, impl_->windowedHeight);
    SDL_SetWindowPosition(impl_->window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_SyncWindow(impl_->window);
    impl_->windowedWidth = impl_->windowedHeight = 0;
  }
}

// The events that say the display under the window changed, in `Window::pump`. A display event of another display than the window's is not the window's business (a second monitor changing its mode
// while the game is on the first). An event that repeats what the display already was (SDL sends scale and mode events at a window's creation and first sync) is no change: `DisplayEventFilter` compares
// it with the last known value.
static std::optional<DisplayEvent> displayEventOf(const SDL_Event& event, SDL_Window* window, DisplayEventFilter& filter) {
  const auto ours = [&](SDL_DisplayID display) { return display == SDL_GetDisplayForWindow(window); };
  switch (event.type) {
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED: return filter.movedToOtherDisplay();
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: return filter.windowScaleEvent();
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: return ours(event.display.displayID) ? filter.currentModeEvent() : std::nullopt;
    case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED: return ours(event.display.displayID) ? filter.desktopModeEvent() : std::nullopt;
    case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED: return ours(event.display.displayID) ? filter.contentScaleEvent() : std::nullopt;
    default: return std::nullopt;
  }
}

std::vector<DisplayEvent> Window::takeDisplayEvents() { return std::exchange(impl_->displayEvents, {}); }

std::vector<OverlayKey> Window::takeOverlayKeys() { return std::exchange(impl_->overlayKeys, {}); }

std::vector<int> Window::takeWheelButtonPresses() { return std::exchange(impl_->wheelButtonPresses, {}); }

void Window::setBrowserOwnsF1(bool owns) { impl_->browserOwnsF1 = owns; }

bool Window::isFullScreen() const { return (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_FULLSCREEN) != 0; }

void Window::setFullScreen(bool on) {
  if (on != isFullScreen()) switchFullScreen();
}

void Window::setWindowedSize(std::uint32_t width, std::uint32_t height) {
  if (!isFullScreen()) {
    resize(width, height);
    return;
  }
  impl_->windowedWidth = static_cast<int>(width);   // taken the next time the window is switched to a window (`switchFullScreen`)
  impl_->windowedHeight = static_cast<int>(height);
}

namespace {

// The menu's key of a keyboard event, if it is one. The directions repeat while held; Alt+Enter is the full-screen switch, not Confirm.
std::optional<OverlayKey> overlayKeyOfKeyboard(const SDL_Event& event, bool browserOwnsF1) {
  if (event.type != SDL_EVENT_KEY_DOWN) return std::nullopt;
  const bool repeat = event.key.repeat;
  switch (event.key.key) {
    case SDLK_UP: case SDLK_W: return OverlayKey::Up;
    case SDLK_DOWN: case SDLK_S: return OverlayKey::Down;
    case SDLK_LEFT: case SDLK_A: return OverlayKey::Left;
    case SDLK_RIGHT: case SDLK_D: return OverlayKey::Right;
    default: break;
  }
  if (repeat) return std::nullopt;
  switch (event.key.key) {
    case SDLK_F1: return browserOwnsF1 ? std::nullopt : std::optional<OverlayKey>(OverlayKey::Select);
    case SDLK_RETURN: case SDLK_KP_ENTER: return (event.key.mod & SDL_KMOD_ALT) != 0 ? std::nullopt : std::optional<OverlayKey>(OverlayKey::Confirm);
    case SDLK_SPACE: return OverlayKey::Confirm;
    case SDLK_ESCAPE: case SDLK_BACKSPACE: return OverlayKey::Back;
    case SDLK_Q: case SDLK_PAGEUP: return OverlayKey::PagePrevious;
    case SDLK_E: case SDLK_PAGEDOWN: return OverlayKey::PageNext;
    default: return std::nullopt;
  }
}

// The menu's key of a gamepad button press: the d-pad moves, Cross confirms, Triangle and Circle go back, the shoulders turn the page, Back/Select opens and closes the menu.
std::optional<OverlayKey> overlayKeyOfButton(const SDL_Event& event) {
  if (event.type != SDL_EVENT_GAMEPAD_BUTTON_DOWN) return std::nullopt;
  switch (event.gbutton.button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return OverlayKey::Up;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return OverlayKey::Down;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return OverlayKey::Left;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return OverlayKey::Right;
    case SDL_GAMEPAD_BUTTON_SOUTH: return OverlayKey::Confirm;
    case SDL_GAMEPAD_BUTTON_NORTH: case SDL_GAMEPAD_BUTTON_EAST: return OverlayKey::Back;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return OverlayKey::PagePrevious;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return OverlayKey::PageNext;
    case SDL_GAMEPAD_BUTTON_BACK: return OverlayKey::Select;
    default: return std::nullopt;
  }
}

// Whether a gamepad event (a button or an axis) comes from `first`, the first player's gamepad; any other event is not a gamepad's and is let through.
bool firstPadEvent(const SDL_Event& event, SDL_Gamepad* first) {
  SDL_JoystickID from = 0;
  if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) from = event.gbutton.which;
  else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) from = event.gaxis.which;
  else return true;
  return first != nullptr && SDL_GetGamepadID(first) == from;
}

constexpr int kStickPush = 16384, kStickRelease = 8192;   // half and a quarter of the stick's travel

// A push of the left stick past half its travel is one press of the direction (until it is back under a quarter), so that the menu can be worked with the stick alone (the Steam Deck's).
void noteStick(const SDL_Event& event, std::array<int, 2>& stick, std::vector<OverlayKey>& keys) {
  if (event.type != SDL_EVENT_GAMEPAD_AXIS_MOTION || (event.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTX && event.gaxis.axis != SDL_GAMEPAD_AXIS_LEFTY)) return;
  const bool horizontal = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX;
  int& state = stick[horizontal ? 0 : 1];
  const int value = event.gaxis.value;
  if (state == 0 && (value > kStickPush || value < -kStickPush)) {
    state = value > 0 ? 1 : -1;
    keys.push_back(horizontal ? (state > 0 ? OverlayKey::Right : OverlayKey::Left) : (state > 0 ? OverlayKey::Down : OverlayKey::Up));
  } else if (state != 0 && value < kStickRelease && value > -kStickRelease) {
    state = 0;
  }
}

}  // namespace

bool Window::pump(bool escapeQuits) {
  bool running = true;
  SDL_Event event;
  while (SDL_PollEvent(&event)) {
    if (const auto key = overlayKeyOfKeyboard(event, impl_->browserOwnsF1)) impl_->overlayKeys.push_back(*key);
    // The settings menu is the first player's: only the first place's gamepad works it. A remapper (DS4Windows, Steam) shows one controller as two gamepads, and a press read from both would count twice
    // (Select opening and closing the menu at once, a direction moving two rows).
    if (firstPadEvent(event, impl_->pads[0])) {
      if (const auto key = overlayKeyOfButton(event)) impl_->overlayKeys.push_back(*key);
      noteStick(event, impl_->stick, impl_->overlayKeys);
    }
    if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) running = false;
    if (escapeQuits && event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) running = false;
    // Alt+Enter or F11 switches between full screen and a window; the run follows the new size as it follows a resize (the swap chain and the recorders are made again).
    const bool enter = (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) && (event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER);
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat && (event.key.key == SDLK_F11 || (enter && (event.key.mod & SDL_KMOD_ALT) != 0))) {
      if (enter) impl_->enterSwallowed = true;
      switchFullScreen();
    }
    if (event.type == SDL_EVENT_KEY_UP && enter) impl_->enterSwallowed = false;
    if (event.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN) SDL_HideCursor();   // no pointer over the game in full screen
    if (event.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) SDL_ShowCursor();
    if (const auto display = displayEventOf(event, impl_->window, *impl_->displayFilter)) impl_->displayEvents.push_back(*display);
    if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST || event.type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
      applyRumble();   // the focus is looked at in one place
      applyFfb();
    }
    if (event.type == SDL_EVENT_GAMEPAD_ADDED) fillGamepadPlaces(event.gdevice.which);
    if (event.type == SDL_EVENT_JOYSTICK_ADDED) bindWheel();
    if (event.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN && impl_->wheel != nullptr && SDL_GetJoystickID(impl_->wheel) == event.jbutton.which) {
      impl_->wheelButtonPresses.push_back(static_cast<int>(event.jbutton.button));   // the settings menu's Buttons page learns it
    }
    if (event.type == SDL_EVENT_JOYSTICK_REMOVED) {
      if (impl_->wheel != nullptr && SDL_GetJoystickID(impl_->wheel) == event.jdevice.which) {
        if (impl_->ffb) impl_->ffb->unbind();   // close the haptic before its joystick; the thread stays for a replug
        SDL_CloseJoystick(impl_->wheel);
        impl_->wheel = nullptr;
      }
      if (impl_->pedals != nullptr && SDL_GetJoystickID(impl_->pedals) == event.jdevice.which) {
        SDL_CloseJoystick(impl_->pedals);
        impl_->pedals = nullptr;
      }
      bindWheel();   // another wheel or pedal box still plugged in takes the place
    }
    if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
      for (SDL_Gamepad*& pad : impl_->pads) {
        if (pad == nullptr || SDL_GetGamepadID(pad) != event.gdevice.which) continue;
        if (&pad == &impl_->pads[0]) {   // the rumble is the first player's: the sender's thread lets go of the handle (waiting for a call in flight) before it is closed
          impl_->boundPad = nullptr;
          impl_->motors.use(nullptr);
        }
        SDL_CloseGamepad(pad);
        pad = nullptr;
      }
      fillGamepadPlaces(0);   // another one still plugged in takes the place
    }
  }
  return running;
}

namespace {

constexpr std::uint8_t kFullPressure = 0xFF;   // a key held is a pedal fully pressed

// A gamepad's report this tick as `gamepad_mapping.h` takes it (what the game's pad makes of it is decided there).
GamepadReading readingOf(SDL_Gamepad* pad) {
  const auto button = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad, b); };
  GamepadReading r;
  r.dpadLeft = button(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
  r.dpadRight = button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
  r.dpadUp = button(SDL_GAMEPAD_BUTTON_DPAD_UP);
  r.dpadDown = button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
  r.south = button(SDL_GAMEPAD_BUTTON_SOUTH);
  r.east = button(SDL_GAMEPAD_BUTTON_EAST);
  r.west = button(SDL_GAMEPAD_BUTTON_WEST);
  r.north = button(SDL_GAMEPAD_BUTTON_NORTH);
  r.start = button(SDL_GAMEPAD_BUTTON_START);
  r.back = button(SDL_GAMEPAD_BUTTON_BACK);
  r.leftShoulder = button(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
  r.rightShoulder = button(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
  r.leftX = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
  r.leftY = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
  r.leftTrigger = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
  r.rightTrigger = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
  return r;
}

}  // namespace

void Window::setPadLayout(PadLayout layout) { impl_->padLayout = layout; }

void Window::setWheelButton(std::size_t place, int index) {
  if (place < impl_->wheelConfig.buttons.size()) impl_->wheelConfig.buttons[place] = index;
}

ControlState Window::controls() const {
  ControlState state;
  const bool* keys = SDL_GetKeyboardState(nullptr);
  state.left = keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A];
  state.right = keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D];
  state.up = keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W];
  state.down = keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S];
  state.throttle = state.up ? kFullPressure : 0;   // the keyboard's accelerator and brake are the up and down keys
  state.brake = state.down ? kFullPressure : 0;
  // Alt+Enter switches full screen (`pump`): it is not Start, neither while Alt is held nor while the Enter that switched is held after Alt is released.
  const bool alt = keys[SDL_SCANCODE_LALT] || keys[SDL_SCANCODE_RALT];
  state.start = (!alt && !impl_->enterSwallowed && (keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_KP_ENTER])) || keys[SDL_SCANCODE_SPACE];
  state.confirm = state.start;
  state.escape = keys[SDL_SCANCODE_ESCAPE];
  state.back = state.escape;
  state.circle = state.escape;   // the music player's exit (the game's Circle); no other screen reads it
  state.l1 = keys[SDL_SCANCODE_Q];   // gear down
  state.r1 = keys[SDL_SCANCODE_E];   // gear up
  state.triangle = keys[SDL_SCANCODE_V];   // the view
  state.lookBack = keys[SDL_SCANCODE_C];
  state.square = keys[SDL_SCANCODE_X];   // the menus' Square
  state.select = !impl_->browserOwnsF1 && keys[SDL_SCANCODE_F1];   // the settings menu's key (its press is taken from the events: `takeOverlayKeys`)
  state.devWin = keys[SDL_SCANCODE_F9];   // the developer's win key (`--dev-win-key`: host/race_stage.h)
  state.browser = {keys[SDL_SCANCODE_F1], keys[SDL_SCANCODE_F2], keys[SDL_SCANCODE_F3], keys[SDL_SCANCODE_F4], keys[SDL_SCANCODE_F5]};   // the screen browser's keys (a developer's mode)
  // The second player of a two-player race: the keyboard's second half (I J K L, U and O the gears, P Start, N the look-back) and, when a second gamepad is plugged in, that gamepad (a key or a button either way).
  SecondPad& second = state.second;
  second.left = keys[SDL_SCANCODE_J];
  second.right = keys[SDL_SCANCODE_L];
  second.up = keys[SDL_SCANCODE_I];
  second.down = keys[SDL_SCANCODE_K];
  second.accelerate = second.up;
  second.brake = second.down;
  second.start = keys[SDL_SCANCODE_P];
  second.confirm = second.start;
  second.l1 = keys[SDL_SCANCODE_U];
  second.r1 = keys[SDL_SCANCODE_O];
  second.lookBack = keys[SDL_SCANCODE_N];
  if (SDL_Gamepad* pad = impl_->pads[1]) {
    second.connected = true;   // the menus see the pad at port 1 while it is plugged in
    applySecondGamepad(readingOf(pad), impl_->padLayout, second);
  }
  if (SDL_Gamepad* pad = impl_->pads[0]) applyFirstGamepad(readingOf(pad), impl_->padLayout, state);   // the player's layout (gamepad_mapping.h): by default the game's, L2 and R2 the look back
  applyWheel(state);   // last: the wheel's absolute steering and its pedals are the player's, the keys and the pad filling in what it has not
  return state;
}

void Window::rumble(const RumbleLevels& wanted) {
  impl_->wanted = wanted;
  applyRumble();
}

void Window::applyRumble() {
  const bool focused = (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_INPUT_FOCUS) != 0;   // a window nobody looks at (hidden, behind another) never vibrates the controller
  impl_->sender.post(focused ? impl_->wanted : RumbleLevels{});   // only a change is sent, and by the sender's thread: the tick does not wait for the platform
}

void Window::wheelFfb(const FfbState& state) {
  impl_->wantedFfb = state;
  applyFfb();
}

void Window::applyFfb() {
  if (!impl_->ffb) return;
  const bool focused = (SDL_GetWindowFlags(impl_->window) & SDL_WINDOW_INPUT_FOCUS) != 0;   // a wheel nobody looks at never turns by itself
  impl_->ffb->post(focused ? impl_->wantedFfb : FfbState{});
}

}  // namespace kamata::host::live
