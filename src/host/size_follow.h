#pragma once
// The size policy of the windowed run (K10 B6, register D80): how the picture follows the window. No SDL, no device: the window's size and the picture's are inputs, the answer is what to do, so a CPU
// test covers it. `WindowHost` (src/host/live/live_run.cpp) asks it each picture and does what it says to the swap chain and the recorders.
//  - A window with no pixels (minimised) has nothing to draw: the loop waits (`SizeKind::Minimised`).
//  - A window whose size is not the picture's: the swap chain and the recorders are made again at the window's size (`SizeKind::Resized`).
//  - Otherwise nothing.
// `--resize-at N W H` (a developer's check; no one drags a hidden window): after N pictures the window is asked to be W x H once.
#include <cstdint>
#include <optional>

#include "core/outcome.h"
#include "core/status.h"
#include "host/options.h"
#include "host/race_loop.h"

namespace kamata::host {

// What to do about a window of `windowWidth` x `windowHeight` pixels when the picture is `pictureWidth` x `pictureHeight`.
SizeFollow decideSizeFollow(std::uint32_t windowWidth, std::uint32_t windowHeight, std::uint32_t pictureWidth, std::uint32_t pictureHeight);

// After the swap chain was resized to the window's size it must say so: a chain that stays another size (the system refused) would draw into a picture the recorders were not made for.
core::Status checkChainFollowed(std::uint32_t chainWidth, std::uint32_t chainHeight, std::uint32_t wantedWidth, std::uint32_t wantedHeight);

// The scheduled resize: due once, at the first picture number at or after `afterPictures`.
class ScheduledResize {
 public:
  explicit ScheduledResize(std::optional<ResizeAt> at) : at_(at) {}
  // The size to ask the window for before picture number `pictures`, once; none otherwise.
  std::optional<ResizeAt> due(std::uint64_t pictures);

 private:
  std::optional<ResizeAt> at_;
};

}  // namespace kamata::host
