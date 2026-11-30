#pragma once
// Fukami's pad recording and the pad lines of its bound workload, read as the host samples they carry (docs/formats/
// ORACLE_TRACE.md, section 4). Only the fields the pad map needs are read.
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "core/outcome.h"

namespace kamata::oracle_import {

struct PadSample {
  bool connected = false;
  bool analog_sticks = false;
  std::uint32_t buttons = 0;
  std::array<float, 6> axes{};  // left X, left Y, right X, right Y, left trigger, right trigger

  bool operator==(const PadSample&) const = default;
};

struct PadAdmission {
  std::uint64_t cycle = 0;  // from this guest cycle on, reads of `port` return `sample`
  int port = 0;
  PadSample sample;
};

// One line of pad.jsonl: {"cycle":C,"sequence":S,"port":P,"sample":"<13 fields>","start":N}. Exactly 13 fields:
// connected, device id (hex), buttons (hex), six axes, analog sticks, analog triggers, rumble, dead zone.
core::Outcome<PadAdmission> parsePadLine(std::string_view line);

// The whole file; blank lines are skipped. Cycles must not decrease within a port.
core::Outcome<std::vector<PadAdmission>> parsePadLog(std::string_view text);

// The `pad_initial <port> <13 fields>` lines of a bound workload: the sample before the first admission. A port with no
// line starts disconnected; a malformed line is an error, not a skipped one.
core::Outcome<std::array<PadSample, 2>> parsePadInitial(std::string_view workloadText);

}  // namespace kamata::oracle_import
