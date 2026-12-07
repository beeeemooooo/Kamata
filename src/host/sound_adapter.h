#pragma once
// The adapter between the simulation's sound events and the mixer's commands (K4_PLAN decision 5; docs/behaviour/audio-host.md 1 and 2): the place in `src` that includes both
// `sim` and `audio` (with its stream half, `sound_streams`), as `view_adapter` is for the picture. A tick's events go in, the tick's commands come out; the voice read-back goes in, the simulation's report comes out. It
// owns what it must remember between ticks (what the game has told each voice, each half's reverb, the master level) and its command buffer, and nothing else: no mixer, no
// device, no clock, no SDL, so the tests link it. Called once per tick, in order.
#include <array>
#include <cstdint>
#include <memory>
#include <span>

#include "audio/command.h"
#include "audio/stream_player.h"
#include "audio/voice_bank.h"
#include "sim/sound_event.h"
#include "sim/sound_report.h"
#include "sim/sound_stream.h"

namespace kamata::host {

// What the adapter did not turn into a command, by cause (the register rows D654 and D655 say which end when).
struct SoundAdapterCounts {
  std::uint64_t memoryClips = 0;        // `sim::StreamMemoryClip`: a clip in the game's own memory, which this program has none of (streams.md 4): the slot goes silent
  std::uint64_t pairWhilePlaying = 0;   // `sim::StreamDiscPair` for a music that already plays: the mixer has no change of pair, the music keeps its pair (audio-host.md 8.5)
  std::uint64_t badStream = 0;          // a stream event that names a slot outside 0 to 2
  std::uint64_t badVoice = 0;           // an event that names a voice outside 0 to 47
  std::uint64_t badHalf = 0;            // an event that names a half other than 0 and 1
  std::uint64_t unusedFields = 0;       // a sample or an envelope half sent to a voice that is playing (the mixer takes them at a start only)
  std::uint64_t startWithoutFields = 0; // a voice keyed on whose fields were never all sent (it starts on what it has: sample {0, 0}, level 0 if nothing was sent)

  // Adds `o`'s counts to these (a field added above is added here too).
  SoundAdapterCounts& operator+=(const SoundAdapterCounts& o) {
    memoryClips += o.memoryClips;
    pairWhilePlaying += o.pairWhilePlaying;
    badStream += o.badStream;
    badVoice += o.badVoice;
    badHalf += o.badHalf;
    unusedFields += o.unusedFields;
    startWithoutFields += o.startWithoutFields;
    return *this;
  }
};
static_assert(sizeof(SoundAdapterCounts) == 7 * sizeof(std::uint64_t), "a field added to SoundAdapterCounts must be added to its operator+=");

// What the game reads back after a tick's block: the voices' report and the streams' progress, taken together from the one read of the mixer (audio-host.md 2 and 8.5).
struct SoundReadBack {
  sim::SoundReport report;
  sim::StreamProgress progress;
};

class SoundAdapter {
 public:
  SoundAdapter();
  ~SoundAdapter();
  SoundAdapter(const SoundAdapter&) = delete;
  SoundAdapter& operator=(const SoundAdapter&) = delete;

  // The commands of one tick's events, in the order the mixer needs: a voice's fields before its start, a start where its key-on is (a voice keyed on in the tick takes its fields from
  // the tick's changes and from what the adapter remembers), a release where its key-off is (a key-off before a key-on of the same voice in the tick is a restart: the start replaces
  // what the voice did, never silences it), levels and note of a playing voice as a change. The streamed slots' events are the stream commands (audio-host.md 8): the music's pair and the
  // announcer's clips play in the mixer's stream slots, and the levels of the stream voices 45 to 47 are those slots' levels. A music that ended is started again first (its loop).
  // The span is valid until the next call.
  std::span<const audio::Command> translate(std::span<const sim::SoundEvent> events);

  // What the game reads back of each voice after the tick's block of samples (K4_PLAN decision 9; fields-sound.md 15): bit 0 when the voice is keyed on and not released, bit 1 when that
  // key and the mixer's voice disagree (the voice has ended under a held key: 3; it still sounds after its release: 2); 0 at rest, 1 playing. The stream voices (45 to 47) are always on.
  sim::SoundReport report(const std::array<audio::VoiceState, audio::kVoiceCount>& voices) const;

  // What the mixer says of the streams after the tick's block (K4_PLAN decision 9; streams.md 5): for each of the game's three slots the pages its voice consumed since the last call (a page is
  // 16 blocks of 28 frames: from the mixer's position while the slot plays, from the pitch's own clock while it does not, as the game's voices run on whatever they hold), and none prepared or
  // finished (those two callbacks come at the mode switches, which this program does not make: audio-host.md 8.4). Notes a stream that ran out of frames; call once a tick, after the render.
  sim::StreamProgress progress(const std::array<audio::StreamStatus, audio::kStreamSlotCount>& streams);

  // The two read-backs of one tick after its block, which is how the host takes them: the report and the progress from the same voice and stream states. `progress` advances what the adapter
  // remembers of the slots, so a tick reads it once. The report is the one the previous tick's block made (the first call gives the driver's at rest, its stream voices on): the game's driver
  // takes a flush's batch in the next flush and its reply is read in the one after (fields-sound.md 15: a key made in tick t shows in the reply read in tick t + 2, not t + 1).
  SoundReadBack readBack(const std::array<audio::VoiceState, audio::kVoiceCount>& voices, const std::array<audio::StreamStatus, audio::kStreamSlotCount>& streams);

  // The adapter's own counts joined with the streams' (a copy: the two halves keep their own), those of the runs before a `restart` included.
  SoundAdapterCounts counts() const;

  // The adapter as it was made (its memory of each voice's key and fields, the streams' slots, the report at rest), for a race that starts over over the same mixer (K8 A2: the demo's entries); the counts go on.
  void restart();

  // The DJ package is bound (the menus' sound only): its clips play (`SoundStreams::bindPackage`); kept over `restart`.
  void bindClipPackage();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  bool packageBound_ = false;
};

}  // namespace kamata::host
