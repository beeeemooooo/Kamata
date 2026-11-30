#include "node_flags_record.h"

namespace kamata::v1 {

// firstFlaggedNode with bit 12 (0x2992F8 is the same with bit 13): node_flags_record.h. The original puts the nodes in order by calling
// 0x2990C8 on two words of its stack, which only it reads afterwards; the result is returned in v0.
void thunk_299268(Call& call) { findFlaggedNode(call, 12); }

}  // namespace kamata::v1
