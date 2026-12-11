#include "host/settings_schema.h"

#include <array>
#include <cstdlib>
#include <string_view>

#include "host/rate_choice.h"

namespace kamata::host {

namespace {

bool readBool(const std::string& text, bool& out) {
  const std::string v = lowerAscii(text);
  if (v == "true" || v == "1" || v == "yes" || v == "on") out = true;
  else if (v == "false" || v == "0" || v == "no" || v == "off") out = false;
  else return false;
  return true;
}

bool readCount(const std::string& text, std::uint64_t& out) {
  char* end = nullptr;
  const unsigned long long v = std::strtoull(text.c_str(), &end, 10);
  if (text.empty() || text[0] == '-' || end != text.c_str() + text.size()) return false;
  out = v;
  return true;
}

// A whole number in [low, high] (an axis, a calibration value): negative keys read too.
bool readIntIn(const std::string& text, int low, int high, int& out) {
  char* end = nullptr;
  const long v = std::strtol(text.c_str(), &end, 10);
  if (text.empty() || end != text.c_str() + text.size() || v < low || v > high) return false;
  out = static_cast<int>(v);
  return true;
}

// A decimal in [low, high] (a gain, a range, a dead zone).
bool readFloatIn(const std::string& text, double low, double high, float& out) {
  char* end = nullptr;
  const double v = std::strtod(text.c_str(), &end);
  if (text.empty() || end != text.c_str() + text.size() || v < low || v > high) return false;
  out = static_cast<float>(v);
  return true;
}

// A size written WIDTHxHEIGHT, each 1 to 16384 (window_size, fullscreen_resolution).
bool readSize(const std::string& text, std::uint32_t& width, std::uint32_t& height) {
  const std::size_t x = lowerAscii(text).find('x');
  std::uint64_t w = 0, h = 0;
  if (x == std::string::npos || !readCount(text.substr(0, x), w) || !readCount(text.substr(x + 1), h) || w == 0 || h == 0 || w > 16384 || h > 16384) return false;
  width = static_cast<std::uint32_t>(w);
  height = static_cast<std::uint32_t>(h);
  return true;
}

// One key: where it lives, how its value reads into the settings (false with `why` set: it does not), and the lines a fresh file shows for it.
struct Key {
  std::string_view section, key;
  bool (*read)(const std::string&, PlayerSettings&, std::string&);
  std::string_view comment;        // the comment lines above it (each starts with "; ")
  std::string_view defaultValue;   // as written in a fresh file
};

// Two [graphics] keys, apart so that `keys()` stays short.
Key lightingKey() {
  return {"graphics", "lighting",
          [](const std::string& v, PlayerSettings& s, std::string& why) {
            why = "lighting is game or rt";
            const auto lighting = lightingNamed(lowerAscii(v));
            if (!lighting) return false;
            s.lighting = *lighting;
            return true;
          },
          "; game: the game's own lighting. rt: the ray-traced look (needs a graphics card with ray queries, else game is used; it turns the ray-traced sun shadows on; changes at the next race) (--rt-lighting and --no-rt-lighting win over it).", "game"};
}

Key antiAliasingKey() {
  return {"graphics", "anti_aliasing",
          [](const std::string& v, PlayerSettings& s, std::string& why) {
            why = "anti_aliasing is off, taa, dlaa or fsr";
            const std::string word = lowerAscii(v);
            if (word == "off") {
              s.antiAliasing = render::AntiAliasing::Taa;
              s.temporal = false;
              return true;
            }
            const auto aa = antiAliasingNamed(word);
            if (!aa) return false;
            s.antiAliasing = *aa;
            s.temporal = true;
            return true;
          },
          "; off: none (the sharpest picture, with jagged edges; the ray-traced effects may look noisier); taa: Kamata's own temporal anti-aliasing; dlaa (NVIDIA RTX cards) or fsr (any card): the vendor's,\n"
          "; at the picture's own size (--anti-aliasing, --taa and --no-taa win over it).", "taa"};
}

// The [display] key of the full-screen mode, apart so that `keys()` stays short.
Key fullScreenModeKey() {
  return {"display", "fullscreen_resolution",
          [](const std::string& v, PlayerSettings& s, std::string& why) {
            why = "fullscreen_resolution is desktop or WIDTHxHEIGHT, each 1 to 16384 (for example 1920x1080)";
            if (lowerAscii(v) == kDesktopFullScreenMode) {
              s.fullScreenMode = {};
              return true;
            }
            FullScreenMode mode;
            if (!readSize(v, mode.width, mode.height)) return false;
            s.fullScreenMode = mode;
            return true;
          },
          "; desktop: full screen covers the display at the desktop's resolution, as Windows has it (nothing is switched). WIDTHxHEIGHT (for example 1920x1080): the display is\n"
          "; switched to that resolution while the game is full screen, at the desktop's refresh rate (the nearest mode the display has, the same size or the next larger; the log names it).",
          kDesktopFullScreenMode};
}

// A wheel button's index: `none` is -1, else 0 to 127 (the largest a joystick reports). The settings menu's Buttons
// page writes the press's number; the nine keys are read into PlayerSettings::wheelButtons.
bool readButtonValue(const std::string& text, int& out) {
  if (lowerAscii(text) == "none") {
    out = -1;
    return true;
  }
  return readIntIn(text, 0, 127, out);
}

template <std::size_t N>
bool readWheelButton(const std::string& text, PlayerSettings& s, std::string& why) {
  why = "a wheel button is none or a joystick button number 0 to 127";
  return readButtonValue(text, s.wheelButtons[N]);
}

std::vector<Key> wheelKeys() {
  return {
      {"controls", "wheel", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "wheel is true or false"; return readBool(v, s.wheel); },
       "; true: a steering wheel is the player's steering and pedals (the game's scheme 3); false: the keyboard and the gamepad alone.", "true"},
      {"controls", "wheel_device", [](const std::string& v, PlayerSettings& s, std::string&) { s.wheelDevice = v; return true; },
       "; The wheel base, by part of its name when several wheels are attached; empty: the first joystick SDL calls a wheel (or whose name looks like one).", ""},
      {"controls", "wheel_axis", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "wheel_axis is 0 to 31"; return readIntIn(v, 0, 31, s.wheelAxis); },
       "; The joystick axis that is the steering column (0 on the Moza R5).", "0"},
      {"controls", "wheel_invert", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "wheel_invert is true or false"; return readBool(v, s.wheelInvert); },
       "; true: right is left on the steering axis; false leaves it as the device reports it.", "false"},
      {"controls", "wheel_range",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "wheel_range is 0.1 to 1.0";
         return readFloatIn(v, 0.1, 1.0, s.wheelRange);
       },
       "; How much of the wheel's travel turns the car: 1.0 is the whole axis, 0.5 needs only half a turn. A short range makes the arcade steering twitchier.", "1.0"},
      {"controls", "wheel_deadzone",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "wheel_deadzone is 0 to 0.5";
         return readFloatIn(v, 0.0, 0.5, s.wheelDeadzone);
       },
       "; The part of the wheel's travel around the centre that is still straight ahead (a fraction of half the travel; 0.02 is 2 %). 0: none, the car answers the smallest turn.", "0"},
      {"controls", "wheel_linearity",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "wheel_linearity is 0.5 to 2.0";
         return readFloatIn(v, 0.5, 2.0, s.wheelLinearity);
       },
       "; 1 is linear; above 1 is softer near the centre, below 1 is sharper.", "1.0"},
      {"controls", "pedal_device", [](const std::string& v, PlayerSettings& s, std::string&) { s.pedalDevice = v; return true; },
       "; The pedal box, by part of its name; empty: a joystick whose name looks like pedals is looked for. Set pedals_on_wheel when the pedals are wired into the base.", ""},
      {"controls", "pedals_on_wheel", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "pedals_on_wheel is true or false"; return readBool(v, s.pedalsOnWheel); },
       "; true: throttle_axis and brake_axis are read from the wheel base itself, not from a separate pedal box.", "false"},
      {"controls", "throttle_axis", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "throttle_axis is 0 to 31"; return readIntIn(v, 0, 31, s.throttleAxis); },
       "; The throttle axis on the pedal box (or on the base with pedals_on_wheel). The probe's --watch prints the axis that moves.", "0"},
      {"controls", "brake_axis", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "brake_axis is 0 to 31"; return readIntIn(v, 0, 31, s.brakeAxis); },
       "; The brake axis on the pedal box (or on the base with pedals_on_wheel).", "1"},
      {"controls", "clutch_axis", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "clutch_axis is -1 (none) or 0 to 31"; return readIntIn(v, -1, 31, s.clutchAxis); },
       "; The clutch axis, read but not used by the game's scheme 3; -1: none.", "-1"},
      {"controls", "throttle_invert", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "throttle_invert is true or false"; return readBool(v, s.throttleInvert); },
       "; true: the throttle axis is the other way round (full travel is the resting end).", "false"},
      {"controls", "brake_invert", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "brake_invert is true or false"; return readBool(v, s.brakeInvert); },
       "; true: the brake axis is the other way round.", "false"},
      {"controls", "wheel_min", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "wheel_min is -32768 to 32767"; return readIntIn(v, -32768, 32767, s.wheelMin); },
       "; Calibration (file-only): the raw steering value at full left, full right and at the centre. The defaults are the axis's whole range; the probe's --watch prints what your wheel gives.", "-32768"},
      {"controls", "wheel_max", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "wheel_max is -32768 to 32767"; return readIntIn(v, -32768, 32767, s.wheelMax); },
       "; Calibration (file-only): the raw value at the right end (see wheel_min).", "32767"},
      {"controls", "wheel_centre", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "wheel_centre is -32768 to 32767"; return readIntIn(v, -32768, 32767, s.wheelCentre); },
       "; Calibration (file-only): the raw value with the wheel straight ahead.", "0"},
      {"controls", "throttle_min", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "throttle_min is -32768 to 32767"; return readIntIn(v, -32768, 32767, s.throttleMin); },
       "; Calibration (file-only): the raw throttle value with the pedal at rest (and, in throttle_max, pressed fully).", "-32768"},
      {"controls", "throttle_max", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "throttle_max is -32768 to 32767"; return readIntIn(v, -32768, 32767, s.throttleMax); },
       "; Calibration (file-only): the raw throttle value with the pedal pressed fully.", "32767"},
      {"controls", "brake_min", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "brake_min is -32768 to 32767"; return readIntIn(v, -32768, 32767, s.brakeMin); },
       "; Calibration (file-only): the raw brake value with the pedal at rest.", "-32768"},
      {"controls", "brake_max", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "brake_max is -32768 to 32767"; return readIntIn(v, -32768, 32767, s.brakeMax); },
       "; Calibration (file-only): the raw brake value with the pedal pressed fully.", "32767"},
      {"controls", "wheel_button_start", &readWheelButton<0>,
       "; The wheel button for Start/pause. On the settings menu's Buttons page, Confirm on this row and press the wheel button; none is unmapped.", "none"},
      {"controls", "wheel_button_confirm", &readWheelButton<1>, "; The wheel button for Confirm (the menus' Cross).", "none"},
      {"controls", "wheel_button_back", &readWheelButton<2>, "; The wheel button for Back/cancel (the menus' Triangle).", "none"},
      {"controls", "wheel_button_gear_down", &readWheelButton<3>, "; The wheel button (paddle) for gear down (L1).", "none"},
      {"controls", "wheel_button_gear_up", &readWheelButton<4>, "; The wheel button (paddle) for gear up (R1).", "none"},
      {"controls", "wheel_button_view", &readWheelButton<5>, "; The wheel button for the race's view (Triangle).", "none"},
      {"controls", "wheel_button_look_back", &readWheelButton<6>, "; The wheel button for look back (L2).", "none"},
      {"controls", "wheel_button_square", &readWheelButton<7>, "; The wheel button for Square (the menus' Square).", "none"},
      {"controls", "wheel_button_circle", &readWheelButton<8>, "; The wheel button for Circle (the menus' Circle).", "none"},
  };
}

