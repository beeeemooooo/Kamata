#pragma once
// The stream player (docs/behaviour/audio-mixer.md 9): three slots that play a stream of the disc at a pitch, pulling its blocks from a `StreamFeed` as the slot consumes them.
// The player is part of the mixer, not a mixer of its own: it adds into the mixer's buses. Integer arithmetic; a pure function of its commands and the feeds' data.
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "audio/command.h"
#include "audio/mix_target.h"
#include "audio/play_cursor.h"
#include "audio/stream_source.h"

namespace kamata::audio {

enum class StreamState : std::uint8_t {
  Idle,     // nothing: never started, or stopped
  Playing,
  Ended     // the stream ran out of frames (the slot stays so until it is started or stopped)
};

// What the simulation reads back of a slot (K4_PLAN decision 9): the state, how far it has played in blocks of one channel (28 frames each), and the marks byte of the block it is
// in, as the disc has it (0 when it has none). The marks are data here, not read (docs/formats/SOUND_STREAM.md 3).
struct StreamStatus {
  StreamState state = StreamState::Idle;
  std::uint64_t blocks = 0;
  std::uint8_t marks = 0;

  bool operator==(const StreamStatus&) const = default;
};

class StreamPlayer {
 public:
  // `source` may be null (every start then fails as a missing stream); it must outlive the player.
  explicit StreamPlayer(const StreamSource* source);

  enum class StartResult : std::uint8_t { Started, BadSlot, BadChannels, Missing };
  StartResult start(const StartStream& command);
  // False for a slot past the last.
  bool stop(std::uint32_t slot);
  // False for a slot past the last; a slot that is not playing ignores the levels.
  bool setLevel(std::uint32_t slot, std::int16_t left, std::int16_t right);
  // `SetStreamPair`: false for a slot past the last, or a playing slot whose stream has no such pair (a clip, a two-channel stream); a slot that is not playing ignores it.
  bool setPair(std::uint32_t slot, std::uint32_t pair);

  // Adds the next `frames` frames of every playing slot to the target's dry bus, and those of the slots that send to its send too.
  void mix(std::uint32_t frames, const MixTarget& target);

  std::array<StreamStatus, kStreamSlotCount> status() const;

  // How many times a feed refused a pull since the player was made (each ended its slot).
  std::uint64_t failures() const { return failures_; }

 private:
  struct Slot {
    std::unique_ptr<StreamFeed> feed;
    std::uint32_t firstChannel = 0;   // the pair's first channel; the next is its second (the same one twice for a clip)
    bool mono = false;
    std::array<std::vector<std::int16_t>, 2> frames;  // what is pulled and not yet dropped, from `base`
    std::vector<std::uint8_t> marks;                  // the first channel's marks byte of each block of `frames`
    std::uint64_t base = 0;                           // the frame of the stream `frames` starts at
    PlayCursor cursor;                                // the position from `base`, and the pitch
    bool feedDone = false;
    std::int32_t left = 0;
    std::int32_t right = 0;
    bool send = false;
    StreamState state = StreamState::Idle;
  };

  // Pulls one piece (a run of 16 blocks); false when there is no more, which ends the feed.
  bool pull(Slot& slot);
  void mixSlot(Slot& slot, std::uint32_t frames, const MixTarget& target);

  const StreamSource* source_;
  std::array<Slot, kStreamSlotCount> slots_;
  std::uint64_t failures_ = 0;
};

}  // namespace kamata::audio
