#pragma once
// The positional sound of the scenery objects (docs/behaviour/scenery-objects.md 7): the helicopter's rotors, the monorail, the aeroplanes and the birds' one-shot. The scenery's draw `0x23A290` hands each live
// object's sound word (`SceneryType::soundWord`) and place to `0x2A1DA0` after the object's step, and `0x2A2398` fades a word's voice out when the object goes (a timed object's end, a ranged event that leaves its
// ranges). The word names a sound group, the two factors of the hearing and a fading handle (`0x2A1CE0`); the voices are faded and stopped by `stepFadingHandles` (0x2A2308) in the cars' sound of the next tick.
// Each function is the body of one of the original's, in its order, over the sound tables (`SoundTables`) and values; the caller (scenery_sound_stage.cpp) gives the tables, the listener and the services.
// The roles are assumed from the arithmetic.
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/convert.h"
#include "core/library_random.h"
#include "core/vec4.h"
#include "sim/car_sound_data.h"
#include "sim/car_sound_handles.h"
#include "sim/scenery.h"
#include "sim/scenery_data.h"
#include "sim/sound_heard.h"
#include "sim/sound_master.h"
#include "sim/sound_mode.h"
#include "sim/sound_space.h"
#include "sim/sound_start_stage.h"
#include "sim/voice_api.h"