std::vector<Key> ffbKeys() {
  return {
      {"ffb", "preset",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "preset is custom, direct-drive, direct-drive-soft or direct-drive-firm";
         std::string word = lowerAscii(v);
         // The old arcade-belt names are read as their direct-drive equivalents, so an existing file still loads.
         if (word == "arcade-belt" || word == "arcade" || word == "dd-native") word = "direct-drive";
         if (word == "arcade-belt-safe") word = "direct-drive-soft";
         if (word != "custom" && word != "direct-drive" && word != "direct-drive-soft" && word != "direct-drive-firm") return false;
         s.ffbPreset = word;
         return true;
       },
       "; custom: the component keys below are the torque. direct-drive (the default) is tuned for a ~5 Nm direct-drive base such as the Moza R5;\n"
       "; direct-drive-soft is about two thirds of it (a gentler first run), direct-drive-firm about a quarter more. A named preset sets all of them (the\n"
       "; component keys below are then ignored; set custom to tune them yourself).",
       "direct-drive"},
      {"ffb", "enabled", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "enabled is true or false"; return readBool(v, s.ffb); },
       "; true: the wheel's haptic device is opened and the torque model drives it; false: the wheel turns without force (KAMATA_FFB=off also turns it off).", "true"},
      {"ffb", "gain", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "gain is 0 to 1"; return readFloatIn(v, 0.0, 1.0, s.ffbGain); },
       "; The master trim, 0 to 1, over every component. The preset already sets the strength; use this for a quick taste change.", "1"},
      {"ffb", "device_peak_torque_nm",
       [](const std::string& v, PlayerSettings& s, std::string& why) { why = "device_peak_torque_nm is 1 to 32"; return readFloatIn(v, 1.0, 32.0, s.ffbDevicePeakTorqueNm); },
       "; What full authority produces at the rim, Nm. 5.0 for the 5 Nm direct-drive wheel; measure it (the Moza R5 is sold as 5.5 Nm peak) and keep Pit House from limiting it.", "5.0"},
      {"ffb", "max_torque_nm",
       [](const std::string& v, PlayerSettings& s, std::string& why) { why = "max_torque_nm is 0 to 32"; return readFloatIn(v, 0.0, 32.0, s.ffbMaxTorqueNm); },
       "; The constant force's cap at the rim, Nm: the wheel is never asked for more than this (impacts and texture share it). 5.0 uses a 5 Nm base fully.", "5.0"},
      {"ffb", "sat_invert", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "sat_invert is true or false"; return readBool(v, s.ffbSatInvert); },
       "; true: flip the self-aligning torque (file-only). Set it if the wheel pushes into a slide instead of pulling toward the countersteer.", "false"},
      {"ffb", "wheel_rotation_degrees",
       [](const std::string& v, PlayerSettings& s, std::string& why) { why = "wheel_rotation_degrees is 90 to 1080"; return readFloatIn(v, 90.0, 1080.0, s.ffbWheelRotationDegrees); },
       "; The base's lock-to-lock in degrees (file-only), as set in Pit House. The damper and the friction use it to turn the hand wheel's rate into radians a second.", "270"},
      {"ffb", "sat", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "sat is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbSat = p / 100.0f; return true; },
       "; The self-aligning torque (the front tyres' force), percent: 100 is the model's own, 0 off.", "100"},
      {"ffb", "damping", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "damping is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbDamping = p / 100.0f; return true; },
       "; Damping against the rate the wheel turns at, percent.", "100"},
      {"ffb", "friction", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "friction is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbFriction = p / 100.0f; return true; },
       "; Friction against any steering motion, including at a crawl, percent.", "100"},
      {"ffb", "spring", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "spring is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbSpring = p / 100.0f; return true; },
       "; A centring spring on the wheel itself: strongest at a crawl and fading to a quarter at speed, where the SAT takes over, percent.", "100"},
      {"ffb", "texture", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "texture is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbTexture = p / 100.0f; return true; },
       "; The road and kerb texture (a 40 to 60 Hz rattle from the suspension), percent.", "100"},
      {"ffb", "impact", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "impact is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbImpact = p / 100.0f; return true; },
       "; What a wall, a car or a hard kerb does (a short shake of about an eighth of a second), percent.", "100"},
      {"ffb", "landing", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "landing is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbLanding = p / 100.0f; return true; },
       "; What a hard landing after a jump or a crest does (a heavy shake scaled by the fall), percent.", "100"},
      {"ffb", "engine", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "engine is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbEngine = p / 100.0f; return true; },
       "; The engine's firing vibration, percent (subtle on a direct-drive wheel).", "100"},
      {"ffb", "understeer", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "understeer is 0 to 200 percent"; float p = 0; if (!readFloatIn(v, 0.0, 200.0, p)) return false; s.ffbUndersteer = p / 100.0f; return true; },
       "; How much the wheel goes light and scrubs when the front tyres slide, percent.", "60"},
      {"ffb", "wheel_profile",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "wheel_profile is auto or off";
         const std::string word = lowerAscii(v);
         if (word != "auto" && word != "off") return false;
         s.ffbWheelProfile = word == "auto";
         return true;
       },
       "; auto: a known wheel base (Logitech, Thrustmaster, Fanatec, Moza, Simucube, Simagic and others) sets its own peak torque and rotation, and a gear\n"
       "; or belt drive is calmed (file-only). The Moza R5 keeps the values above. off: device_peak_torque_nm and wheel_rotation_degrees are used as written.",
       "auto"},
      {"ffb", "direction",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "direction is auto, normal or inverted";
         const std::string word = lowerAscii(v);
         if (word == "auto") s.ffbDirection = 0;
         else if (word == "normal") s.ffbDirection = 1;
         else if (word == "inverted") s.ffbDirection = -1;
         else return false;
         return true;
       },
       "; Which way the wheel's motor pushes. auto: a base whose direction is known uses it; any other gets two short, gentle pushes when it is found, with\n"
       "; hands off the rim, and stays limited to 1 Nm if they do not show the way. Set normal or inverted if the wheel pulls away from the centre.",
       "auto"},
      {"ffb", "log", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "log is true or false"; return readBool(v, s.ffbLog); },
       "; true: write kamata_ffb.log beside kamata.log: the wheel as the driver reports it, what Kamata chose for it, a trace of the force and\n"
       "; warnings for known driver quirks. Attach it to a force feedback report. KAMATA_FFB_LOG=1 turns it on for one run.",
       "false"},
  };
}

