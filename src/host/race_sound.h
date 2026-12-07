#pragma once
// The sound of a race as the host runs it (K4_PLAN decisions 5, 9 and 10; docs/behaviour/audio-host.md 4 and 6): after each simulation tick the tick's sound events become the
// mixer's commands (`SoundAdapter`), the mixer renders the tick's block of samples (`AudioEngine`), the block goes to the device's ring when there is one and into the audio hash, and
// what the mixer says of each voice and of the streams becomes the next tick's `SoundReport` and `StreamProgress`. Everything the run does with sound goes through this one object, in tick order, on the tick loop's thread,
// so the free run is deterministic: the same ticks give the same blocks and the same hash. It runs whether or not a device plays it (the simulation reads the report, so a run's
// replay hash must not depend on the device). It includes `sim` (the events) and the host's own sound parts; the mixer's types appear in its .cpp only, as the commands that pass from the adapter to the engine.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "host/audio_engine.h"
#include "host/audio_ring.h"
#include "host/sound_adapter.h"
#include "host/sound_assets.h"
#include "sim/events.h"
#include "sim/sound_report.h"
#include "sim/sound_stream.h"

namespace kamata::host {

// One voice start the simulation asked for (a `VoiceChange` that sets a sample), as a tool lists it to match against the oracle's starts (`kamatatool sound-render --starts`).
struct VoiceStartRecord {
  std::uint64_t tick = 0;
  std::int32_t voice = 0;
  std::int16_t left = 0;
  std::int16_t right = 0;
  std::uint16_t bank = 0;
  std::uint16_t sample = 0;
};

class RaceSound {
 public:
  explicit RaceSound(SoundAssets assets);

  // Writes each block to the run's ring, which is not this object's (the run owns the one ring and the one device; every race's sound and the screens' music write to it). `ring` must outlive
  // this object; the writers take turns on the one thread that steps the ticks.
  void borrowOutput(AudioRing& ring) { out_ = &ring; }
  // Stops writing to a ring (a device that could not be opened): the blocks are then only hashed.
  void dropOutput() { out_ = nullptr; }
  AudioRing* output() const { return out_; }

  // K8 F1 (D1886): a lane another sound renders into before this tick's `step` (interleaved stereo; the race's pause's cues, `GamePause`). `step` adds what the lane holds to the block it writes to the ring, with
  // saturation, and empties the lane. Only the ring hears it: the audio hash, the capture and the read-back the simulation's next tick takes are the race's own block's, so the lane cannot reach the replay. nullptr: none.
  void mixIn(std::vector<std::int16_t>* lane) { lane_ = lane; }

  // Appends every block rendered from now on to `out` (interleaved stereo), as well as sending it to the ring: a tool's way to keep a race's sound (the V6 comparison's WAV). `out` must
  // outlive the run; nullptr stops it.
  void captureInto(std::vector<std::int16_t>* out) { capture_ = out; }

  // Appends every voice start of the ticks run from now on to `out`, in order; `out` must outlive the run; nullptr stops it.
  void recordStartsInto(std::vector<VoiceStartRecord>* out) { starts_ = out; }

  // One tick: `events` are the tick the simulation just ran. Renders its block and makes the report the next tick reads.
  void step(const sim::Events& events);

  // Every voice and stream stopped now (a race left through the pause menu: the simulation does not stop its sound, D1003, and what it started would sound on); what was already written to the ring plays out. The next
  // `step` reads back the silence.
  void stopAll();

  // The sound as it was made, for a race that starts over in the same object (K8 A2: each entry of the demo restarts its session): every voice and stream stopped as `stopAll` does (what was written to the ring, and
  // the reverb's tail, play out), the adapter's memory of keys, fields and streams cleared and the read-back at rest, so that the next first tick reads what it read the first time. The hash and the counts go on.
  void restart();
  // The music player's DJ package is bound (the menus' sound only, `MenuSound::bindDjClips`): its memory clips stream from the package (`SoundAdapter::bindClipPackage`).
  void bindClipPackage() { adapter_.bindClipPackage(); }

  // What the game reads in a tick: the streams' progress from the block just rendered, and the voices' report, which is the one the previous tick's block made (read in the tick after
  // next; at rest before the first). Both are the `TickInput::soundReport` and `TickInput::streamProgress` of the next tick.
  const SoundReadBack& readBack() const { return readBack_; }
  const sim::SoundReport& report() const { return readBack_.report; }
  const sim::StreamProgress& progress() const { return readBack_.progress; }

  std::uint64_t ticks() const { return engine_.ticks(); }
  std::uint64_t hash() const { return engine_.hash(); }
  SoundAdapterCounts unhandled() const { return adapter_.counts(); }
  IgnoredCommands ignored() const { return engine_.ignored(); }
  std::array<audio::StreamStatus, audio::kStreamSlotCount> streamStates() const { return engine_.streamStates(); }   // what each stream slot plays now
  std::size_t heldStreamBytes() const { return engine_.heldStreamBytes(); }                                        // the stream bytes kept in memory (clips, not music)

  // The end of a run, as lines: ticks and the audio hash; what the adapter did not handle or refused, and what the mixer ignored by cause, each only when it is not zero; the ring's
  // under- and overruns when there is a device.
  std::string summary() const;

 private:
  AudioEngine engine_;
  SoundAdapter adapter_;
  SoundReadBack readBack_;
  AudioRing* out_ = nullptr;        // where the blocks go: the run's ring, borrowed
  std::vector<std::int16_t>* capture_ = nullptr;
  std::vector<VoiceStartRecord>* starts_ = nullptr;
  std::vector<std::int16_t>* lane_ = nullptr;
  std::vector<std::int16_t> mixed_;   // the block with the lane added (kept to reuse its storage)
};

}  // namespace kamata::host
