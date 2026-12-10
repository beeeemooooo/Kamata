#include "host/wheel_profile.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace kamata::host {

namespace {

// The base `FfbTuning`'s components were tuned on: a ~5 Nm direct-drive wheel.
constexpr float kReferencePeakNm = 5.0f;

constexpr std::uint16_t kLogitech = 0x046D;
constexpr std::uint16_t kThrustmaster = 0x044F;
constexpr std::uint16_t kFanatec = 0x0EB7;
constexpr std::uint16_t kMoza = 0x346E;

// The name as lower-case words (letters and digits; everything else separates), so "MOZA R5 Base" is moza, r5, base
// and a model code cannot match inside another word.
std::vector<std::string> wordsOf(std::string_view name) {
  std::vector<std::string> words;
  std::string word;
  for (const char c : name) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (std::isalnum(u) != 0) {
      word.push_back(static_cast<char>(std::tolower(u)));
    } else if (!word.empty()) {
      words.push_back(word);
      word.clear();
    }
  }
  if (!word.empty()) words.push_back(word);
  return words;
}

struct Name {
  std::vector<std::string> words;
  bool has(std::string_view word) const { return std::find(words.begin(), words.end(), word) != words.end(); }
  bool hasAny(std::initializer_list<std::string_view> list) const {
    return std::any_of(list.begin(), list.end(), [&](std::string_view w) { return has(w); });
  }
  // Two words one after the other ("csl elite", "la prima").
  bool hasPair(std::string_view first, std::string_view second) const {
    for (std::size_t i = 0; i + 1 < words.size(); ++i)
      if (words[i] == first && words[i + 1] == second) return true;
    return false;
  }
};

WheelProfile make(const char* label, WheelDrive drive, float peakNm, float rotation, int sign = 0) {
  WheelProfile p;
  p.label = label;
  p.known = true;
  p.drive = drive;
  p.peakTorqueNm = peakNm;
  p.rotationDegrees = rotation;
  p.sign = sign;
  return p;
}

WheelProfile moza(const Name& n) {
  // The R5 is the base the defaults were made on: the ini's peak and rotation are its own, and its sign was measured
  // (a positive SDL level turns its axis negative; RRV-arcade/FFB-PROBE.md).
  if (n.has("r5")) return make("Moza R5", WheelDrive::DirectDrive, 0.0f, 0.0f, -1);
  if (n.has("r3")) return make("Moza R3", WheelDrive::DirectDrive, 4.0f, 900.0f);
  if (n.has("r9")) return make("Moza R9", WheelDrive::DirectDrive, 9.0f, 900.0f);
  if (n.has("r12")) return make("Moza R12", WheelDrive::DirectDrive, 12.0f, 900.0f);
  if (n.has("r16")) return make("Moza R16", WheelDrive::DirectDrive, 16.0f, 900.0f);
  return make("Moza direct drive", WheelDrive::DirectDrive, 21.0f, 900.0f);   // an unnamed one: the largest base's peak
}

WheelProfile logitech(const Name& n) {
  if (n.has("pro") && n.hasAny({"g", "racing"})) return make("Logitech G PRO", WheelDrive::DirectDrive, 11.0f, 1080.0f);
  return make("Logitech gear drive", WheelDrive::Gear, 2.5f, 900.0f);   // G25..G923, Driving Force: about 2.2 Nm
}

WheelProfile thrustmaster(const Name& n) {
  if (n.has("t818")) return make("Thrustmaster T818", WheelDrive::DirectDrive, 10.0f, 1080.0f);
  if (n.hasAny({"t150", "t150rs", "tmx", "t128", "t80"})) return make("Thrustmaster T150 class", WheelDrive::Gear, 2.5f, 1080.0f);
  if (n.has("t248")) return make("Thrustmaster T248", WheelDrive::Belt, 3.5f, 900.0f);
  if (n.hasAny({"tspc", "tsxw", "tgt", "tgt2"}) || n.hasPair("ts", "pc") || n.hasPair("ts", "xw") || n.hasPair("t", "gt")) {
    return make("Thrustmaster TS/T-GT", WheelDrive::Belt, 6.0f, 1080.0f);
  }
  return make("Thrustmaster belt drive", WheelDrive::Belt, 4.0f, 1080.0f);   // T300, TX, T500
}

WheelProfile fanatec(const Name& n) {
  if (n.has("dd2")) return make("Fanatec DD2", WheelDrive::DirectDrive, 25.0f, 1080.0f);
  if (n.has("dd1")) return make("Fanatec DD1", WheelDrive::DirectDrive, 20.0f, 1080.0f);
  if (n.hasPair("csl", "elite")) return make("Fanatec CSL Elite", WheelDrive::Belt, 6.0f, 1080.0f);
  if (n.has("clubsport") && !n.has("dd")) return make("Fanatec ClubSport belt", WheelDrive::Belt, 8.0f, 1080.0f);
  return make("Fanatec direct drive", WheelDrive::DirectDrive, 8.0f, 1080.0f);   // CSL DD and GT DD Pro with the boost kit
}

