#include "host/sound_streams.h"

#include "audio/timing.h"
#include "host/stream_keys.h"

namespace kamata::host {

namespace {

static_assert(audio::kStreamSlotCount == sim::kStreamSlotCount, "the mixer and the game's streams have the same slots");

// The music is a pair: the game's slots 0 and 1 (the left and the right channel of a disc stream) play in the mixer's slot 0, whose levels are the left level of the first slot's voice and
// the right level of the second's (sound_stream_flow.h `updateMusicLevels`).
constexpr std::uint32_t kMusicSlot = 0, kMusicRightSlot = 1;
// A page of the game's streams is a run of 16 blocks of 28 frames (448 frames of the stream); the stream voices' pitch is a 4.12 number of stream frames for each output frame.
constexpr std::uint64_t kBlocksPerPage = 16, kFramesPerPage = kBlocksPerPage * 28;
constexpr std::uint64_t kPitchUnit = 0x1000;

std::uint32_t slotOfVoice(std::int32_t voice) { return static_cast<std::uint32_t>(sim::kStreamFirstVoice - voice); }

}  // namespace

bool SoundStreams::isStreamVoice(std::int32_t voice) {
  return voice <= sim::kStreamFirstVoice && voice > sim::kStreamFirstVoice - static_cast<std::int32_t>(sim::kStreamSlotCount);
}

void SoundStreams::beginTick(Commands& out) {
  if (!music_.restart) return;   // the music ran out in the last block: it goes on from its start
  music_.restart = false;
  startMusic(out);
}

bool SoundStreams::slotOk(std::uint32_t slot) {
  if (slot < audio::kStreamSlotCount) return true;
  ++counts_.badStream;
  return false;
}

// A clip or a stop on the music's slot ends the music (the game made the slot something else).
void SoundStreams::forgetMusicOn(std::uint32_t slot) {
  if (slot != kMusicSlot) return;
  music_.active = false;
  music_.pending = false;
}

// A clip plays on its slot from its start, at the levels of the slot's voice.
void SoundStreams::apply(const sim::StreamClip& clip, Commands& out) {
  if (!slotOk(clip.slot)) return;
  forgetMusicOn(clip.slot);
  startStream(clip.slot, streamKeyOfClip(clip.clip), 1, 0, clip.slot, clip.slot, out);
}

// The game asked for a clip in its own memory. With the DJ package bound (the menus' sound names the music player's DJ clips by their place in the package, MenuSound), such a clip plays on its slot from
// the disc, as a clip of one channel. Any other (a race's sound binds no package) is a clip this program has none of: the slot's voice runs silent (audio-host.md 8.3).
void SoundStreams::apply(const sim::StreamMemoryClip& clip, Commands& out) {
  const bool package = packageBound_ && packageClipFits(clip.place, clip.blocks);
  if (!package) ++counts_.memoryClips;
  if (!slotOk(clip.slot)) return;
  forgetMusicOn(clip.slot);
  if (package) startStream(clip.slot, streamKeyOfPackageClip(clip.place, clip.blocks), 1, 0, clip.slot, clip.slot, out);
  else stopSlot(clip.slot, out);
}

void SoundStreams::apply(const sim::StreamStop& stop, Commands& out) {
  if (!slotOk(stop.slot)) return;
  forgetMusicOn(stop.slot);
  stopSlot(stop.slot, out);
}

void SoundStreams::apply(const sim::StreamDiscStart& start, Commands& out) {
  stopSlot(kMusicSlot, out);   // the pair is made to play the new stream: what it played goes
  music_ = {};
  music_.entry = start.entry;
  music_.channels = start.channels;
  music_.pending = !start.running;
  if (start.running) startMusic(out);
}

void SoundStreams::apply(const sim::StreamDiscRun&, Commands& out) {
  if (!music_.pending) return;
  music_.pending = false;
  startMusic(out);
}

void SoundStreams::apply(const sim::StreamDiscPair& pair, Commands& out) {
  const bool playing = music_.active && !music_.pending && slots_[kMusicSlot].active;
  music_.pair = pair.pair;   // (a restart of the music after it ran out, `beginTick`, keeps the pair it was switched to; with no music it is harmless: the next start resets `music_`)
  if (playing) out.push_back(audio::SetStreamPair{kMusicSlot, pair.pair});
}

void SoundStreams::apply(const sim::StreamDiscStop&, Commands& out) {
  stopSlot(kMusicSlot, out);
  music_ = {};
}

void SoundStreams::apply(const sim::VoiceChange& change, Commands& out) {
  const std::uint32_t slot = slotOfVoice(change.voice);
  if (change.fields.left) voices_[slot].left = change.left;
  if (change.fields.right) voices_[slot].right = change.right;
  if (change.fields.left || change.fields.right) pushLevels(slot, out);
}

// Taken by the stream's next start; the mixer has no send to change on a playing stream.
void SoundStreams::apply(const sim::VoiceReverb& reverb) { voices_[slotOfVoice(reverb.voice)].reverb = reverb.on; }

void SoundStreams::startMusic(Commands& out) {
  music_.active = true;
  startStream(kMusicSlot, streamKeyOfEntry(music_.entry), music_.channels, music_.pair, kMusicSlot, kMusicRightSlot, out);
}

// The slot plays `key` from its start at the levels the voices hold now (a change of them later in the tick follows as the levels of the slot).
void SoundStreams::startStream(std::uint32_t slot, std::uint32_t key, std::uint32_t channels, std::uint32_t pair, std::uint32_t leftSlot, std::uint32_t rightSlot, Commands& out) {
  slots_[slot] = SlotMemory{.active = true, .leftSlot = leftSlot, .rightSlot = rightSlot};
  audio::StartStream command;
  command.slot = slot;
  command.entry = key;
  command.channels = channels;
  command.pair = pair;
  command.left = voices_[leftSlot].left;
  command.right = voices_[rightSlot].right;
  command.reverbSend = voices_[leftSlot].reverb;
  out.push_back(command);
}

void SoundStreams::stopSlot(std::uint32_t slot, Commands& out) {
  if (!slots_[slot].active) return;
  slots_[slot].active = false;
  out.push_back(audio::StopStream{slot});
}

// The levels of every playing slot that takes one from the voice of `voiceSlot`.
void SoundStreams::pushLevels(std::uint32_t voiceSlot, Commands& out) {
  for (std::uint32_t slot = 0; slot < audio::kStreamSlotCount; ++slot) {
    const SlotMemory& memory = slots_[slot];
    if (!memory.active || (memory.leftSlot != voiceSlot && memory.rightSlot != voiceSlot)) continue;
    out.push_back(audio::SetStreamLevel{slot, voices_[memory.leftSlot].left, voices_[memory.rightSlot].right});
  }
}

sim::StreamProgress SoundStreams::progress(const std::array<audio::StreamStatus, audio::kStreamSlotCount>& streams) {
  sim::StreamProgress progress;
  for (std::size_t slot = 0; slot < audio::kStreamSlotCount; ++slot) {
    SlotMemory& memory = slots_[slot];
    const audio::StreamStatus& status = streams[slot];
    std::uint64_t pages = 0;
    if (memory.active && status.state == audio::StreamState::Playing) {
      const std::uint64_t total = status.blocks / kBlocksPerPage;
      pages = total > memory.pagesSeen ? total - memory.pagesSeen : 0;
      memory.pagesSeen = total;
    } else {   // the voice goes on over the silence it was given, at the same pitch
      memory.clock += static_cast<std::uint64_t>(audio::kFramesPerTick) * audio::kStreamPitch;
      pages = memory.clock / (kFramesPerPage * kPitchUnit);
      memory.clock %= kFramesPerPage * kPitchUnit;
    }
    if (memory.active && status.state == audio::StreamState::Ended) {   // it ran out of frames: a music starts again, a clip is over
      memory.active = false;
      if (slot == kMusicSlot && music_.active) music_.restart = true;
    }
    progress.pagesPlayed[slot] = static_cast<std::uint16_t>(pages);
  }
  if (music_.active) progress.pagesPlayed[kMusicRightSlot] = progress.pagesPlayed[kMusicSlot];   // both of the pair's voices consume the same page
  return progress;
}

}  // namespace kamata::host