std::vector<Key> tailKeys() {
  return {
      {"performance", "threads",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "threads is auto or a count from 1 to 64";
         if (lowerAscii(v) == "auto") {
           s.threads = kAutomaticThreads;
           return true;
         }
         std::uint64_t n = 0;
         if (!readCount(v, n) || n == 0 || n > 64) return false;
         s.threads = static_cast<unsigned>(n);
         return true;
       },
       "; The threads that load a race and the menus. auto: as many as this computer's processor runs at once, at most 8; or a count from 1 to 64 (--threads wins over it).", "auto"},
      {"log", "log_file", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "log_file is true or false"; return readBool(v, s.logFile); },
       "; true: Kamata started with no terminal writes what it says to kamata.log beside this file (the last run's is kamata.prev.log).", "true"},
      {"kamata", "settings_shown", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "settings_shown is true or false"; return readBool(v, s.settingsShown); },
       "; true once the settings menu (Select, or F1) has been shown at the first start; set it to false to see it again at the next start.", "false"},
      {"kamata", "check_updates", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "check_updates is true or false"; return readBool(v, s.checkUpdates); },
       "; true: at the start Kamata asks GitHub for the number of the latest release and, when it is newer than this one, asks once whether to open the download page (nothing is downloaded or installed).\n"
       "; false: no connection is made. The environment variable KAMATA_NO_UPDATE_CHECK (any text) also turns it off.", "true"},
      {"kamata", "update_notified", [](const std::string& v, PlayerSettings& s, std::string&) { s.updateNotified = v; return true; },
       "; The release you were last asked about (written by Kamata); you are asked again only for a later one. Empty: none.", ""},
  };
}