namespace kamata::sim {

// 0x2A1CE0's cases (its jump table at 0x32F2A0, in word order): the sound group, and the fading handle the word's voice is kept by (`car_handle::fading`, in the order 0x2A2308 steps them: gp - 0x5A00, - 0x59F8,
// - 0x59F0, - 0x59E8, - 0x59E0), -1 for none (word 5, a one-shot) and for word 4, whose handle gp - 0x59D8 no other code names and which `emitScenerySound` returns on before it is used.
struct ScenerySoundCase {
  std::int32_t group;
  std::int32_t fading;
};
inline constexpr std::array<ScenerySoundCase, kScenerySoundWordCount> kScenerySoundCases = {{{0xC8, 0}, {0xCB, 2}, {0xD2, 3}, {0xD3, 4}, {0xCC, -1}, {0xC9, -1}}};
inline constexpr std::int32_t kScenerySecondGroup = 0xD1;      // word 0's second voice, on the fading handle 1 (gp - 0x59F8)
inline constexpr std::size_t kScenerySecondFading = 1;
inline constexpr std::uint32_t kSceneryOneShotOdds = 0x6E5;    // word 5 sounds when `rand() % 0x6E5` is 0
inline constexpr float kSceneryPlaceScale = 0.0625f;           // the object's place (1/16 world units) to the listener's units (`0x2CA480` with 0x3D80 << 16)
inline constexpr float kSceneryJump = 9.25f;                   // a place farther than this from the last is a jump: the voice is left this field (0x4114 << 16)
inline constexpr std::int32_t kSceneryReverbCeiling = 0x7FFF, kSceneryReverbBase = 0x87FF;
inline constexpr float kSceneryRiseHeight = 90.0f, kSceneryRiseSpan = 600.0f;   // words 2 and 3: the pitch falls by 600/90 a unit below 90 units of height (0x42B4 and 0x4416 << 16)
inline constexpr std::int32_t kScenerySlideFloor = -0x4FF;     // word 3 lowers the slide by one a field down to this

// What 0x2A1DA0 reads besides the tables: the cars' sound constants (the hearing's, the pitch steps, the volume cap, and the still vector 0x312280 that is the source's velocity), the factors
// (`ScenerySoundFactors`), the sound's mode byte (0x1E37440), the first listener's flag (0x1E37360: the effects hear it when 1), place and velocity (0x1E37370, 0x1E373A0) and the angle the hearing
// turns by (0x1E37394), and the course's first reverb depth (gp - 0x5620, `NodeReverb::first`, which the cars' sound wrote this tick).
struct ScenerySoundWorld {
  const CarSoundData& cars;
  const ScenerySoundFactors& factors;
  std::int8_t soundMode;
  bool listenerOn;
  HearingEnd listener;
  float listenerAngle;
  std::int32_t reverb;
};

namespace scenery_sound_detail {

inline HandleRef handleOf(std::int32_t fading) { return fading < 0 ? HandleRef{0} : car_handle::fading(static_cast<std::size_t>(fading)); }

inline bool mirrorsPan(std::int32_t word) { return word == 1 || word == kSceneryTwoVoicesWord || word == kScenerySecondVoiceWord; }

inline bool risesWithHeight(std::int32_t word) { return word == kSceneryTwoVoicesWord || word == kScenerySecondVoiceWord; }

// 0x29C5E0: the distance from `a` to `b`, the differences taken as `b - a`, their squares summed x and y, then z, and the instruction's root (its call of `sqrtf` for a NaN, which a sum of squares of
// finite places never is, is not taken).
inline float distanceBetween(const core::Vec4& a, const core::Vec4& b) {
  const float x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
  return core::squareRootInstruction((x * x + y * y) + z * z);
}

// The volume scaled down by the course's reverb: the depth (to 0x7FFF) taken from 0x87FF, at most 0x7FFF, times the volume, the low word shifted down by 15.
inline std::int32_t underReverb(std::int32_t volume, std::int32_t reverb) {
  std::int32_t share = reverb > kSceneryReverbCeiling ? kSceneryReverbCeiling : reverb;
  share = kSceneryReverbBase - share;
  if (share > kSceneryReverbCeiling) share = kSceneryReverbCeiling;
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(share * volume) >> 15);
}

// Words 2 and 3: the group's base pitch lowered by 600/90 for each unit of height under 90 (the height is the place's y, negated, from 0 to 90), then moved by the slide.
inline std::int32_t risingPitch(std::uint16_t basePitch, float y, std::int32_t slide) {
  const float height = -y;
  float clamped = 0.0f;
  if (kSceneryRiseHeight < height) clamped = kSceneryRiseHeight;
  else if (0.0f < height) clamped = height;
  const float rate = kSceneryRiseSpan / kSceneryRiseHeight;
  const std::int32_t step = core::softFloatToInt32(-(kSceneryRiseHeight - clamped) * rate);
  return addPitchSteps(static_cast<std::uint32_t>(addPitchSteps(basePitch, step)), slide);
}

// 0x2A1DA0's start of a word whose voice does not play (or of word 5): its group heard from `source` (0x2A1AC0), started on `handle` (0x2963F0, the flag 1 for no handle), word 2's slide cleared,
// the place kept as the word's last, the handle's fade cleared; word 0 also starts its second group on the second handle.
template <SoundTables Tables, class Start>
void startSceneryVoice(Tables& tables, ScenerySoundMemory& memory, const ScenerySoundWorld& world, std::int32_t word, HandleRef handle, const HearingEnd& source, Start start) {
  const auto index = static_cast<std::size_t>(word);
  const ScenerySoundCase& sound = kScenerySoundCases[index];
  const CarSoundData& cars = world.cars;
  const HeardStart heard = heardStart(groupBasePitch(tables, sound.group), 0xFFFFu, mirrorsPan(word), world.listener, source, world.listenerAngle, world.factors.pitchRatio[index],
                                      world.factors.volumeScale[index], cars.volumeCap, cars.hearing, cars.pitchSteps);
  start(sound.group, heard.pitch, heard.volume, heard.pan, handle == 0 ? 1 : 0, handle, 0);
  if (word == kSceneryTwoVoicesWord) memory.slide = 0;
  memory.lastPlaces[index] = source.position;
  if (handle != 0) tables.handle(handle).word &= kFadeMask;
  if (word != kSceneryRotorsWord) return;
  const HandleRef second = car_handle::fading(kScenerySecondFading);
  const HeardStart heardSecond = heardStart(groupBasePitch(tables, kScenerySecondGroup), 0xFFFFu, false, world.listener, source, world.listenerAngle, world.factors.pitchRatio[index],
                                            world.factors.secondStartScale, cars.volumeCap, cars.hearing, cars.pitchSteps);
  start(kScenerySecondGroup, heardSecond.pitch, heardSecond.volume, heardSecond.pan, 0, second, 0);
  tables.handle(second).word &= kFadeMask;
}

// 0x2A1DA0's follow of a word whose voice plays: left this field when the place jumped more than 9.25 from the last (the last place moves either way); else its pitch, volume and pan heard again
// (0x2A1C08), the pan mirrored for words 1 to 3, the volume lowered by the course's reverb, words 2 and 3 pitched by height and the slide (word 3 lowering it), set on the handle (0x296E40, 0x296A30);
// word 0's second voice is heard from the first's lowered volume and lowered again.
template <SoundTables Tables, class Random, class PanTable>
void followSceneryVoice(Tables& tables, ScenerySoundMemory& memory, const ScenerySoundWorld& world, std::int32_t word, HandleRef handle, const HearingEnd& source, Random& random, PanTable panTable) {
  const auto index = static_cast<std::size_t>(word);
  const ScenerySoundCase& sound = kScenerySoundCases[index];
  const CarSoundData& cars = world.cars;
  core::Vec4& last = memory.lastPlaces[index];
  const float moved = distanceBetween(source.position, last);
  last = source.position;
  if (kSceneryJump < moved) return;
  const bool splitMode = world.soundMode == kSoundModeReplay;
  const HeardWords heard = hearWords(world.listener, source, world.listenerAngle, world.factors.pitchRatio[index], world.factors.volumeScale[index], groupBasePitch(tables, sound.group), 0xFFFF,
                                     cars.volumeCap, cars.hearing, cars.pitchSteps);
  std::int32_t pan = heard.pan;
  if (mirrorsPan(word) && pan >= 0x80) pan = 0xFF - pan;
  const std::int32_t volume = underReverb(*heard.volume, world.reverb);
  std::int32_t pitch = *heard.pitch;
  if (risesWithHeight(word)) {
    pitch = risingPitch(groupBasePitch(tables, sound.group), source.position.y, memory.slide);
    if (word == kScenerySecondVoiceWord && memory.slide >= kScenerySlideFloor) memory.slide -= 1;
  }
  setHandlePitchAndVolume(tables, handle, static_cast<std::uint16_t>(pitch), static_cast<std::uint16_t>(volume), panTable);
  setHandlePan(tables, handle, pan, splitMode, random, panTable);
  if (word != kSceneryRotorsWord) return;
  const HandleRef second = car_handle::fading(kScenerySecondFading);
  const HeardWords heardSecond = hearWords(world.listener, source, world.listenerAngle, world.factors.pitchRatio[index], world.factors.secondFollowScale, groupBasePitch(tables, kScenerySecondGroup),
                                           volume, cars.volumeCap, cars.hearing, cars.pitchSteps);
  setHandlePitchAndVolume(tables, second, static_cast<std::uint16_t>(*heardSecond.pitch), static_cast<std::uint16_t>(underReverb(*heardSecond.volume, world.reverb)), panTable);
  setHandlePan(tables, second, heardSecond.pan, splitMode, random, panTable);
}

}  // namespace scenery_sound_detail

