#pragma once
// What the adapter remembers of the game's three streamed slots and their voices (docs/behaviour/audio-host.md 8): which mixer slot plays what, the music's start, go, pair and loop, the
// levels the stream voices hold, the pages a slot has consumed. Internal to the host's sound: `SoundAdapter` owns one and hands it the stream events and the events of the stream voices
// (45 to 47); the commands it makes go into the tick's command list the adapter gives it. No mixer, no device and no clock: a function of the events it was given, in order. It names the
// simulation's events and the mixer's commands, like the adapter (the layering check lets both files include the two).
#include <array>
#include <cstdint>
#include <vector>

#include "audio/command.h"
#include "audio/stream_player.h"
#include "sim/sound_event.h"
#include "sim/sound_report.h"
#include "sim/sound_stream.h"

namespace kamata::host {

// What the streams did not turn into a command, by cause.
struct StreamCounts {
  std::uint64_t memoryClips = 0;       // `sim::StreamMemoryClip` that names no clip of a bound package (a race's): a clip in the game's own memory, which this program has none of: the slot goes silent
  std::uint64_t badStream = 0;         // a stream event that names a slot outside 0 to 2
};

class SoundStreams {
 public:
  using Commands = std::vector<audio::Command>;

  // The stream voices are the last three of the 48; they are the streams' levels and read-back, not sample voices (audio-host.md 8.2).
  static bool isStreamVoice(std::int32_t voice);

  // The package of the music player's DJ clips is bound (the menus' sound only, `MenuSound::bindDjClips`): a memory clip whose numbers fit a package clip (stream_keys.h) plays that range of it. Unbound (a race's
  // sound), every memory clip is one this program has none of.
  void bindPackage() { packageBound_ = true; }

  // The start of a tick: a music that ran out in the last block starts again, before the tick's own events.
  void beginTick(Commands& out);

  void apply(const sim::StreamClip& clip, Commands& out);
  void apply(const sim::StreamMemoryClip& clip, Commands& out);
  void apply(const sim::StreamStop& stop, Commands& out);
  void apply(const sim::StreamDiscStart& start, Commands& out);
  void apply(const sim::StreamDiscRun&, Commands& out);
  // A music not yet running takes the pair at its start; a playing one switches to it (`audio::SetStreamPair`: the status report's and the garage's car loop to their engine loop, Kamata#23).
  void apply(const sim::StreamDiscPair& pair, Commands& out);
  void apply(const sim::StreamDiscStop&, Commands& out);

  // The events of the stream voices (`isStreamVoice`): the levels and the reverb flag are remembered (their keys are not: the driver's stream voices run whatever the key says, `report`); a level change of a playing slot is its `SetStreamLevel`.
  void apply(const sim::VoiceChange& change, Commands& out);
  void apply(const sim::VoiceReverb& reverb);

  // The report word of a stream voice (audio-host.md 2.1, fields-sound.md 15): the driver keeps the three stream voices on, over the silence when a slot has nothing to play (as `progress`
  // has them consume pages), so it is always "on", the same for every voice, slot and tick.
  static std::uint8_t report() { return sim::kReportOn; }

  // The pages each slot's voice consumed since the last call (audio-host.md 8.5); notes a stream that ran out of frames. Call once a tick, after the render.
  sim::StreamProgress progress(const std::array<audio::StreamStatus, audio::kStreamSlotCount>& streams);

  const StreamCounts& counts() const { return counts_; }

 private:
  // The levels and flags of one of the stream voices, which the stream slots read.
  struct VoiceMemory {
    std::int16_t left = 0, right = 0;
    bool reverb = false;
  };
  // Whether a stream the mixer was given plays (until it stops or runs out), which of the game's slots give its levels (the left level of the first, the right of the second: the music takes
  // two, a clip one), the pages already reported and the pitch's clock for the slots that have nothing to play.
  struct SlotMemory {
    bool active = false;
    std::uint32_t leftSlot = 0, rightSlot = 0;
    std::uint64_t pagesSeen = 0;
    std::uint64_t clock = 0;   // frames of the stream not yet made into a page, in 1/4096
  };
  // The music the flow started: waiting for its go (`StreamDiscStart` with running false), or playing in the music slot; `restart` when it ran out and starts again at the next tick.
  struct MusicMemory {
    bool pending = false, active = false, restart = false;
    std::uint32_t entry = 0, channels = 2, pair = 0;
  };

  bool slotOk(std::uint32_t slot);
  void forgetMusicOn(std::uint32_t slot);
  void startMusic(Commands& out);
  void startStream(std::uint32_t slot, std::uint32_t key, std::uint32_t channels, std::uint32_t pair, std::uint32_t leftSlot, std::uint32_t rightSlot, Commands& out);
  void stopSlot(std::uint32_t slot, Commands& out);
  void pushLevels(std::uint32_t voiceSlot, Commands& out);

  std::array<VoiceMemory, audio::kStreamSlotCount> voices_{};   // by the game's slot: the voice 47 - slot
  std::array<SlotMemory, audio::kStreamSlotCount> slots_{};
  MusicMemory music_;
  StreamCounts counts_;
  bool packageBound_ = false;
};

}  // namespace kamata::host
