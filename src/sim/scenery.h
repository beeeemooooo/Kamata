#pragma once
// The scenery objects' pool and its step (docs/behaviour/scenery-objects.md; K3b W6): 64 slots of small animated skeletons (a helicopter, aeroplanes, birds, traffic) that the game's per-course table of events
// starts as car 0 goes round (`0x239740`, `0x239B20`), each moved by keyframes once a field (`0x23A290`, `0x23AFA8`). It is the view side's record, held beside the state (`ViewRun`): no function of the update
// tree reads it, so it is in no hash of the state and no replay changes. It draws from a random stream of its own (the original shares the frame's), seeded at its first step.
// The step needs the data (`SceneryData`) and plain values the caller reads from the state (`SceneryInput`); it knows no address.
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/library_random.h"
#include "core/race_mode.h"
#include "core/vec4.h"
#include "sim/draw_data.h"
#include "sim/draw_select_light.h"
#include "sim/scenery_data.h"

namespace kamata::sim {

inline constexpr std::size_t kSceneryPool = 64;        // the game's slots, and the most events a table can hold (its active flags)
inline constexpr std::size_t kMaxSceneryBoneSlots = 8; // the room an object has for bones (`0x23ABA0`; the skeletons of the data have 1 to 5)

// A bone of an object: the rotation (x, y, z about the axes, radians; the fourth lane is not used), the translation and the world matrix a part is drawn with (the bone's local matrix, applied after its parent's).
struct SceneryBoneState {
  core::Vec4 rotation;
  core::Vec4 translation;
  core::Mat4 world;
};

struct SceneryObject {
  bool alive = false;
  std::int32_t type = 0;
  std::int32_t event = -1;         // the event that started it (the game's +0x56)
  bool ranged = false;             // a ranged object lives while the node is in its ranges; a timed one until its animation ends
  std::int32_t lightNode = 0;      // the node whose light lights it (2.2), for the course the event was started on
  bool lit = false;                // `light` holds what `lightScenery` made of the node (not before the first tick's light, nor for a course with no light)
  SceneryLight light;              // what lights it (2.2): made after the step, for the node it was started with
  std::uint8_t boneCount = 0;      // the skeleton's bones, which part `i` is drawn with (a skeleton of one bone draws every part with bone 0, 2.1)
  std::int32_t animation = 0;      // an index into `SceneryData::animations`
  std::int32_t frame = 0;          // the animation's next frame (the one the next step poses from)
  std::int32_t posedFrame = -1;    // the frame the bones' poses were made from at the last step (-1: not stepped yet); the view tells a loop's wrap from a step on by it
  std::int32_t wingFrame = 0;      // a bird's wing-beat frame
  bool wingPlain = false;          // the beat in play is the set's plain track (else its accented one)
  std::array<SceneryBoneState, kMaxSceneryBoneSlots> bones;
  std::array<std::int32_t, kSceneryLampsMax> blink{};   // each lamp's blink counter (the slot's `+0x1C8`), counting up through its period
  std::uint8_t shownMask = 0;                           // the lamps that show on this field (4.2): bit `k` is lamp `k` of the type's set (`SceneryData::lamps`)
};

// The night beacon's state (4.4): the angle it has turned to and the world matrix of the bone that carries its lamp, which stays as the last field that turned left it.
struct SceneryBeaconState {
  float angle = 0;
  bool turned = false;   // the beacon has turned at least once (before that the game's matrix is zero and the lamp does not show)
  core::Mat4 world;
};

// What the positional sound (`0x2A1DA0`, scenery_sound.h) keeps between fields, which no other code reads: the place each sound word last sounded at (0x1D9C810, 16 bytes a word) and the pitch slide
// words 2 and 3 share (gp - 0x6290; word 2's start clears it, word 3 lowers it). Held with the pool, on the view side; the step itself never touches it (D2038).
struct ScenerySoundMemory {
  std::array<core::Vec4, kScenerySoundWordCount> lastPlaces{};
  std::int32_t slide = 0;
};

struct SceneryPool {
  std::array<SceneryObject, kSceneryPool> objects;
  std::array<bool, kSceneryPool> active{};                  // the game's flag of each event (`0x1D68F60`): started and not stopped
  std::array<std::uint8_t, kSceneryPool> slot{};            // and the slot its object is in
  float angle = 0;                                          // the angle the objects of types 10 and 11 share (`0x333C1C`)
  bool started = false;                                     // the angle and the random stream have been taken from the data and the state
  core::LibraryRandomStream random{0};
  SceneryBeaconState beacon;
  ScenerySoundMemory sound;
};

// What the step reads of the race: car 0's node and lap (`0x1DB2C6C`, `0x1DB2CB4`), the lap threshold (`0x1DBFD0C`), the race mode (`0x1DBFCE0`), the course's sub (the hub's +0x1C, `Race::courseSub`),
// whether the pool is cleared first (3.1), whether the game holds its pads and so the objects (`0x1DC0150`), and the state of the C library's `rand` the stream starts from.
struct SceneryInput {
  std::int32_t node = 0;
  std::int32_t lap = 0;
  std::int32_t lapThreshold = 0;
  core::RaceMode raceMode = core::RaceMode::GrandPrix;
  std::int32_t courseSub = 0;
  bool reset = false;
  bool paused = false;
  std::uint32_t randomState = 0;
};

// The sound calls of the step (scenery-objects.md 7.1): `0x23A290` hands every live object's sound word (`SceneryType::soundWord`, and word 3 after word 2) and its bone 0's world translation to `emit`
// (`0x2A1DA0`) after the object's step, also in a field the game holds the pads; `stop` (`0x2A2398`) is called for the word (and word 3 after word 2) of a timed object whose animation ended (`0x23A290`)
// and of a ranged event that left its ranges (`0x239740`). The reset does not stop. The implementation is the sound's (scenery_sound_stage.h); the step knows no sound.
class ScenerySoundCalls {
 public:
  virtual void emit(std::int32_t word, const core::Vec4& place) = 0;
  virtual void stop(std::int32_t word) = 0;

 protected:
  ScenerySoundCalls() = default;
  ScenerySoundCalls(const ScenerySoundCalls&) = default;
  ScenerySoundCalls& operator=(const ScenerySoundCalls&) = default;
  ~ScenerySoundCalls() = default;
};

// One field of `0x239740`: the reset, then the events in table order (stop, start), then every live object's keyframe step in type order and slot order (each followed by its sound calls on `sounds`),
// then `0x23A968`'s lamps (which show, 4.2) and the beacon's turn (4.4). A course with no events does nothing. Throws `SimFault`
// for race mode 8 (not ported) and for a start on a course sub the event has no light node for (0 to 2: the game would carry the last one it read).
void stepScenery(SceneryPool& pool, const SceneryData& data, const SceneryInput& input, ScenerySoundCalls& sounds);
// The same field with no sound: a run that has none (scenery_sound_stage.h), and the tests of the pictures' side.
void stepScenery(SceneryPool& pool, const SceneryData& data, const SceneryInput& input);

// What lights each live object (2.2): `sceneryLight` of the course's light at the object's node. A course with no light (`nodeCount` 0) leaves the objects unlit. Throws `SimFault` for a node outside the light.
void lightScenery(SceneryPool& pool, const LightData& light);

}  // namespace kamata::sim
