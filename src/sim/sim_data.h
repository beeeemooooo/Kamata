#pragma once
// SimData (docs/behaviour/simstate.md 1.1 and 9): what `sim::step` and `sim::setup` only read. It is made by the loader (K2, from the disc) and, before
// that exists, by the test from the oracle's snapshot (tests/v1/sim_image.h `loadData`). Two races with the same `SimData` and the same inputs give the same
// states. It holds the car's specifications (the car build reads them; so do the steering and the swerve, through the car's ref), the cars' models and bodies,
// the course and the start line, the engine and handling records, the game's constants and tables, and the sound's read-only tables: the loader makes all of
// it (the sound's tables included from K4 Q2, register rows D57 and D618).
//
// A ref to a specification is `index + 1` into `specs` (simstate.md 3.4); the handling record and the engine data a car also points at are parts of its
// specification, and `sim::step` resolves them from the same ref.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "sim/car_body_record.h"
#include "sim/car_model_record.h"
#include "sim/line_up_record.h"
#include "sim/car_spec_record.h"
#include "sim/course_data.h"
#include "sim/car_sound_data.h"
#include "sim/engine_bank.h"
#include "sim/engine_data_record.h"
#include "sim/game_constants.h"
#include "sim/handling_record.h"
#include "sim/pad_data.h"
#include "sim/race.h"
#include "sim/rules_data.h"
#include "sim/sim_fault.h"
#include "sim/sound_ramp_levels.h"
#include "sim/sound_record.h"
#include "sim/sound_stream_data.h"
#include "sim/start_grid_record.h"