// 0x2A1DA0: the sound of word `word` for an object at `place` (its bone 0's world translation). Nothing in the mode 0xFF (the race's sound ended) or 3 (the music player room's demo), nor for a word outside 0 to 5 or word 4. Word 5 sounds
// once in 0x6E5 fields (`sceneryRandom`, the scenery's own stream: the original's draw is from the frame's `rand`, shared with the wing beats, D2038). Then, for the first listener when it is on, a word whose
// voice is not playing (or word 5) starts (`startSceneryVoice`) and one whose voice plays is followed (`followSceneryVoice`). `start` is 0x2963F0 (`startSound` over the tables), `random` the generator a
// voice start and a pan move draw from, `panTable` the pan weights.
template <SoundTables Tables, class Random, class PanTable, class Start>
void emitScenerySound(Tables& tables, ScenerySoundMemory& memory, const ScenerySoundWorld& world, std::int32_t word, const core::Vec4& place, core::LibraryRandomStream& sceneryRandom,
                      Random& random, PanTable panTable, Start start) {
  using namespace scenery_sound_detail;
  if (world.soundMode == kSoundModeEnded || world.soundMode == kSoundModeMusicPlayer) return;
  if (word < 0 || static_cast<std::size_t>(word) >= kScenerySoundWordCount || word == kSceneryUnusedWord) return;
  const HearingEnd source{{place.x * kSceneryPlaceScale, place.y * kSceneryPlaceScale, place.z * kSceneryPlaceScale, place.w * kSceneryPlaceScale}, world.cars.stillVelocity};
  if (word == kSceneryOneShotWord && sceneryRandom.value() % kSceneryOneShotOdds != 0) return;
  if (!world.listenerOn) return;
  const HandleRef handle = handleOf(kScenerySoundCases[static_cast<std::size_t>(word)].fading);   // 0 for word 5
  if (handle == 0 || (tables.handle(handle).word & kHandlePlaying) == 0) startSceneryVoice(tables, memory, world, word, handle, source, start);
  else followSceneryVoice(tables, memory, world, word, handle, source, random, panTable);
}

// 0x2A2398: word `word`'s voice fades out (the handle's fade field to 1, the step `stepFadingHandle` takes down) when it plays; word 2 also marks word 3's handle and word 0 its second voice's, whether
// or not they play. Nothing for word 5 (no handle) or a word outside 0 to 5.
template <SoundTables Tables>
void fadeScenerySound(Tables& tables, std::int32_t word) {
  using namespace scenery_sound_detail;
  if (word < 0 || static_cast<std::size_t>(word) >= kScenerySoundWordCount) return;
  const HandleRef handle = handleOf(kScenerySoundCases[static_cast<std::size_t>(word)].fading);
  if (handle == 0) return;   // words 4 and 5
  const auto fadeDown = [&](HandleRef h) { tables.handle(h).word = (tables.handle(h).word & kFadeMask) | (kFadeDown << kFadeShift); };
  if ((tables.handle(handle).word & kHandlePlaying) != 0) fadeDown(handle);
  if (word == kSceneryTwoVoicesWord) fadeDown(handleOf(kScenerySoundCases[kScenerySecondVoiceWord].fading));
  if (word == kSceneryRotorsWord) fadeDown(car_handle::fading(kScenerySecondFading));
}

}  // namespace kamata::sim
