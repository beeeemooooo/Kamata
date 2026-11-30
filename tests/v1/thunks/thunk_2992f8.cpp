#include "node_flags_record.h"

namespace kamata::v1 {

// firstFlaggedNode with bit 13 (0x299268 is the same with bit 12); see node_flags_record.h.
void thunk_2992f8(Call& call) { findFlaggedNode(call, 13); }

}  // namespace kamata::v1
