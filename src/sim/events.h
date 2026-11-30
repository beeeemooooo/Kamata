#pragma once
// What a tick hands out (docs/behaviour/simstate.md 6.2, 9.5): appended to by the stages and never read back by the simulation. The pad words the recorder keeps,
// the sound's events, the pad driver's words and the HUD's calls are here; the particles are not (they were until K3b B2b, D32: the pool is state,
// `SimState::particles`). A host clears it between ticks.
#include <cstdint>
#include <type_traits>
#include <variant>
#include <vector>

#include "core/hash.h"
#include "core/value_hash.h"
#include "core/vec4.h"
#include "sim/hud_event.h"
#include "sim/intro_clock.h"
#include "sim/sound_event.h"

namespace kamata::sim {

// A word the pad source stores into a player's recording buffer (0x2160A0, input mode 2: the live word at the frame counter). The buffer is the recorder's:
// what a replay reads back later, not state of the simulation.
struct RecordedPadWord {
  std::uint32_t player;
  std::int32_t frame;
  std::uint16_t word;
};

// A word stored into the record that the player's table of the pad driver holds for a pad (0x255E68, asked by the countdown: the car's pad index and the value 0
// or 1). Nothing in the tree reads it back; the pad driver does.
struct PadRecordWord {
  std::uint32_t index;
  std::uint32_t value;
};

// A burst of sparks (0x203BD0 asks 0x2A2CD8, D450): what the picture needs to launch its 72 sparks, which it replays from the generator's state before the burst (view/effects/spark_launch.h).
// The simulation keeps no slot: it advances the C library's generator by the burst's draws and emits this.
struct SparkBurstEvent {
  std::uint32_t car;                   // the pool index of the car that threw it
  core::Vec4 origin;                   // where it starts
  core::Vec4 direction;                // against the car's velocity, normalised as the burst normalises it
  std::uint32_t libraryRandomBefore;   // `SimState::libraryRandom` before the burst's draws
};

struct Events {
  std::vector<RecordedPadWord> recordedPads;
  std::vector<SoundEvent> sound;               // what the game's sound code decides for the mixer (the voices, the reverb, the streams), in the order it does
  std::vector<PadRecordWord> padRecordWords;
  std::vector<HudEvent> hud;                   // what the HUD driver asks of the picture, in the order it asks (hud_driver.h)
  std::vector<SparkBurstEvent> sparkBursts;    // the bursts of sparks the trigger started, in the order of the cars' updates
  std::vector<IntroTick> intro;                // the flyover's clock of the tick (intro_stage.h): empty when the flyover does not run; the camera poses from it

