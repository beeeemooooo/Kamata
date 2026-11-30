#pragma once
// Two `SimState`s compared field by field through the maps, with the class of each field (docs/behaviour/simstate.md 8.2): the lockstep's second mode
// names the first field that differs, as the debugging rule asks ("first divergence"). `Work` fields are not compared (the work record's temporaries
// are dead after a car's update, 7.13). Test tool.
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "field_map.h"
#include "sim/sim_state.h"
#include "state_walk.h"

namespace kamata::v1 {

struct FieldDifference {
  std::string where;  // "car 3 speed", "race gameMode", "sound voice 12 state"
  FieldClass kind;
  std::uint32_t differingBytes = 0;  // how many bytes of the field differ (the gate's allowance is counted in bytes)
  bool isFloat = false;              // the field's lanes are floats (the gate's allowance covers floats only)
};

namespace state_compare_detail {

// How many bytes of two equal-sized objects differ.
inline std::uint32_t bytesApart(const void* a, const void* b, std::size_t size) {
  const auto* x = static_cast<const std::uint8_t*>(a);
  const auto* y = static_cast<const std::uint8_t*>(b);
  std::uint32_t n = 0;
  for (std::size_t i = 0; i < size; ++i) n += x[i] != y[i];
  return n;
}

inline const char* className(FieldClass kind) {
  switch (kind) {
    case FieldClass::State: return "State";
    case FieldClass::Output: return "Output";
    case FieldClass::External: return "External";
    case FieldClass::Data: return "Data";
    case FieldClass::Work: return "Work";
  }
  return "?";
}

// `a` and `b` are compared field by field; an `External` field of `a` is compared with `reference`'s instead of `b`'s (the entry state for the gate: the tree must leave
// what outside code writes as it found it, whatever that code did during the call).
template <class Record, std::size_t N>
void compareRecord(const Record& a, const Record& b, const Record& reference, const FieldMap<N>& map, const std::string& label, std::vector<FieldDifference>& out) {
  const auto* x = reinterpret_cast<const std::uint8_t*>(&a);
  const auto* y = reinterpret_cast<const std::uint8_t*>(&b);
  const auto* r = reinterpret_cast<const std::uint8_t*>(&reference);
  for (const FieldEntry& f : map) {
    if (f.kind == FieldClass::Work) continue;
    const std::uint8_t* than = f.kind == FieldClass::External ? r : y;
    if (std::memcmp(x + f.memberOffset, than + f.memberOffset, f.bytes) == 0) continue;
    const std::uint32_t apart = bytesApart(x + f.memberOffset, than + f.memberOffset, f.bytes);
    std::string where = label + " ";
    if (f.group != nullptr) where += std::string(f.group) + "[" + std::to_string(f.element) + "] ";
    out.push_back({where + f.name + " (" + className(f.kind) + ")", f.kind, apart, f.isFloat});
  }
}

}  // namespace state_compare_detail

// The fields of `b` that differ from `a`, in the order of the aggregate (the first is the first divergence). `Scope::Setup` is the state the set-up writes (the
// records the second mode and the set-up's check compare); `Scope::Whole` is the whole state of a tick of the tree: the players' tables, the pads, the sound's
// channel, handles and course words, the fade levels and the ring cursors too (the gate, `v1_gate_lockstep`).
inline std::vector<FieldDifference> compareAgainst(const sim::SimState& a, const sim::SimState& b, const sim::SimState& e, Scope scope) {
  using state_compare_detail::bytesApart;
  using state_compare_detail::compareRecord;
  std::vector<FieldDifference> out;
  walkMappedRecords(a, b, e, [&](const auto& ra, const auto& rb, const auto& re, const auto& map, const std::string& label, Scope of) {
    if (of == Scope::Whole && scope == Scope::Setup) return;
    compareRecord(ra, rb, re, map, label, out);
  });
  if (const auto n = bytesApart(&a.libraryRandom, &b.libraryRandom, sizeof a.libraryRandom)) out.push_back({"library random state", FieldClass::State, n, false});
  // The cars' sound's members (no map covers them: the V1 image reads and writes them by hand, sim_image.h carSoundFromImage).
  if (const auto n = bytesApart(&a.sound.carSound, &b.sound.carSound, sizeof a.sound.carSound)) out.push_back({"sound cars' words", FieldClass::State, n, false});
  if (const auto n = bytesApart(&a.sound.startCountdown, &b.sound.startCountdown, sizeof a.sound.startCountdown)) out.push_back({"sound start countdown's count", FieldClass::State, n, false});
  if (const auto n = bytesApart(&a.sound.carRecords, &b.sound.carRecords, sizeof a.sound.carRecords)) out.push_back({"sound cars' records", FieldClass::State, n, false});
  if (const auto n = bytesApart(&a.sound.listeners, &b.sound.listeners, sizeof a.sound.listeners)) out.push_back({"sound listeners", FieldClass::State, n, false});
  if (const auto n = bytesApart(&a.sound.engineVoices, &b.sound.engineVoices, sizeof a.sound.engineVoices)) out.push_back({"sound cars' engine records", FieldClass::State, n, false});
  if (const auto n = bytesApart(&a.sound.carEffects, &b.sound.carEffects, sizeof a.sound.carEffects)) out.push_back({"sound cars' effect records", FieldClass::State, n, false});
  if (const auto n = bytesApart(&a.sound.carHandles, &b.sound.carHandles, sizeof a.sound.carHandles)) out.push_back({"sound cars' handle words", FieldClass::State, n, false});
  if (scope == Scope::Setup) return out;
  // A voice's handle word is state only while a voice names it (the loader gives it no entry otherwise): a hand-over leaves a word nobody owns, which the other side cannot hold.
  for (std::size_t i = 0; i < a.sound.handles.size(); ++i) {
    const bool game = i + 1 == a.sound.handles.size();
    const sim::HandleRef ref = game ? sim::kGameHandleRef : static_cast<sim::HandleRef>(i + 1);
    const bool owned = game || (a.sound.voices[i].owner == ref && b.sound.voices[i].owner == ref);
    if (owned) compareRecord(a.sound.handles[i], b.sound.handles[i], e.sound.handles[i], kSoundHandleMap, "sound handle " + std::to_string(i), out);
  }
  if (const auto n = bytesApart(&a.sound.course, &e.sound.course, sizeof a.sound.course)) out.push_back({"sound course words", FieldClass::External, n, false});
  // What the streams keep beside the slots (the page addresses the callbacks gave the driver, the reads' state): a block each.
  if (const auto n = bytesApart(&a.sound.streams.sent, &b.sound.streams.sent, sizeof a.sound.streams.sent)) out.push_back({"stream page addresses", FieldClass::State, n, false});
  if (const auto n = bytesApart(&a.sound.streams.previousSent, &b.sound.streams.previousSent, sizeof a.sound.streams.previousSent)) out.push_back({"stream previous page addresses", FieldClass::State, n, false});
  if (const auto n = bytesApart(&a.sound.streams.discRead, &b.sound.streams.discRead, sizeof a.sound.streams.discRead)) out.push_back({"stream disc reads", FieldClass::State, n, false});
  // The words the flow's start works from: the stream id and the buffer are state the start writes, the levels and the base are the options' and the machine's (External: the entry's).
  if (a.sound.streams.streamId != b.sound.streams.streamId) out.push_back({"stream id", FieldClass::State, 4, false});
  if (const auto n = bytesApart(&a.sound.streams.trackLevels, &e.sound.streams.trackLevels, sizeof a.sound.streams.trackLevels + 2 * sizeof(std::int32_t))) out.push_back({"stream levels", FieldClass::External, n, false});
  // The facts that are not records of a map: the fade levels and the particle rings' cursors (compared as bytes, a block each).
  const auto block = [&out](const char* name, FieldClass kind, const auto& x, const auto& y) {
    if (const auto n = bytesApart(&x, &y, sizeof x)) out.push_back({name, kind, n, false});
  };
  block("trail levels", FieldClass::Output, a.facts.trailLevels, b.facts.trailLevels);
  block("particle ring cursors", FieldClass::State, a.particles.cursors, b.particles.cursors);
  return out;
}

inline std::vector<FieldDifference> compareStates(const sim::SimState& a, const sim::SimState& b) { return compareAgainst(a, b, b, Scope::Setup); }
inline std::vector<FieldDifference> compareWholeStates(const sim::SimState& a, const sim::SimState& b) { return compareAgainst(a, b, b, Scope::Whole); }

// The gate's comparison: `entry` is the state the tick started from. An `External` field is compared with the entry's, not the oracle's exit: outside code (the
// channel functions, the host) may write it during the oracle's call, and the tree must leave it as it found it.
inline std::vector<FieldDifference> compareWholeStates(const sim::SimState& a, const sim::SimState& exit, const sim::SimState& entry) {
  return compareAgainst(a, exit, entry, Scope::Whole);
}

}  // namespace kamata::v1
