#include "assets/cinematic_character_shots.h"

#include <cmath>
#include <string>

namespace kamata::assets {
namespace {

// {character, animation, keyAnimation, extraPassesOff, shadow, hideLaterAt, carA, carB}: the immediates of `0x234300`'s cases (the `+0xA740` stored, the section of `0x231EA0`'s set less 0x1A, `0x231E20`, the store of
// `0x334ED4` to `+0xA774`, the car records' `+0xA740`) and of `0x235BA8` (shot 2 at the counter 0x37, shot 4 at 0x31).
constexpr CharacterShotRule kNone{};
constexpr CharacterShotRule character(std::uint8_t animation, std::int8_t keyAnimation, bool shadow = false, bool extraPassesOff = false, std::uint16_t hideLaterAt = 0) {
  return {true, animation, keyAnimation, extraPassesOff, shadow, hideLaterAt, -1, -1};
}
constexpr CharacterShotRule cars(std::int8_t a, std::int8_t b = -1) { return {false, 0, -1, false, false, 0, a, b}; }

constexpr std::array<CharacterShotRule, kCinematicShotSlots> kRules = {{
    kNone,                              // 0
    kNone,                              // 1
    character(1, 0, false, true, 0x37), // 2
    character(2, 1),                    // 3
    character(3, -1, true, false, 0x31),// 4
    character(4, 2),                    // 5
    kNone,                              // 6
    cars(0),                            // 7
    character(5, 2),                    // 8
    cars(1, 2),                         // 9
    kNone,                              // 10
    cars(3),                            // 11
    character(6, 3),                    // 12
    cars(4),                            // 13
    character(7, -1),                   // 14
    kNone,                              // 15
    cars(5, 6),                         // 16
    character(8, -1, true),             // 17
    character(9, 4),                    // 18
    character(10, 5, false, true),      // 19
    kNone,                              // 20
    kNone,                              // 21
    cars(7),                            // 22
    character(11, -1),                  // 23
    kNone,                              // 24
    cars(8),                            // 25
    cars(9, 10),                        // 26
    kNone,                              // 27
    cars(11, 12),                       // 28
    character(12, 6),                   // 29
    character(13, -1, true),            // 30
    character(14, 2),                   // 31
    kNone,                              // 32
    kNone,                              // 33
    character(15, -1),                  // 34
    character(16, 7),                   // 35
    cars(13),                           // 36
    character(17, 8),                   // 37
    character(18, 9, true),             // 38
    kNone,                              // 39
}};

constexpr std::uint32_t kMaxSections = 26;   // the 22 morph targets and the vertex-animation sets of the pack's sections 4 to 25 that a phase table names

core::Status readMask(ImageReader& reader, std::uint32_t at, std::array<std::uint16_t, kCharacterShotParts>& out) {
  for (std::uint32_t i = 0; i < kCharacterShotParts; ++i) {
    out[i] = reader.u16(at + 2 * i);
    if (reader.status().ok() && out[i] > 1) return core::failed("a part's hide word at 0x" + std::to_string(at + 2 * i) + " is not 0 or 1");
  }
  return reader.status();
}

core::Status readPhases(ImageReader& reader, std::uint32_t at, std::array<std::int32_t, kCharacterPhaseWords>& out) {
  for (std::uint32_t i = 0; i < kCharacterPhaseWords; ++i) out[i] = reader.s32(at + 4 * i);
  if (!reader.status().ok()) return reader.status();
  std::uint32_t end = 0;
  while (end < 8 && out[end] >= 0) ++end;
  if (end == 0 || end == 8) return core::failed("a phase table has no limit list ending in -1");
  for (std::uint32_t i = 1; i < end; ++i) {
    if (out[i] <= out[i - 1]) return core::failed("a phase table's limits do not rise");
  }
  for (std::uint32_t i = 8; i < kCharacterPhaseWords; ++i) {
    if (out[i] < 0 || out[i] >= static_cast<std::int32_t>(kMaxSections)) return core::failed("a phase table names a section past the vertex animations");
  }
  return core::done();
}

}  // namespace

const CharacterShotRule& characterShotRule(std::uint32_t shot) { return shot < kRules.size() ? kRules[shot] : kNone; }

core::Outcome<CinematicCharacterShots> readCinematicCharacterShots(const ExecutableImage& image, const ReleaseInfo& release) {
  using Result = core::Outcome<CinematicCharacterShots>;
  CinematicCharacterShots out;
  ImageReader reader(image);
  for (std::uint32_t shot = 0; shot < kCinematicShotSlots; ++shot) {
    if (!kRules[shot].character) continue;
    const CinematicCharacterShotWords& words = release.cinematic.characterShots[shot];
    CharacterShotTables& t = out.shots[shot];
    const std::string what = "shot " + std::to_string(shot) + ": ";
    if (words.hide == 0) return Result::failure(what + "the release names no hide table");
    t.present = true;
    if (const core::Status s = readMask(reader, words.hide, t.hide); !s.ok()) return Result::failure(what + s.error);
    if (words.hideLater != 0) {
      if (const core::Status s = readMask(reader, words.hideLater, t.hideLater); !s.ok()) return Result::failure(what + s.error);
    }
    if ((words.hideLater != 0) != (kRules[shot].hideLaterAt != 0)) return Result::failure(what + "the release's second hide table and the rule's tick disagree");
    const float scale[3] = {16.0f, -16.0f, -16.0f};
    for (std::uint32_t axis = 0; axis < 3; ++axis) {
      const float stored = words.placement[axis] == 0 ? 0.0f : reader.f32(words.placement[axis]);
      if (!std::isfinite(stored)) return Result::failure(what + "a placement word is not finite");
      t.placement[axis] = stored * scale[axis];
    }
    if (words.light != 0) {
      t.hasLight = true;
      for (std::uint32_t i = 0; i < kCharacterLightWords; ++i) {
        t.light[i] = reader.f32(words.light + 4 * i);
        if (reader.status().ok() && !std::isfinite(t.light[i])) return Result::failure(what + "a light word is not finite");
      }
    }
    if (words.phases != 0) {
      t.hasPhases = true;
      if (const core::Status s = readPhases(reader, words.phases, t.phases); !s.ok()) return Result::failure(what + s.error);
    }
    if (!reader.status().ok()) return Result::failure(what + reader.status().error);
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::assets