namespace kamata::sim {

// The specifications: the game's 15 classes of car (the table at hub +0x37C, which the AI cars take theirs from), then one for each of the two players (a
// record of its own that the hub lists, at hub +0x1B4, 32 bytes an entry: the player's car, as chosen, which the class table does not hold).
inline constexpr std::size_t kClassSpecCount = 15, kPlayerSpecCount = 2, kSpecCount = kClassSpecCount + kPlayerSpecCount;

// The set-up reads some more of the disc's data than the update does (docs/behaviour/setup-and-seed.md 5 and 6): the model block each car of the pool is built
// from (the original reaches it through a table of pointers, one for each car's number), the start line (the block hub +0x370 names), the table of the
// computer drivers' catch-up limits by class, the number of classes the table holds (its first word) and the first byte of the table of time limits.

// The sound's read-only tables: the table of sounds from id 0x1F40, the pan weights
// and the ranges of the course positions a sound asks for (a row of 7 for each of the two directions of the course: the first and second node of the range).
// The sizes (`kSoundEntryCount`, `kSoundGroupCount`, sound_record.h) are the gaps between the tables in the game's memory (assumed); a lookup beyond them is a refusal. The groups a
// request names are made by the loader from the sound banks (`groups` below) and live in the state (`SoundState::groups`), which the set-up fills from them.
inline constexpr std::size_t kSoundPanWeights = 128, kSoundRangeSelectors = 7, kSoundRangeDirections = 2;
struct SoundRange {
  std::int32_t first, second;
};
inline constexpr std::array<std::int16_t, kEngineNumbers> noEngineBanks() {
  std::array<std::int16_t, kEngineNumbers> none{};
  for (std::int16_t& block : none) block = -1;
  return none;
}

// Whether a car sounds and the model and class bytes of its sound record (the bytes +0 to +2 of the 0x90 a car has from 0x1E36820), as the sound loader leaves them.
struct CarSoundIdentity {
  std::uint8_t active = 0, model = 0, carClass = 0;
};

struct SoundData {
  // Whether the run has sound (docs/behaviour/pads.md 6, register row D57); a flag of its own, set by whatever makes the tables (the sound loader, or the V1 test layer from an
  // image, whose data has entries and no groups: the state's groups then come from the image). Without it a request for a sound is no voice: `BoundTree::requestSound` does
  // nothing, so no voice, handle, queue slot or sound event is made, and no draw of the C library's generator is spent on a voice, and the set-up starts no sound.
  bool enabled = false;
  bool hasTable() const { return enabled; }
  // Whether the positional sounds (the cars', the scenery's) run: the run has a table and the cars' constants were loaded (the V1 layer's data has a table and no constants).
  bool hearsPlaces() const;
  std::vector<SoundEntry> entries;
  RampLevels rampLevels{};             // what the countdown raises the sound ramps to (0x299388): the loader's tables, and the options' selectors with the game's defaults (sound_ramp_levels.h)
  std::uint32_t stereo = 1;            // the options' stereo word (gp - 0x6330): the loader reads it from the executable's data (1 there); zero makes the mixer take each voice's two levels as their mean
  StreamOptions streamOptions{};       // the options' levels a run starts the music with (the loader's; the screens of K8 own them in the original)
  std::vector<StreamExtent> streams;  // where the music streams lie (stream id `i + 1` is archive entry `i`): made by the loader; empty for a run with no sound
  std::vector<ClipSource> clips;   // where the clips the entries name lie on the disc (`SoundEntry::firstWord` indexes it): made with the entries by the loader
  // The sound groups the loaded banks make (`SoundState::groups` at the set-up): the table's first records, the rest are zero. Empty for a run with no sound.
  std::vector<SoundGroup> groups;
  // The state of the C library's generator after the loader's draws (`drawSoundClipPicks`, sound_clip_picks.h): where the race's draws go on from in the original, which then
  // makes ten more before its first tick, which the cars' sound makes now (K4 Q3d-2: a run that starts here makes them in its first tick). 0 when the loader made no table.
  std::uint32_t libraryAfterLoad = 0;
  // The cars' engines (docs/behaviour/car-sound.md 4.1): the executable's rows that say which engine a car has, the banks of the engines the race's cars use (in the order the
  // loader made them: a block each) and, for each engine number, the block that holds it (-1: not loaded).
  EngineSoundTables engineSounds;
  std::vector<EngineBank> engineBanks;
  std::array<std::int16_t, kEngineNumbers> engineBankOf = noEngineBanks();
  // The cars' sound records' first bytes (D690: which cars sound and the model and class their engines are picked by; the set-up writes them into `SoundState::carRecords`) and the
  // byte that picks the row of `ranges` (the course group, 0x1E36810; the set-up writes it into `SoundCourse::rangeSelector`).
  std::array<CarSoundIdentity, kEngineCars> carSounds{};
  std::uint8_t rangeSelector = 0;
  std::array<std::uint16_t, kSoundPanWeights> pan{};
  CarSoundData cars;  // the constants of the cars' sound (car_sound_data.h): what the loader reads from the executable
  // The pan weight a level table is asked for (the tree's, the flyover's and the flush's tables take a weight number): a number beyond the table is refused.
  std::uint16_t panWeight(std::uint32_t weight) const {
    if (weight >= pan.size()) throw SimFault("sound: a pan weight beyond the table");
    return pan[weight];
  }
  std::array<SoundRange, kSoundRangeSelectors * kSoundRangeDirections> ranges{};
};

inline bool SoundData::hearsPlaces() const { return hasTable() && cars.loaded != 0; }

struct SimData {
  std::array<CarSpec, kSpecCount> specs;
  std::array<Handling, kSpecCount> handlings;  // the handling record of each specification (its part of the record in the original)
  std::array<EngineData, kSpecCount> engines;  // the engine data of each specification (its part of the record in the original)
  Course course;
  std::array<CarModel, kMaxRaceCars> carModels{};        // the model block of the car with this number (the pool's index)
  std::array<std::uint8_t, kMaxRaceCars> carModelNumbers{};   // the disc model number each `carModels[n]` was loaded from (the grid entry's model, set by `load::loadRaceData` for the cars of the race): what the picture's mesh must name too (D82)
  std::array<CarBody, kMaxRaceCars> carBodies{};          // the body of the car in this pool slot, which is its number (`lineUp` lists the cars in order): what the set-up made once
  RulesData rules;                                        // what the race's rules read: the zones and limits of the course, the finish's voice
  StartGrid startGrid;                                    // the start line: its first node and the slots of the grid
  std::array<LineUpLimits, kClassSpecCount> lineUp;       // the catch-up limits of a computer driver of each class (the duel, Battle Royal and Pac-Man)
  std::int32_t classCount = 0;                            // the first word of the table of classes: how many cars the demo's line-up takes
  std::int32_t introLength = 0;                           // the end frame of the last shot of the race's camera path: how long the race-start flyover is (intro_clock.h; under 30, as in a state no loader made, the flyover never ends)
  // Test options: nothing a menu race sets (the loader leaves them off); the host sets `autodrive` only for the developer's --autodrive (a race nobody plays and nothing records).
  struct Testing {
    bool autodrive = false;  // the oracle's RRV_ORACLE_AUTODRIVE and the developer's --autodrive: the player's car is driven by the autopilot with full throttle in game modes 2 to 4 (PlayerStepWorld::autodrive)
  } testing;
  std::uint8_t timeLimitMinutes = 0;                      // the first byte of the table hub +0x384 names: the minutes of the races that are timed (assumed)
  SoundData sound;
  PadData pad;                                            // the tables of ranges of the control schemes and the vibration patterns (the pad driver reads them)
  std::vector<float> atanTable;                // the game's table of the arctangent (core/atan_table.h): 16,384 floats
  GameConstants constants;
};

// A ref to specification `index` (0 to kSpecCount - 1): class `c` is `specRef(c)`, player `p` is `specRef(kClassSpecCount + p)`. A car also points at parts of
// its specification (its handling record, its engine data); such a ref is the specification's ref with the part in the next byte (the whole is part zero).
enum class SpecPart : std::uint32_t { Whole = 0, Handling = 1, Engine = 2 };
inline constexpr std::uint32_t specRef(std::size_t index) { return static_cast<std::uint32_t>(index) + 1; }
inline constexpr std::uint32_t specPartRef(std::uint32_t specRefOfCar, SpecPart part) { return specRefOfCar | (static_cast<std::uint32_t>(part) << 8); }
inline constexpr std::uint32_t specRefOfPart(std::uint32_t partRef) { return partRef & 0xFFu; }
inline constexpr SpecPart partOfRef(std::uint32_t partRef) { return static_cast<SpecPart>(partRef >> 8); }
inline constexpr bool isSpecRef(std::uint32_t ref) { return 1 <= specRefOfPart(ref) && specRefOfPart(ref) <= kSpecCount; }

// The specification and the handling record a ref names (a ref with or without its part; `isSpecRef` is the precondition).
inline const CarSpec& specOf(const SimData& data, std::uint32_t ref) { return data.specs[specRefOfPart(ref) - 1]; }
inline const EngineData& engineOf(const SimData& data, std::uint32_t ref) { return data.engines[specRefOfPart(ref) - 1]; }
inline const Handling& handlingOf(const SimData& data, std::uint32_t ref) { return data.handlings[specRefOfPart(ref) - 1]; }

}  // namespace kamata::sim
