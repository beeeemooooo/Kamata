#pragma once
// The game's replay tape (K6 M3a, docs/research/k6-modes.md 4, docs/behaviour/replay.md): what the recorder keeps while a race runs and the Replay plays back from. It is a record BESIDE `SimState`,
// on purpose: no live tick reads it (only the playback does), so it is not in `stateHash` and no hash of a race that is not replayed moves (register row D1108). The original keeps it in two buffers of
// its own: the saved start state of the car pool at 0x1DD2550 and the pad words from 0x1DC0BFC, one halfword per player per tick, a second player's buffer from 0x1DC989C.
//   begin(pool)               0x215EB0, mode 0, called from 0x216188 at the race's start tick before the tree: the pool is copied, the buffers are empty
//   store(player, frame, w)   0x2160A0, input mode 2: the player's driver word of the tick, at the recording's frame counter (the frames come one after the other: a gap is a refusal)
//   at(player, frame)         0x2160A0, input mode 7: the halfword the playback's pad slot names (the original's pointer: a write through it is a write here)
//   wordAt(player, frame)     the same halfword by value, for a reader of a const tape
// The restore (0x215EB0, mode 5) is `startReplay` (replay_step.h). The host never derives a tape: it is made by the simulation's own ticks from the pad words the pad driver makes from the replay
// file's samples (tests/v1/replay_playback.cpp asserts that), so the `.krpl` stays the only file format. The room is one player's limit for each player: the two-player limit (17,999) is
// `Race::recordingLimit`'s, which ends the recording.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "sim/car_record.h"
#include "sim/race.h"
#include "sim/race_flow_stage.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

inline constexpr std::size_t kTapePlayers = 2;   // the original's two buffers

class ReplayTape {
 public:
  // The recording starts (0x215EB0 with the mode 0): the pool as it is at the start of the tick, empty buffers.
  void begin(const std::array<Car, kMaxRaceCars>& pool) {
    startCars_ = pool;
    for (auto& buffer : words_) buffer.clear();
    begun_ = true;
  }
  bool begun() const { return begun_; }
  const std::array<Car, kMaxRaceCars>& startCars() const { return startCars_; }

  // 0x2160A0's store. The next frame, or an earlier one (an overwrite); a frame beyond the next, beyond the buffer's room or of a player beyond the two buffers is a refusal.
  void store(std::uint32_t player, std::int32_t frame, std::uint16_t word) {
    std::vector<std::uint16_t>& buffer = bufferOf(player, "store");
    if (frame < 0 || frame >= kOnePlayerRecordingLimit) throw SimFault("the replay tape: a frame beyond the buffer's room");
    if (static_cast<std::size_t>(frame) > buffer.size()) throw SimFault("the replay tape: a frame stored with the frames before it never recorded");
    if (static_cast<std::size_t>(frame) == buffer.size()) buffer.push_back(word);
    else buffer[static_cast<std::size_t>(frame)] = word;
  }

  // The word the playback reads. A frame the recording never wrote is a refusal.
  std::uint16_t& at(std::uint32_t player, std::int32_t frame) {
    std::vector<std::uint16_t>& buffer = bufferOf(player, "read");
    if (frame < 0 || static_cast<std::size_t>(frame) >= buffer.size()) throw SimFault("the replay tape: a word the recording never wrote");
    return buffer[static_cast<std::size_t>(frame)];
  }

  // The same word by value, for a reader that holds the tape const (the refusals are `at`'s).
  std::uint16_t wordAt(std::uint32_t player, std::int32_t frame) const {
    const std::vector<std::uint16_t>& buffer = bufferOf(player, "read");
    if (frame < 0 || static_cast<std::size_t>(frame) >= buffer.size()) throw SimFault("the replay tape: a word the recording never wrote");
    return buffer[static_cast<std::size_t>(frame)];
  }

  std::size_t length(std::uint32_t player) const { return player < kTapePlayers ? words_[player].size() : 0; }

 private:
  static void checkPlayer(std::uint32_t player, const char* what) {
    if (player >= kTapePlayers) throw SimFault(std::string("the replay tape: ") + what + " of a player beyond its two buffers");
  }
  const std::vector<std::uint16_t>& bufferOf(std::uint32_t player, const char* what) const {
    checkPlayer(player, what);
    return words_[player];
  }
  std::vector<std::uint16_t>& bufferOf(std::uint32_t player, const char* what) {
    checkPlayer(player, what);
    return words_[player];
  }

  std::array<Car, kMaxRaceCars> startCars_{};
  std::array<std::vector<std::uint16_t>, kTapePlayers> words_;
  bool begun_ = false;
};

}  // namespace kamata::sim
