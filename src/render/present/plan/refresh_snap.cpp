#include "render/present/plan/refresh_snap.h"

#include <algorithm>
#include <cstdlib>

namespace kamata::render {

core::Nanoseconds snapToRefresh(core::Nanoseconds next, core::Nanoseconds period, core::Nanoseconds start, const RefreshSnapHistory& last) {
  if (!last.valid || last.period != period || period <= 0) return next;
  const core::Nanoseconds untilNext = next - start;   // in (0, period]
  const core::Nanoseconds margin = period / 4;
  if (untilNext > margin && untilNext <= period - margin) return next;   // inside a cell: the grid's rule is not in doubt
  const core::Nanoseconds edge = untilNext < period - untilNext ? next : next - period;   // the edge the start is near; the picture is predicted at it (a start before it) or a period after
  const core::Nanoseconds periods = std::max<core::Nanoseconds>(1, (start - last.start + period / 2) / period);
  const core::Nanoseconds expected = last.refresh + periods * period;
  const core::Nanoseconds awayFromBefore = std::llabs(edge - expected), awayFromAfter = std::llabs(edge + period - expected);
  if (awayFromBefore == awayFromAfter) return next;   // no cadence to go by: the grid's rule
  return awayFromBefore < awayFromAfter ? edge : edge + period;
}

}  // namespace kamata::render
