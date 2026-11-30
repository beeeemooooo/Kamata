#include "sim/sound_stream_step.h"

#include <algorithm>

#include "sim/sim_fault.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_stream_callbacks.h"
#include "sim/sound_voice.h"

namespace kamata::sim {

namespace {
constexpr std::int32_t kKeyOffAsked = 2;  // 0x2967B0 stores the key off (sound_voice.h's `kKeyOn` is 1)
constexpr std::uint8_t kSlotBits = (1u << kStreamSlotCount) - 1;
// A voice consumes a page in 448 frames at 44,100 Hz, so a 60 Hz tick sees two at most; a report with more is a mixer that did not report for a long time.
constexpr std::uint16_t kMostPagesPerTick = 16;

// The slots that still have a page to give in round `round` (a slot's n-th page is the n-th round).
std::uint8_t slotsWithPageInRound(const StreamProgress& progress, std::uint16_t round) {
  std::uint8_t slots = 0;
  for (std::size_t slot = 0; slot < kStreamSlotCount; ++slot)
    if (progress.pagesPlayed[slot] > round) slots |= static_cast<std::uint8_t>(1u << slot);
  return slots;
}
}  // namespace

void stepSoundStreams(SimState& state, const SimData& data, const StreamProgress& progress, Events& events) { stepSoundStreams(state.sound, data.sound, progress, events); }

void stepSoundStreams(SoundState& sound, const SoundData& data, const StreamProgress& progress, Events& events) {
  if (!data.hasTable()) return;  // D68: a run with no table of sounds has no streams
  if ((progress.preparedMask & ~kSlotBits) != 0 || (progress.finishedMask & ~kSlotBits) != 0) throw SimFault("stream: a progress report names a slot beyond the three");
  if (*std::max_element(progress.pagesPlayed.begin(), progress.pagesPlayed.end()) > kMostPagesPerTick) throw SimFault("stream: a progress report holds more pages than a tick can");
  StreamState& streams = sound.streams;
  const std::uint32_t token = sound.globals.channelToken;
  const auto sink = [&](const SoundEvent& event) { events.sound.push_back(event); };
  const auto noRead = [](const ReadRequest&) {};  // the disc streams are read by the mixer's player, not asked for here
  if (progress.preparedMask != 0) {
    completeDiscReads(streams);
    prepareStreams(streams, progress.preparedMask, token, sink, noRead);
  }
  for (std::uint16_t round = 0;; ++round) {
    const std::uint8_t slots = slotsWithPageInRound(progress, round);
    if (slots == 0) break;
    completeDiscReads(streams);
    refillStreams(streams, slots, token, sink, noRead);
  }
  if (progress.finishedMask != 0) {
    finishStreams(streams, progress.finishedMask, [&](std::int32_t voice) {
      SoundVoice& v = sound.voices[static_cast<std::size_t>(voice)];
      v.key = kKeyOffAsked;
      v.updateBits = 0;
    });
  }
  runMemoryClipSeam(streams);  // the original runs it in the flush, after the callbacks of the tick and before the flush's commands
}

}  // namespace kamata::sim
