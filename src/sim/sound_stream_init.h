#pragma once
// Ours (D671, D683): what the loader of the sound gives and no recording does, and the run that makes a mode's start of it. The game's own logic of the streams' set-up is
// sound_stream_setup.h (`reopenStreams`) and the stop-all of the voices is sound_voice_stop.h; this file adds the state the loader leaves (`initStreams`: the silence block's token, the
// disc buffer, the slots' buffers, the options' levels) and runs the three in the order a mode's start does (`openStreams`).
#include <cstdint>

#include "sim/sim_fault.h"
#include "sim/sound_stream.h"
#include "sim/sound_stream_data.h"
#include "sim/sound_stream_setup.h"
#include "sim/sound_tables.h"
#include "sim/sound_voice_stop.h"

namespace kamata::sim {

// What no loader and no recording gives (the options' words are the screens' of K8; the buffers are the machine's): the silence block's token (no clip's place is this: a clip is a number
// of `SoundData::clips`), the disc buffer's size in pages (observed 0x100) and a place that is not 0 (the program has no buffer: the mixer reads the stream itself), a buffer place of
// its own for each slot, none the silence block's, and the archive's first sector as the game's disc driver counts it (observed 0x100000).
inline constexpr std::uint32_t kSilenceToken = 0x7FFFFFFFu;
inline constexpr std::uint32_t kMusicBufferPlace = 1;
inline constexpr std::int32_t kMusicBufferPages = 0x100;
inline constexpr std::uint32_t kSlotBufferPlace = 0x2000, kSlotBufferStep = 0x1000;
inline constexpr std::uint32_t kArchiveBaseSector = 0x100000;

// The state the loader of the sound leaves before the first set-up: the token, the current channel (the announcer's), the disc buffer, the slots' own buffers, the options'
// levels, the archive's base and the pages last given. Everything else is zero, as in a state that has been made and not run.
template <SoundTables Tables>
void initStreams(Tables& tables, const StreamOptions& options) {
  tables.globals().channelToken = kSilenceToken;
  tables.globals().currentChannel = static_cast<std::int32_t>(kStreamSlotCount) - 1;
  StreamState& streams = tables.streams();
  streams = StreamState{};
  streams.discRead = {-2, -2};
  streams.streamId = kNoStream;
  streams.archiveBase = kArchiveBaseSector;
  streams.bufferBase = kMusicBufferPlace;
  streams.bufferSize = kMusicBufferPages;
  streams.trackLevels = options.trackLevels;
  streams.musicLevel = options.musicLevel;
  streams.cueLevel = options.cueLevel;
  for (std::size_t slot = 0; slot < kStreamSlotCount; ++slot) {
    streams.slots[slot].buffer = kSlotBufferPlace + kSlotBufferStep * static_cast<std::uint32_t>(slot);
    streams.previousSent[slot] = kSilenceToken;  // what the refill compares the last page with: the silence, as the loader leaves it (observed at tick 2512 of r4)
  }
}

// A run's streams as a mode's start leaves them: the loader's state, the stop-all (`0x2965D8`) and the streams' set-up (`0x2A0E48`); what `sim::setup` runs. It is for a state that was just
// reset: a voice already keyed on is refused (the stop-all's key-off would be a call to the driver, which no event carries here), and so is a set-up that cannot open its three slots.
template <SoundTables Tables>
void openStreams(Tables& tables, const StreamOptions& options) {
  for (std::int32_t voice = 0; voice < kVoiceCount; ++voice)
    if (tables.voice(voice).key != 0) throw SimFault("stream: a mode's set-up with a voice keyed on (the stop-all's key-off is the driver's)");
  initStreams(tables, options);
  freeUnlockedVoices(tables);
  if (!reopenStreams(tables)) throw SimFault("stream: the set-up of the streams found no free record for its three slots");
}

}  // namespace kamata::sim
