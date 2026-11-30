#pragma once
// The pad map (docs/formats/ORACLE_TRACE.md, section 4): which admitted host sample the game read in each tick, from
// the cycle at which each tick read the pad.
#include <array>
#include <span>
#include <vector>

#include "oracle_import/oracle_trace.h"
#include "oracle_import/pad_log.h"

namespace kamata::oracle_import {

struct PadMap {
  // samples[port][tick]
  std::array<std::vector<PadSample>, 2> samples;
  std::size_t admissions_applied = 0;  // admissions some tick read; the rest came after the last read
};

// For each tick, the last admission of the port whose cycle is at most the tick's pad-read cycle. A tick that did not
// read the port keeps the previous sample; before the first admission the sample is `initial`.
PadMap mapPads(const OracleTrace& trace, std::span<const PadAdmission> admissions,
               const std::array<PadSample, 2>& initial);

}  // namespace kamata::oracle_import