  void clear() {
    recordedPads.clear();
    sound.clear();
    padRecordWords.clear();
    hud.clear();
    sparkBursts.clear();
    intro.clear();
  }
};

namespace events_detail {

template <class Value>
std::uint64_t mix(std::uint64_t hash, const Value& value) {
  return core::mixValue(hash, value);  // D63 paid: one hasher for events and views, value by value
}

struct SoundEventHash {
  std::uint64_t hash;
  std::uint64_t operator()(const VoiceChange& e) const {
    std::uint64_t h = mix(mix(hash, std::uint32_t{0}), e.voice);
    for (const bool f : {e.fields.left, e.fields.right, e.fields.note, e.fields.baseNote, e.fields.sample, e.fields.attackDecay, e.fields.sustainRelease}) h = mix(h, f);
    h = mix(mix(mix(mix(h, e.left), e.right), e.note), e.baseNote);
    h = mix(mix(h, e.sample.bank), e.sample.sample);
    const core::SoundEnvelope& v = e.envelope;
    for (const auto m : {v.attackCurve, v.sustainCurve, v.releaseCurve}) h = mix(h, m);
    h = mix(h, v.sustainDirection);
    for (const std::uint8_t m : {v.attackRate, v.decayRate, v.sustainLevel, v.sustainRate, v.releaseRate}) h = mix(h, m);
    return h;
  }
  std::uint64_t operator()(const VoiceKey& e) const { return mix(mix(mix(hash, std::uint32_t{1}), e.voice), e.on); }
  std::uint64_t operator()(const VoiceReverb& e) const { return mix(mix(mix(hash, std::uint32_t{2}), e.voice), e.on); }
  std::uint64_t operator()(const ReverbMode& e) const { return mix(mix(mix(mix(mix(hash, std::uint32_t{3}), e.half), e.mode), e.delay), e.feedback); }
  std::uint64_t operator()(const ReverbDepth& e) const { return mix(mix(mix(mix(hash, std::uint32_t{4}), e.half), e.left), e.right); }
  std::uint64_t operator()(const MasterVolume& e) const { return mix(mix(mix(mix(mix(hash, std::uint32_t{5}), e.half), e.fields), e.left), e.right); }
  std::uint64_t operator()(const StreamClip& e) const { return mix(mix(mix(mix(hash, std::uint32_t{6}), e.slot), e.clip), e.pages); }
  std::uint64_t operator()(const StreamMemoryClip& e) const { return mix(mix(mix(mix(hash, std::uint32_t{12}), e.slot), e.place), e.blocks); }
  std::uint64_t operator()(const StreamStop& e) const { return mix(mix(hash, std::uint32_t{7}), e.slot); }
  std::uint64_t operator()(const StreamDiscStart& e) const { return mix(mix(mix(mix(hash, std::uint32_t{8}), e.entry), e.channels), e.running); }
  std::uint64_t operator()(const StreamDiscRun&) const { return mix(hash, std::uint32_t{9}); }
  std::uint64_t operator()(const StreamDiscPair& e) const { return mix(mix(hash, std::uint32_t{10}), e.pair); }
  std::uint64_t operator()(const StreamDiscStop&) const { return mix(hash, std::uint32_t{11}); }
};

}  // namespace events_detail

// What a tick handed out, as one number: every field of every event in the order they were appended, value by value (the replay hash chains it with the state's,
// so that two compilers must agree on the sound requests and the pad driver's words too).
inline std::uint64_t eventsHash(const Events& events) {
  using namespace events_detail;
  std::uint64_t hash = core::kFnvOffset;
  hash = mix(hash, static_cast<std::uint64_t>(events.recordedPads.size()));
  for (const RecordedPadWord& e : events.recordedPads) hash = mix(mix(mix(hash, e.player), e.frame), e.word);
  hash = mix(hash, static_cast<std::uint64_t>(events.sound.size()));
  for (const SoundEvent& e : events.sound) hash = std::visit(SoundEventHash{hash}, e);
  hash = mix(hash, static_cast<std::uint64_t>(events.padRecordWords.size()));
  for (const PadRecordWord& e : events.padRecordWords) hash = mix(mix(hash, e.index), e.value);
  hash = mix(hash, static_cast<std::uint64_t>(events.hud.size()));
  for (const HudEvent& event : events.hud) {
    const HudEventWords e = flatten(event);
    hash = mix(mix(mix(mix(mix(mix(hash, e.call), e.a), e.b), e.c), e.d), e.e);
  }
  hash = mix(hash, static_cast<std::uint64_t>(events.sparkBursts.size()));
  for (const SparkBurstEvent& e : events.sparkBursts) {
    hash = mix(mix(hash, e.car), e.libraryRandomBefore);
    for (const core::Vec4* v : {&e.origin, &e.direction}) hash = mix(mix(mix(mix(hash, v->x), v->y), v->z), v->w);
  }
  hash = mix(hash, static_cast<std::uint64_t>(events.intro.size()));
  for (const IntroTick& e : events.intro) hash = mix(mix(hash, static_cast<std::uint32_t>(e.phase)), e.poseCounter);
  return hash;
}

}  // namespace kamata::sim
