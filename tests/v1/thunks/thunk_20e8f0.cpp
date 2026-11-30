#include "search_io.h"

namespace kamata::v1 {

// sim::stepSegmentSearch on the search record at a0 (search_map.h; search_io.h has the glue); the segment found is returned in v0.
void thunk_20e8f0(Call& call) {
  if (const std::optional<std::int32_t> node = searchSegmentOf(call, call.argument(0))) call.setResult(*node);
}

}  // namespace kamata::v1
