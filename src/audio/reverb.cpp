#include "audio/reverb.h"

#include <algorithm>

namespace kamata::audio {
namespace {

// The base delay lengths in frames at size 256, a left and a right set; own numbers, mostly prime and apart so the combs do not ring together (ours, behaviour 8.3).
constexpr std::uint32_t kCombLengths[2][4] = {{1087, 1223, 1367, 1511}, {1117, 1259, 1399, 1553}};
constexpr std::uint32_t kAllpassLengths[2][2] = {{347, 113}, {359, 127}};
constexpr std::int32_t kAllpassGain = 1 << 14;   // one half, in a 15-bit fraction
constexpr std::int32_t kInputGain = 1 << 15;     // 1.0: what each comb takes of the send (V6 round 2: was 0.2, the oracle's wet return is 5 times louder, behaviour 8.3)
constexpr std::int32_t kCrossFeed = 1 << 13;     // a quarter of the other side's send joins each side's input
constexpr std::uint32_t kMinSize = 32;
constexpr std::uint32_t kMaxSize = 512;
constexpr std::uint32_t kMaxPreDelay = 2400;
constexpr std::int32_t kLimit = 1 << 28;         // what a delay line keeps, so a loud send cannot wrap a comb

// Ours, a first design to be tuned by V6 (behaviour 8.3): small and dry rooms first, large and long last. The game's preset numbers 0 to 7 take these rows.
constexpr Room kRooms[kRoomCount] = {
    {128, 25900, 12000, 0},     // 0: a small room, a tail of about 0.4 s
    {160, 26900, 11000, 96},    // 1: a room, 0.6 s
    {200, 27900, 10000, 192},   // 2: a studio, 0.9 s
    {256, 29200, 9000, 288},    // 3: a hall, 1.6 s
    {320, 29500, 8000, 384},    // 4: a large hall, 2.2 s
    {384, 29900, 7000, 480},    // 5: a cavern, 3 s
    {448, 30250, 6000, 600},    // 6: a space, 4 s
    {512, 30600, 5000, 720},    // 7: a vast space, 5.5 s
};

std::int32_t mulFraction(std::int32_t value, std::int32_t fraction) { return static_cast<std::int32_t>(static_cast<std::int64_t>(value) * fraction >> 15); }

std::uint32_t scaled(std::uint32_t length, std::uint32_t size) { return std::max<std::uint32_t>(1, length * size / 256); }

}  // namespace

RoomChoice roomOfPreset(std::uint32_t preset) {
  const bool known = preset < kRoomCount;
  return RoomChoice{kRooms[known ? preset : 0], known};
}

Reverb::Reverb() {
  for (std::uint32_t s = 0; s < 2; ++s) {
    Side& side = sides_[s];
    side.preDelay.line.assign(kMaxPreDelay + 1, 0);
    for (std::uint32_t c = 0; c < kCombs; ++c) side.combs[c].line.assign(scaled(kCombLengths[s][c], kMaxSize), 0);
    for (std::uint32_t a = 0; a < kAllpasses; ++a) side.allpasses[a].line.assign(scaled(kAllpassLengths[s][a], kMaxSize), 0);
  }
  setRoom(kRooms[0]);
}

void Reverb::setRoom(const Room& room) {
  feedback_ = std::clamp<std::int32_t>(room.feedback, 0, 32000);
  damping_ = std::clamp<std::int32_t>(room.damping, 0, 32767);
  const std::uint32_t size = std::clamp<std::uint32_t>(room.size, kMinSize, kMaxSize);
  const auto use = [](Delay& delay, std::uint32_t length) {
    delay.length = length;
    delay.at = 0;
    std::fill(delay.line.begin(), delay.line.end(), 0);
  };
  for (std::uint32_t s = 0; s < 2; ++s) {
    Side& side = sides_[s];
    use(side.preDelay, std::min<std::uint32_t>(room.preDelay, kMaxPreDelay) + 1);
    for (std::uint32_t c = 0; c < kCombs; ++c) use(side.combs[c], scaled(kCombLengths[s][c], size));
    side.damped.fill(0);
    for (std::uint32_t a = 0; a < kAllpasses; ++a) use(side.allpasses[a], scaled(kAllpassLengths[s][a], size));
  }
}

std::int32_t Reverb::sideFrame(Side& side, std::int32_t input) const {
  // The pre-delay: what went in `preDelay` frames ago.
  std::int32_t delayed = side.preDelay.line[side.preDelay.at];
  side.preDelay.line[side.preDelay.at] = input;
  side.preDelay.at = (side.preDelay.at + 1) % side.preDelay.length;

  const std::int32_t feed = mulFraction(delayed, kInputGain);
  std::int64_t sum = 0;
  for (std::uint32_t c = 0; c < kCombs; ++c) {
    Delay& comb = side.combs[c];
    const std::int32_t out = comb.line[comb.at];
    // The low-pass in the loop: the damping holds back the part of the new frame that is not the old state's.
    std::int32_t& state = side.damped[c];
    state = out + mulFraction(state - out, damping_);
    comb.line[comb.at] = std::clamp(feed + mulFraction(state, feedback_), -kLimit, kLimit);
    comb.at = (comb.at + 1) % comb.length;
    sum += out;
  }
  std::int32_t value = static_cast<std::int32_t>(sum / kCombs);
  for (Delay& allpass : side.allpasses) {
    const std::int32_t held = allpass.line[allpass.at];
    allpass.line[allpass.at] = std::clamp(value + mulFraction(held, kAllpassGain), -kLimit, kLimit);
    allpass.at = (allpass.at + 1) % allpass.length;
    value = held - value;
  }
  return value;
}

void Reverb::process(std::int32_t inLeft, std::int32_t inRight, std::int32_t& outLeft, std::int32_t& outRight) {
  outLeft = sideFrame(sides_[0], inLeft + mulFraction(inRight - inLeft, kCrossFeed));
  outRight = sideFrame(sides_[1], inRight + mulFraction(inLeft - inRight, kCrossFeed));
}

}  // namespace kamata::audio