// The two [graphics] keys of the textures, apart so that `keys()` stays short.
Key textureFilteringKey() {
  return {"graphics", "texture_filtering", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "texture_filtering is off or on"; return readBool(v, s.textureFiltering); },
          "; on: the world's textures (the course, the sky and the cars) are read with 16x anisotropic filtering over full mipmaps, so that they stay sharp at a distance and along the road (changes at the next race; the HUD and the menus are not touched).\n"
          "; Off: the game's own texture filtering. (--texture-filtering on and --texture-filtering off win over it.)", "on"};
}

Key textureCompressionKey() {
  return {"graphics", "texture_compression", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "texture_compression is off or on"; return readBool(v, s.textureCompression); },
          "; on: the textures of the races, the menus' 3D scenes and the opening are held compressed on the graphics card (BC7, with their transparency kept exact), about half the video memory;\n"
          "; they are compressed on the graphics card at each load, which makes it up to a second longer (changes at the next race). Off: as the game's files have them.\n"
          "; (--texture-compression on and --texture-compression off win over it.)", "on"};
}

const std::vector<Key>& keys() {
  static const std::vector<Key> table = [] {
    std::vector<Key> out = {
      {"game", "disc", [](const std::string& v, PlayerSettings& s, std::string&) { s.disc = v; return true; },
       "; The game's files: a folder of your disc's files or a CHD. Empty: not set up yet; the first start asks for your\n"
       "; Ridge Racer V (USA) CHD, unpacks it into the folder \"disc\" beside kamata.exe and writes disc = disc here.\n"
       "; A relative path is from this file's folder. KAMATA_DISC_FOLDER, KAMATA_DISC_CHD and --disc win over it.",
       ""},
      {"game", "career", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "the career file needs a name"; s.career = v; return !v.empty(); },
       "; Your career (the saves), relative to this file's folder unless a full path is given.", "career.kcar"},
      {"display", "fullscreen", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "fullscreen is true or false"; return readBool(v, s.fullScreen); },
       "; true: the game covers the display (borderless); false: a window of window_size. Alt+Enter or F11 switches while it runs.\n"
       "; --fullscreen, --windowed and --size win over it.",
       "true"},
      fullScreenModeKey(),
      {"display", "window_size",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "window_size is WIDTHxHEIGHT, each 1 to 16384 (for example 1280x720)";
         return readSize(v, s.windowWidth, s.windowHeight);
       },
       "; The window's size when fullscreen is false (--size wins over it).", "1280x720"},
      {"display", "rate",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "rate is " + std::string(kRateProblem);
         return readRate(v, s.rate);
       },
       "; Pictures a second: 0 follows the display's refresh; 60 to 1000 is that many on Kamata's own clock; uncapped draws as fast as the computer goes, with tearing (it needs a system that allows\n"
       "; tearing, else the display's refresh is used). The game runs at 60 ticks a second whatever you choose. --rate wins over it; --rate 0 sets it back.", "0"},
      {"display", "vrr", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "vrr is true or false"; return readBool(v, s.vrr); },
       "; true for a variable-refresh (G-Sync, FreeSync) display: pictures come as fast as the machine draws them, capped at 97 % of the display's top rate so that it stays in its variable-refresh range (--vrr and --no-vrr win over it).", "false"},
      {"display", "adapter", [](const std::string& v, PlayerSettings& s, std::string&) { s.adapter = v; return true; },
       "; The graphics adapter, by its number or part of its name; empty: the best graphics card that can run Kamata, as Windows ranks them; `adapter = Intel` (or its number) picks a specific card, for example the integrated one to save battery (--adapter wins over it; --adapter \"\" is the empty value).", ""},
      {"display", "frame_latency",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "frame_latency is auto, 1 or 2";
         const auto setting = frameLatencySettingNamed(lowerAscii(v));
         if (!setting) return false;
         s.frameLatency = *setting;
         return true;
       },
       "; How many pictures the computer may prepare ahead of the display. auto: 2 under Proton or Wine (the Steam Deck), 1 on Windows. 1: the lowest input latency, the processor waits for the graphics card.\n"
       "; 2: smoother on the Steam Deck, whose graphics clock idles between pictures, at up to one picture more input latency (--frame-latency wins over it).", "auto"},
      {"display", "draw_distance",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "draw_distance is 0 (the game's) to 16";
         std::uint64_t n = 0;
         if (!readCount(v, n) || n > kMaxDrawDistance) return false;
         s.view.drawDistance = static_cast<unsigned>(n);
         return true;
       },
       "; How far the course is drawn, so that its buildings and trees do not appear as you come to them. 0: the game's own (it draws what it listed for the section you are in). 1 to 16: the lists of that many sections on each side of yours are drawn too; more costs more time to draw (--draw-distance N wins over it).", "0"},
      {"display", "extra_chase_camera", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "extra_chase_camera is true or false"; return readBool(v, s.extraChaseCamera); },
       "; true: the race's view button has a third camera, the chase camera from farther back: view from the car, chase camera, far chase camera, view from the car. false: the game's two (changes at the next race;\n"
       "; --extra-chase-camera and --no-extra-chase-camera win over it).", "false"},
      textureFilteringKey(), textureCompressionKey(),
      {"graphics", "ray_shadows", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "ray_shadows is off or on"; return readBool(v, s.rayShadows); },
       "; on: ray-traced sun shadows (needs a graphics card with ray queries; changes at the next race). Off: the game's own shadows alone. (--ray-shadows and --no-ray-shadows win over it.)", "off"},
      {"graphics", "ray_reflections", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "ray_reflections is off or on"; return readBool(v, s.rayReflections); },
       "; on: ray-traced reflections on the cars and the scenery (needs a graphics card with ray queries; changes at the next race). Off: the game's own reflections alone. (--ray-reflections and --no-ray-reflections win over it.)", "off"},
      lightingKey(),
      antiAliasingKey(),
      {"sound", "sound",[](const std::string& v, PlayerSettings& s, std::string& why) { why = "sound is true or false"; return readBool(v, s.sound); },
       "; false: no sound device is opened (--sound and --no-sound win over it).", "true"},
      {"controls", "rumble", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "rumble is true or false"; return readBool(v, s.rumble); },
       "; false: the controller never vibrates (--rumble and --no-rumble win over it).", "true"},
      {"controls", "pad_layout",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "pad_layout is game or analog";
         const auto layout = padLayoutNamed(v);
         if (!layout) return false;
         s.padLayout = *layout;
         return true;
       },
       "; game: a gamepad as the game's DualShock (Cross and Square the pedals, L2 and R2 look back, Triangle the view in a race and back in the menus); analog: the triggers are analog pedals (R2 the throttle, L2 the brake) and Circle looks back (--pad-layout wins over it).",
       "game"},
    };
    for (const Key& key : wheelKeys()) out.push_back(key);
    for (const Key& key : ffbKeys()) out.push_back(key);
    for (const Key& key : tailKeys()) out.push_back(key);
    return out;
  }();
  return table;
}

}  // namespace

