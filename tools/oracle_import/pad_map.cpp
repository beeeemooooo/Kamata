#include "oracle_import/pad_map.h"

namespace kamata::oracle_import {

PadMap mapPads(const OracleTrace& trace, std::span<const PadAdmission> admissions,
               const std::array<PadSample, 2>& initial) {
  PadMap map;
  for (std::size_t port = 0; port < 2; ++port) {
    std::vector<const PadAdmission*> mine;
    for (const PadAdmission& a : admissions)
      if (a.port == static_cast<int>(port)) mine.push_back(&a);

    PadSample current = initial[port];
    std::size_t next = 0;
    map.samples[port].reserve(trace.ticks.size());
    for (const OracleTick& tick : trace.ticks) {
      const std::uint64_t read_at = tick.pad[port].cycle;
      if (read_at != 0) {
        while (next < mine.size() && mine[next]->cycle <= read_at) current = mine[next++]->sample;
      }
      map.samples[port].push_back(current);
    }
    map.admissions_applied += next;
  }
  return map;
}

}  // namespace kamata::oracle_import
