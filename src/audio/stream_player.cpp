#include "audio/stream_player.h"

#include <algorithm>

#include "assets/sound/sample_block.h"

namespace kamata::audio {
namespace {

constexpr std::size_t kPullBlocks = assets::kStreamBlocksPerRun;
constexpr std::size_t kBlockFrames = assets::kSampleBlockFrames;


}  // namespace

StreamPlayer::StreamPlayer(const StreamSource* source) : source_(source) {}

StreamPlayer::StartResult StreamPlayer::start(const StartStream& c) {
  if (c.slot >= kStreamSlotCount) return StartResult::BadSlot;
  Slot& slot = slots_[c.slot];
  slot = Slot{};  // a start replaces what the slot did, even when it then fails (as a voice's start does)
  const bool pairFits = c.channels == 1 ? c.pair == 0 : (c.channels >= 2 && c.pair * 2 + 1 < c.channels);
  if (!pairFits) return StartResult::BadChannels;
  if (source_ == nullptr) return StartResult::Missing;
  std::unique_ptr<StreamFeed> feed = source_->open(c.entry, c.channels);
  if (feed == nullptr || feed->channels() != c.channels) return StartResult::Missing;
  slot.feed = std::move(feed);
  slot.mono = c.channels == 1;
  slot.firstChannel = c.pair * 2;
  slot.cursor.pitch = pitchRatio(c.pitch);
  slot.left = clampLevel(c.left);
  slot.right = clampLevel(c.right);
  slot.send = c.reverbSend;
  slot.state = StreamState::Playing;
  return StartResult::Started;
}

bool StreamPlayer::stop(std::uint32_t number) {
  if (number >= kStreamSlotCount) return false;
  slots_[number] = Slot{};
  return true;
}

bool StreamPlayer::setLevel(std::uint32_t number, std::int16_t left, std::int16_t right) {
  if (number >= kStreamSlotCount) return false;
  Slot& slot = slots_[number];
  if (slot.state == StreamState::Playing) {
    slot.left = clampLevel(left);
    slot.right = clampLevel(right);
  }
  return true;
}

bool StreamPlayer::setPair(std::uint32_t number, std::uint32_t pair) {
  if (number >= kStreamSlotCount) return false;
  Slot& slot = slots_[number];
  if (slot.state != StreamState::Playing || slot.feed == nullptr) return true;
  if (slot.mono || pair * 2 + 1 >= slot.feed->channels()) return false;
  slot.firstChannel = pair * 2;   // the next `pull` reads the pair; the frames already pulled are the old pair's and play out
  return true;
}

bool StreamPlayer::pull(Slot& slot) {
  if (slot.feedDone) return false;
  auto pcm = slot.feed->next(kPullBlocks);
  if (!pcm.ok()) {
    ++failures_;
    slot.feedDone = true;
    return false;
  }
  if (pcm.value.frames.empty() || pcm.value.frames[0].empty()) {
    slot.feedDone = true;
    return false;
  }
  const std::uint32_t second = slot.mono ? slot.firstChannel : slot.firstChannel + 1;
  slot.frames[0].insert(slot.frames[0].end(), pcm.value.frames[slot.firstChannel].begin(), pcm.value.frames[slot.firstChannel].end());
  slot.frames[1].insert(slot.frames[1].end(), pcm.value.frames[second].begin(), pcm.value.frames[second].end());
  slot.marks.insert(slot.marks.end(), pcm.value.flags[slot.firstChannel].begin(), pcm.value.flags[slot.firstChannel].end());
  return true;
}

void StreamPlayer::mixSlot(Slot& slot, std::uint32_t frames, const MixTarget& target) {
  // Drop the whole blocks already played, so the slot holds a few runs and not the stream.
  const std::uint64_t played = slot.cursor.index() / kBlockFrames;
  if (played > 0) {
    const auto frameCount = static_cast<std::ptrdiff_t>(played * kBlockFrames);
    slot.frames[0].erase(slot.frames[0].begin(), slot.frames[0].begin() + frameCount);
    slot.frames[1].erase(slot.frames[1].begin(), slot.frames[1].begin() + frameCount);
    slot.marks.erase(slot.marks.begin(), slot.marks.begin() + static_cast<std::ptrdiff_t>(played));
    slot.base += played * kBlockFrames;
    slot.cursor.rebase(played * kBlockFrames);
  }
  for (std::uint32_t f = 0; f < frames && slot.state == StreamState::Playing; ++f) {
    const std::uint64_t index = slot.cursor.index();
    while (slot.frames[0].size() < index + 2 && pull(slot)) {
    }
    if (index >= slot.frames[0].size()) {
      slot.state = StreamState::Ended;
      break;
    }
    const std::int32_t fraction = slot.cursor.fraction();
    std::int32_t value[2];
    for (int side = 0; side < 2; ++side) {
      const std::int32_t first = slot.frames[side][index];
      const std::int32_t next = index + 1 < slot.frames[side].size() ? slot.frames[side][index + 1] : 0;  // after the last frame, silence
      value[side] = lerp(first, next, fraction);
    }
    target.add(f, scaleLevel(value[0], slot.left), scaleLevel(value[1], slot.right), slot.send);
    slot.cursor.advance();
    // The slot ends at the frame after the last, as a one-shot voice does: a render of exactly the stream's length leaves it ended.
    const std::uint64_t after = slot.cursor.index();
    while (slot.frames[0].size() <= after && pull(slot)) {
    }
    if (after >= slot.frames[0].size()) slot.state = StreamState::Ended;
  }
}

void StreamPlayer::mix(std::uint32_t frames, const MixTarget& target) {
  for (Slot& slot : slots_) {
    if (slot.state == StreamState::Playing) mixSlot(slot, frames, target);
  }
}

std::array<StreamStatus, kStreamSlotCount> StreamPlayer::status() const {
  std::array<StreamStatus, kStreamSlotCount> out{};
  for (std::uint32_t i = 0; i < kStreamSlotCount; ++i) {
    const Slot& slot = slots_[i];
    out[i].state = slot.state;
    if (slot.state == StreamState::Idle) continue;
    const std::uint64_t index = slot.cursor.index();
    out[i].blocks = (slot.base + index) / kBlockFrames;
    const std::uint64_t block = index / kBlockFrames;
    out[i].marks = block < slot.marks.size() ? slot.marks[block] : 0;
  }
  return out;
}

}  // namespace kamata::audio
