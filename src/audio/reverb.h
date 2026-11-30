#pragma once
// Kamata's own reverb (docs/K4_PLAN.md decision 7; behaviour: docs/behaviour/audio-mixer.md 8): four damped feedback combs and two all-pass diffusers on each side, behind a
// pre-delay, in integers. A room is a handful of numbers; the game's preset number picks a row of an own table of rooms. The design and every number are ours, a first
// design to be tuned by V6; nothing comes from the console's reverb.
#include <array>
#include <cstdint>
#include <vector>

namespace kamata::audio {

// What a room sounds like. `size` scales the delay lengths (256 is the base lengths, about 23 to 32 ms for a comb), `feedback` is how much of a comb's output goes round again
// and so how long the tail lasts, `damping` how much of the high end each round loses (0 none, 32,767 nearly all), `preDelay` the frames before the first echo.
struct Room {
  std::uint16_t size = 256;      // 1/256ths of the base lengths, 32 to 512
  std::int16_t feedback = 0;     // 15-bit fraction, 0 to 32,000
  std::int16_t damping = 0;      // 15-bit fraction
  std::uint16_t preDelay = 0;    // frames at 48 kHz, 0 to 2,400
};

constexpr std::uint32_t kRoomCount = 8;

// The room of a preset number of the game, and whether the number has a row of its own. An unknown number gets the first room: the one place the fallback is decided.
struct RoomChoice {
  const Room& room;
  bool known;
};
RoomChoice roomOfPreset(std::uint32_t preset);

class Reverb {
 public:
  Reverb();

  // Changes the room and empties the tail. The delay lines are made once, for the largest room, so this and `process` never allocate; a room outside the ranges of `Room` is
  // clamped into them.
  void setRoom(const Room& room);

  // One frame of the send in; the wet frame out, before the depth. Reads and writes the room's delay lines.
  void process(std::int32_t inLeft, std::int32_t inRight, std::int32_t& outLeft, std::int32_t& outRight);

 private:
  struct Delay {
    std::vector<std::int32_t> line;  // made for the largest room
    std::uint32_t length = 1;        // the part of it the room uses
    std::uint32_t at = 0;
  };
  static constexpr std::uint32_t kCombs = 4;
  static constexpr std::uint32_t kAllpasses = 2;
  struct Side {
    Delay preDelay;
    std::array<Delay, kCombs> combs;
    std::array<std::int32_t, kCombs> damped{};  // the low-pass state of each comb
    std::array<Delay, kAllpasses> allpasses;
  };

  std::int32_t sideFrame(Side& side, std::int32_t input) const;

  std::int32_t feedback_ = 0;
  std::int32_t damping_ = 0;
  std::array<Side, 2> sides_;
};

}  // namespace kamata::audio