std::vector<SchemaKey> schemaKeys() {
  std::vector<SchemaKey> out;
  for (const Key& key : keys()) out.push_back({key.section, key.key, key.defaultValue});
  return out;
}

bool readSettingValue(std::string_view section, std::string_view key, const std::string& value, PlayerSettings& into, std::string& why) {
  for (const Key& known : keys()) {
    if (known.section == section && known.key == key) return known.read(value, into, why);
  }
  why = "no setting [" + std::string(section) + "] " + std::string(key);
  return false;
}

SettingsRead readPlayerSettings(const IniDocument& doc) {
  SettingsRead out;
  for (const IniDocument::Entry& entry : doc.entries()) {
    const Key* known = nullptr;
    for (const Key& key : keys()) {
      if (key.section == entry.section && key.key == entry.key) known = &key;
    }
    if (known == nullptr) {
      out.warnings.push_back({entry.line, "no setting [" + entry.section + "] " + entry.key + ": it is ignored"});
      continue;
    }
    std::string why;
    if (!known->read(entry.value, out.settings, why)) out.problems.push_back({entry.line, why + ", not \"" + entry.value + "\""});
  }
  return out;
}

IniDocument repairedSettings(std::string_view text) {
  std::vector<IniProblem> notSettings;
  IniDocument doc = IniDocument::parse(text, notSettings);
  for (const IniProblem& line : notSettings) doc.commentOut(line.line);
  for (const IniDocument::Entry& entry : doc.entries()) {
    for (const Key& key : keys()) {
      if (key.section != entry.section || key.key != entry.key) continue;
      PlayerSettings scratch;
      std::string why;
      if (!key.read(entry.value, scratch, why)) doc.setValueAt(entry.line, key.defaultValue);   // that line, not the key's last one: a good duplicate keeps its value
    }
  }
  return doc;
}

std::vector<std::string> addMissingSettings(IniDocument& doc) {
  std::vector<std::string> added;
  for (const Key& key : keys()) {
    if (doc.value(key.section, key.key)) continue;
    doc.set(key.section, key.key, key.defaultValue, key.comment);
    added.push_back(std::string(key.key));
  }
  return added;
}

std::string defaultSettingsText() {
  std::string text =
      "; Kamata's settings. The settings menu (Select, or F1) changes these too; edit them by hand while Kamata is closed. A line you delete takes its default again.\n"
      "; A command-line switch wins over the setting it names. Lines starting with ; are comments.\n";
  std::string_view section;
  for (const Key& key : keys()) {
    if (key.section != section) {
      section = key.section;
      text += "\n[" + std::string(section) + "]\n";
    }
    text += std::string(key.comment) + "\n" + std::string(key.key) + " = " + std::string(key.defaultValue) + "\n";
  }
  return text;
}

}  // namespace kamata::host
