#pragma once
// The records of a `SimState` that have a field map, visited in the order of the aggregate: the one list the comparison (state_compare.h), the free run's copy of the
// `External` fields and its scan for Inf and NaN (free_run.cpp) are built on, so that a record kind that joins the state is added in one place. Test tool.
#include <cstddef>
#include <string>

#include "sim/sim_state.h"
#include "thunks/car_map.h"
#include "thunks/global_words_map.h"
#include "thunks/intro_clock_map.h"
#include "thunks/race_end_map.h"
#include "thunks/pad_map.h"
#include "thunks/particle_map.h"
#include "thunks/player_second_map.h"
#include "thunks/player_sound_map.h"
#include "thunks/player_status_map.h"
#include "thunks/race_map.h"
#include "thunks/sound_map.h"

namespace kamata::v1 {

// The state the set-up writes (the records the second mode and the set-up's check compare) and the rest of the aggregate.
enum class Scope { Setup, Whole };

// Calls `visit(a.record, b.record, e.record, map, label, scope)` for each record of the aggregate that has a map. The three states may be the same object or differ
// in constness (`a` is written by a copy, `b` and `e` only read). The voices' handle words are not visited: whether one is state depends on the voice that names it.
template <class A, class B, class E, class Visit>
void walkMappedRecords(A& a, B& b, E& e, Visit&& visit) {
  visit(a.race, b.race, e.race, kRaceMap, std::string("race"), Scope::Setup);
  visit(a.words, b.words, e.words, kGlobalWordsMap, std::string("words"), Scope::Setup);
  for (std::size_t i = 0; i < a.cars.size(); ++i) visit(a.cars[i], b.cars[i], e.cars[i], kCarMap, "car " + std::to_string(i), Scope::Setup);
  for (std::size_t i = 0; i < a.sound.voices.size(); ++i) {
    visit(a.sound.voices[i], b.sound.voices[i], e.sound.voices[i], kSoundVoiceMap, "sound voice " + std::to_string(i), Scope::Setup);
    visit(a.sound.voiceStates[i], b.sound.voiceStates[i], e.sound.voiceStates[i], kVoiceStateWordMap, "sound voice state " + std::to_string(i), Scope::Setup);
  }
  for (std::size_t i = 0; i < a.sound.ramps.size(); ++i) visit(a.sound.ramps[i], b.sound.ramps[i], e.sound.ramps[i], kSoundRampMap, "sound ramp " + std::to_string(i), Scope::Setup);
  for (std::size_t i = 0; i < a.sound.requestSlots.size(); ++i)
    visit(a.sound.requestSlots[i], b.sound.requestSlots[i], e.sound.requestSlots[i], kRequestSlotMap, "sound request " + std::to_string(i), Scope::Setup);
  visit(a.sound.globals, b.sound.globals, e.sound.globals, kSoundGlobalsMap, std::string("sound globals"), Scope::Setup);
  for (std::size_t i = 0; i < a.sound.reverbs.size(); ++i)
    visit(a.sound.reverbs[i], b.sound.reverbs[i], e.sound.reverbs[i], kSoundReverbMap, "sound reverb " + std::to_string(i), Scope::Setup);
  visit(a.sound.common, b.sound.common, e.sound.common, kSoundCommonMap, std::string("sound common"), Scope::Setup);
  for (std::size_t i = 0; i < a.status.size(); ++i) visit(a.status[i], b.status[i], e.status[i], kPlayerStatusMap, "player status " + std::to_string(i), Scope::Whole);
  for (std::size_t i = 0; i < a.playerSounds.size(); ++i)
    visit(a.playerSounds[i], b.playerSounds[i], e.playerSounds[i], kPlayerSoundMap, "player sound record " + std::to_string(i), Scope::Whole);
  for (std::size_t i = 0; i < a.playerSeconds.size(); ++i)
    visit(a.playerSeconds[i], b.playerSeconds[i], e.playerSeconds[i], kPlayerSecondMap, "player second record " + std::to_string(i), Scope::Whole);
  for (std::size_t i = 0; i < a.sound.streams.slots.size(); ++i)
    visit(a.sound.streams.slots[i], b.sound.streams.slots[i], e.sound.streams.slots[i], kSoundChannelMap, "sound stream slot " + std::to_string(i), Scope::Whole);
  for (std::size_t i = 0; i < a.sound.groups.size(); ++i) visit(a.sound.groups[i], b.sound.groups[i], e.sound.groups[i], kSoundGroupMap, "sound group " + std::to_string(i), Scope::Whole);
  for (std::size_t i = 0; i < a.pads.size(); ++i) visit(a.pads[i], b.pads[i], e.pads[i], kPadMap, "pad " + std::to_string(i), Scope::Whole);
  visit(a.intro, b.intro, e.intro, kIntroClockMap, std::string("intro"), Scope::Whole);
  visit(a.end, b.end, e.end, kRaceEndMap, std::string("race end"), Scope::Whole);
  for (std::size_t i = 0; i < a.particles.small.size(); ++i)
    visit(a.particles.small[i], b.particles.small[i], e.particles.small[i], kParticleMap, "particle small " + std::to_string(i), Scope::Whole);
  for (std::size_t i = 0; i < a.particles.large.size(); ++i)
    visit(a.particles.large[i], b.particles.large[i], e.particles.large[i], kParticleMap, "particle large " + std::to_string(i), Scope::Whole);
}


// "car 3 wheels[1] pull (State)" -> "car wheels[] pull (State)": the numbers of the records and elements are not part of the field.
inline std::string labelKey(const std::string& where) {
  std::string out;
  bool number = false;
  for (const char c : where) {
    const bool digit = c >= '0' && c <= '9';
    if (digit && (number || out.empty() || out.back() == ' ' || out.back() == '[')) {
      number = true;
      continue;
    }
    number = false;
    if (c == ' ' && !out.empty() && out.back() == ' ') continue;
    out += c;
  }
  return out;
}

}  // namespace kamata::v1