// The bases whose vendor id is shared with other devices (a microcontroller maker's) are known by name only.
WheelProfile byNameOnly(const Name& n) {
  if (n.has("simucube")) {
    if (n.has("sport")) return make("Simucube 2 Sport", WheelDrive::DirectDrive, 17.0f, 900.0f);
    if (n.has("pro")) return make("Simucube 2 Pro", WheelDrive::DirectDrive, 25.0f, 900.0f);
    return make("Simucube", WheelDrive::DirectDrive, 32.0f, 900.0f);
  }
  if (n.has("simagic")) {
    if (n.has("mini")) return make("Simagic Alpha Mini", WheelDrive::DirectDrive, 10.0f, 900.0f);
    return make("Simagic", WheelDrive::DirectDrive, 23.0f, 900.0f);
  }
  if (n.has("asetek")) {
    if (n.hasPair("la", "prima")) return make("Asetek La Prima", WheelDrive::DirectDrive, 12.0f, 900.0f);
    if (n.has("forte")) return make("Asetek Forte", WheelDrive::DirectDrive, 18.0f, 900.0f);
    return make("Asetek", WheelDrive::DirectDrive, 27.0f, 900.0f);
  }
  if (n.has("vrs") || n.has("directforce")) return make("VRS DirectForce", WheelDrive::DirectDrive, 20.0f, 900.0f);
  if (n.has("cammus")) {
    if (n.has("c5")) return make("Cammus C5", WheelDrive::DirectDrive, 5.0f, 900.0f);
    if (n.has("c12")) return make("Cammus C12", WheelDrive::DirectDrive, 12.0f, 900.0f);
    return make("Cammus", WheelDrive::DirectDrive, 15.0f, 900.0f);
  }
  return {};
}

}  // namespace

WheelProfile wheelProfileOf(std::uint16_t vendor, std::uint16_t /*product*/, std::string_view name) {
  const Name n{wordsOf(name)};
  if (vendor == kMoza || n.has("moza")) return moza(n);
  if (vendor == kLogitech || n.has("logitech")) return logitech(n);
  if (vendor == kThrustmaster || n.has("thrustmaster")) return thrustmaster(n);
  if (vendor == kFanatec || n.has("fanatec")) return fanatec(n);
  return byNameOnly(n);
}

FfbTuning tuningForWheel(const FfbTuning& base, const WheelProfile& profile) {
  if (!profile.known) return base;
  FfbTuning f = base;
  if (profile.peakTorqueNm > 0.0f) f.devicePeakTorqueNm = profile.peakTorqueNm;
  if (profile.rotationDegrees > 0.0f) f.wheelRotationDegrees = profile.rotationDegrees;
  f.maxTorqueNm = std::min(f.maxTorqueNm, f.devicePeakTorqueNm);

  // A weaker base keeps the balance: every Nm component shrinks with it, so the SAT is the same share of the wheel's
  // authority as on the reference. A stronger one keeps the reference's Nm (the player raises `max_torque_nm`).
  const float scale = std::min(1.0f, f.devicePeakTorqueNm / kReferencePeakNm);
  f.satNm *= scale;
  f.dampingNm *= scale;
  f.springNm *= scale;
  f.impactNm *= scale;
  f.landingNm *= scale;
  f.engineNm *= scale;
  f.textureNm *= scale;
  f.kerbNm *= scale;

  switch (profile.drive) {
    case WheelDrive::DirectDrive:
      break;
    case WheelDrive::Belt:   // the belt has its own friction and smooths the steps itself
      f.frictionNm = 0.0f;
      f.smoothingHz = std::min(f.smoothingHz, 25.0f);
      break;
    case WheelDrive::Gear:   // gears rattle on a fast sine and notch on small steps: no engine, a quieter road
      f.frictionNm = 0.0f;
      f.dampingNm *= 0.6f;
      f.engineNm = 0.0f;
      f.smoothingHz = std::min(f.smoothingHz, 20.0f);
      f.textureThreshold = std::max(f.textureThreshold, 0.25f);
      break;
  }
  return f;
}

FfbTuning tuningForUnknownDirection(const FfbTuning& tuning) {
  FfbTuning f = tuning;
  f.maxTorqueNm = std::min(f.maxTorqueNm, kUnknownDirectionTorqueNm);
  return f;
}

int directionSignFromTest(int positiveMove, int negativeMove, int threshold, bool invertSteering) {
  const int need = std::max(threshold, 1);
  if (positiveMove > -need && positiveMove < need) return 0;
  if (negativeMove > -need && negativeMove < need) return 0;
  if ((positiveMove > 0) == (negativeMove > 0)) return 0;   // both the same way: something else moved it
  const int sign = positiveMove > 0 ? 1 : -1;
  return invertSteering ? -sign : sign;
}

}  // namespace kamata::host
