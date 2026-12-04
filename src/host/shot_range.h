#pragma once
// `--shot-range A-B` (ours, a developer's option for footage of the deterministic run): the ticks whose last picture is written, and the pure choice of which pictures those are. No device, no file: the sink that reads the
// pictures back (host/live/shot_range_sink.h) asks `RangePictures` after each picture it draws.
#include <cstdint>
#include <optional>
#include <string>

namespace kamata::host {

// The pictures of ticks `first` to `last`, both included.
struct ShotRange {
  std::uint64_t first = 0, last = 0;
};

// "A-B", as the command line spells it.
inline std::string describe(const ShotRange& range) { return std::to_string(range.first) + "-" + std::to_string(range.last); }

// Which pictures of a run are the last of a tick of a range. With `picturesPerTick` pictures to a tick and the first of tick T drawn after T + 1 ticks have been stepped, the last picture of tick T is the Nth drawn with that count.
class RangePictures {
 public:
  RangePictures(const ShotRange& range, std::uint32_t picturesPerTick) : range_(range), perTick_(picturesPerTick < 1 ? 1 : picturesPerTick) {}

  // A picture was drawn with `ticksRun` ticks stepped so far (the picture is tick `ticksRun - 1`'s). Returns that tick when the picture is the last of it and the tick is in the range.
  std::optional<std::uint64_t> onPicture(std::uint64_t ticksRun) {
    if (ticksRun != ticksSeen_) {
      ticksSeen_ = ticksRun;
      inTick_ = 0;
    }
    ++inTick_;
    if (ticksRun == 0 || inTick_ != perTick_) return std::nullopt;
    const std::uint64_t tick = ticksRun - 1;
    if (tick < range_.first || tick > range_.last) return std::nullopt;
    return tick;
  }

 private:
  ShotRange range_;
  std::uint32_t perTick_;
  std::uint64_t ticksSeen_ = 0;   // the ticks stepped at the last picture
  std::uint32_t inTick_ = 0;      // the pictures drawn since that tick's first
};

}  // namespace kamata::host
