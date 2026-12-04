#pragma once
// What the scenery objects read and no code writes (docs/behaviour/scenery-objects.md 1 to 3): the events of the race's table, the skeletons the events' types name, the animations the events name, the wing-beat tracks and
// the game's own words the motion uses. Made by the loader from the disc (`load::loadSceneryData`: the pack and the table are lifted by `assets`) and held beside the state with the other view data
// (`ViewData`); the simulation never reads it.
#include <array>
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "sim/scenery_lamps.h"
#include "sim/scenery_types.h"

namespace kamata::sim {

// One record of the events' table (spec 1.4), as the words say.
struct SceneryEvent {
  std::int32_t courses = 0;                  // word 0: a nibble for each course (sub): the event exists on course `sub` when `(courses >> 4 sub) & 15` is not zero
  std::array<std::int32_t, 8> nodes{};       // words 1 to 8: a ranged event's three ranges [from, to] (words 1 to 6); a timed event's starting node by lap code, at words 1, 3, 5, 7
  std::int32_t type = 0;                     // 0 to 0x13, a type with a row in `kSceneryTypes`
  std::int32_t animation = 0;                // an index into `SceneryData::animations`
  std::array<std::int32_t, 3> lightNodes{};  // words 11 to 13: the node whose light lights the object, on course sub 0, 1, 2
  bool ranged = false;
};

struct ScenerySkeletonBone {
  std::int32_t parent = -1;      // a lower index or -1
  bool translated = false;       // the translation track holds a triple for the bone
  core::Vec4 rest;               // the rest pose's translation
};

struct ScenerySkeleton {
  std::vector<ScenerySkeletonBone> bones;
};

// A rotation track: `frames` frames of `bones` triples of unsigned 16-bit words (x, y, z).
struct SceneryRotations {
  std::uint32_t bones = 0;
  std::uint32_t frames = 0;
  std::vector<std::uint16_t> words;
};

// The translation track: `triples` triples of signed 16-bit words in a frame, times `scale`; bone 0 gets `base` added every frame.
struct SceneryTranslations {
  std::uint32_t triples = 0;
  std::uint32_t frames = 0;
  std::array<float, 3> base{};
  float scale = 0;
  std::vector<std::int16_t> words;
};

struct SceneryAnimation {
  SceneryRotations rotation;
  SceneryTranslations translation;
};

// The words of the executable's data section the motion reads (`0x23AFA8`; the game reads a copy of pi and 2 pi at each place, the loader checked they are equal).
struct SceneryConstants {
  float halfTurn = 0;       // pi
  float fullTurn = 0;       // 2 pi
  float rotorStep = 0;      // 0.62831855
  float downStep = 0;       // 0.015707964
  float upStep = 0;         // 0.10471976
};

// The floats of the executable the objects' positional sound reads (`0x2A1CE0` and `0x2A1DA0`; scenery_sound.h): twelve consecutive words from gp - 0x6CDC. For each sound word the factor the hearing
// scales the volume by and the one it scales the pitch's Doppler step by (where the code loads one: words 1 and 4 have 1.0 as an immediate), and the two volume factors of the helicopter's second voice.
struct ScenerySoundFactors {
  std::array<float, kScenerySoundWordCount> volumeScale{};   // words 0 to 5: gp - 0x6CDC, - 0x6CD4, - 0x6CD0, - 0x6CC8, - 0x6CC0, - 0x6CBC
  std::array<float, kScenerySoundWordCount> pitchRatio{};    // words 0, 2, 3, 5: gp - 0x6CD8, - 0x6CCC, - 0x6CC4, - 0x6CB8 (1.0 for words 1 and 4, the code's)
  float secondStartScale = 0, secondFollowScale = 0;        // gp - 0x6CB4 (the start), gp - 0x6CB0 (each field after)
};

struct SceneryData {
  std::vector<SceneryEvent> events;                    // at most 64; empty: the course has none and the step does nothing
  std::array<ScenerySkeleton, kScenerySkeletonCount> skeletons;   // by `SceneryType::skeleton`; only those the events' types name are filled (a pack's other skeleton entries may be something else)
  std::vector<SceneryAnimation> animations;            // the events' animations, each once
  struct WingBeat {
    SceneryRotations accent, plain;
  };
  std::array<WingBeat, 2> wingBeats;                   // the two sets of beats of `kSceneryWingEntries`
  SceneryConstants constants;
  float angleStart = 0;                                // the shared angle's start value (the executable's word `0x333C1C`)
  SceneryLampTable lamps;                              // the lamps of each type (4.1), made from the executable's words
  SceneryBeacon beacon;                                // the night beacon of the course, `present` false for a course without one (4.4)
  ScenerySoundFactors sound;                           // the positional sound's factors (7)
  [[nodiscard]] bool empty() const { return events.empty(); }
};

}  // namespace kamata::sim
