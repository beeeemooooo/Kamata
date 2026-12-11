#pragma once
// The frame latency of a windowed run (K10 demo race, docs/status/k10/demo-race.md): how many pictures the CPU may be ahead of the display, the swap chain's maximum frame latency. 1 runs the CPU and
// the GPU of a picture in series (the lowest input latency); 2 overlaps the next picture's CPU work with this one's GPU work, at up to one picture more of input latency. On the Steam Deck the GPU's clock
// governor holds a low clock and idles between pictures, so at 1 busy moments drop pictures and 2 removes the drops (owner, 2026-11-30: "2 frames on Deck"); the Apple GPU's governor does the same (K13 phase 3). So the
// default is decided, not fixed: 2 under Wine or Proton (the Deck) and on the Metal backend (the Mac), 1 on Windows with Direct3D 12. The player's kamata.ini (`[display] frame_latency`) and the developer's `--frame-latency` both override it. A pure function of its values, tested with no window.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace kamata::host {

// What a setting or a switch asks: Auto leaves it to `frameLatencyFor`.
enum class FrameLatencySetting : std::uint8_t { Auto, One, Two };

// Where a request came from, for the run's report (the command line wins over the ini, which wins over the default).
enum class FrameLatencySource : std::uint8_t { Default, Ini, CommandLine };

struct FrameLatencyRequest {
  FrameLatencySetting setting = FrameLatencySetting::Auto;
  FrameLatencySource source = FrameLatencySource::Default;
  bool operator==(const FrameLatencyRequest&) const = default;
};

// The setting a word of kamata.ini names ("auto", "1", "2"), none for any other word.
inline std::optional<FrameLatencySetting> frameLatencySettingNamed(std::string_view word) {
  if (word == "auto") return FrameLatencySetting::Auto;
  if (word == "1") return FrameLatencySetting::One;
  if (word == "2") return FrameLatencySetting::Two;
  return std::nullopt;
}

struct FrameLatencyChoice {
  std::uint32_t pictures = 1;   // the swap chain's maximum frame latency (the recorders have two frame slots, so 2 at most)
  std::string description;      // one phrase for the run's report: "frame latency 2 (auto: under Wine or Proton)"
};

// The number a request comes to is `host::live::frameLatencyFor` (host/live/device_support.h: it takes the built backend, which the host's libraries outside live/ do not see).

}  // namespace kamata::host
