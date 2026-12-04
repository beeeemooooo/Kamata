#pragma once
// The types of scenery object (docs/behaviour/scenery-objects.md 2.1): what the game's start function `0x239B20` binds for each (the skeleton of the pack it plays), `0x23A290` draws (the part set's first part and
// how many, the texture chain, the environment pass) and `0x23AFA8` moves (the extra motion). The numbers are the code's immediates; the names are guesses from the data (assumed).
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::sim {

inline constexpr std::size_t kSceneryTypeCount = 0x14;   // the types the code names: 0 to 0x13
inline constexpr std::size_t kScenerySkeletonCount = 5;  // the pack's skeleton entries 0x14 to 0x1D, two each (hierarchy, rest pose)
inline constexpr std::uint32_t kScenerySkeletonFirstEntry = 0x14;
inline constexpr std::size_t kSceneryRotorBones = 3;     // the skeleton of the type with rotors: the body and the two rotors

// The positional sound's words (scenery-objects.md 7.2; `0x2A1CE0` has six cases): word 2 is always followed by word 3 (`0x23A290` and `0x239740` call each word twice for the types with two voices),
// word 4 is named by no type and returns at once, word 5 is the birds' one-shot.
inline constexpr std::size_t kScenerySoundWordCount = 6;
inline constexpr std::int32_t kSceneryRotorsWord = 0, kSceneryTwoVoicesWord = 2, kScenerySecondVoiceWord = 3, kSceneryUnusedWord = 4, kSceneryOneShotWord = 5;

enum class SceneryMotion : std::uint8_t {
  None,
  Rotors,      // type 0: bones 1 and 2 spin (3.4)
  WingsFirst,  // type 2: a wing beat picked from the first set of tracks (entries 0x52 and 0x50)
  WingsSecond, // type 9: from the second (entries 0x142 and 0x144)
  AngleDown,   // type 10: bone 0 turns by the shared angle, which falls
  AngleUp,     // type 11: the same angle, which grows
};

struct SceneryType {
  std::uint8_t skeleton = 0;     // index into the five skeletons: its hierarchy is pack entry `kScenerySkeletonFirstEntry + 2 skeleton`
  std::uint8_t parts = 0;        // how many parts of the part set the object draws; 0 means the type has no start in the game (0xE to 0x11) and no object has it
  std::uint8_t firstPart = 0;    // the first of them, in entry 0's part set
  std::uint8_t texture = 0;      // the pack entry of the type's texture chain
  bool environment = false;      // drawn again with the environment (sky) pass
  SceneryMotion motion = SceneryMotion::None;
  std::int8_t soundWord = -1;    // the slot's sound word (+0x50, `0x239B20`; -1 for none): what `0x23A290` hands the positional sound `0x2A1DA0` (scenery_sound.h; word 2 sounds word 3 too)

  [[nodiscard]] constexpr bool exists() const { return parts != 0; }
};

// The pack entries of the wing beats: for each of the two sets the track the accented beats take and the plain one (3.4).
struct SceneryWingEntries {
  std::uint16_t accent = 0;
  std::uint16_t plain = 0;
};
inline constexpr std::array<SceneryWingEntries, 2> kSceneryWingEntries = {{{0x52, 0x50}, {0x142, 0x144}}};

// The wing beat's pick: `rand() % 15` is an accented beat for these indexes of the list (3.4), a plain one for the others.
inline constexpr std::size_t kSceneryWingPicks = 15;
inline constexpr std::array<std::array<bool, kSceneryWingPicks>, 2> kSceneryWingAccented = {{
    {true, false, false, false, true, false, false, false, true, false, false, false, false, false, false},
    {false, false, false, true, false, false, false, true, false, false, false, true, false, false, false}}};

inline constexpr std::array<SceneryType, kSceneryTypeCount> kSceneryTypes = {{
    /* 0 helicopter  */ {0, 3, 0x00, 1, true, SceneryMotion::Rotors, 0},
    /* 1 aeroplane   */ {1, 4, 0x06, 2, true, SceneryMotion::None, 1},
    /* 2 bird        */ {2, 5, 0x0B, 3, false, SceneryMotion::WingsFirst, 5},
    /* 3             */ {3, 1, 0x10, 4, true, SceneryMotion::None, 2},
    /* 4             */ {3, 3, 0x11, 5, true, SceneryMotion::None, 2},
    /* 5             */ {3, 1, 0x14, 6, true, SceneryMotion::None},
    /* 6             */ {3, 1, 0x15, 7, true, SceneryMotion::None},
    /* 7             */ {3, 1, 0x16, 8, true, SceneryMotion::None},
    /* 8             */ {3, 1, 0x17, 9, true, SceneryMotion::None},
    /* 9 bird        */ {4, 5, 0x19, 10, false, SceneryMotion::WingsSecond},
    /* 10            */ {3, 1, 0x1E, 0xE, true, SceneryMotion::AngleDown},
    /* 11            */ {3, 1, 0x1F, 0xD, true, SceneryMotion::AngleUp},
    /* 12            */ {3, 1, 0x20, 0xB, true, SceneryMotion::None},
    /* 13            */ {3, 1, 0x21, 0xC, true, SceneryMotion::None},
    /* 0xE to 0x11: no start */ {}, {}, {}, {},
    /* 0x12          */ {3, 1, 0x46, 9, true, SceneryMotion::None},
    /* 0x13 aeroplane (night) */ {1, 4, 0x47, 0x13, true, SceneryMotion::None, 1},
}};

// The most parts any type draws (the view's room for them is checked against it).
constexpr std::uint8_t mostSceneryParts() {
  std::uint8_t most = 0;
  for (const SceneryType& type : kSceneryTypes) most = type.parts > most ? type.parts : most;
  return most;
}

}  // namespace kamata::sim
