#include "sound_map.h"

namespace kamata::v1 {

// The halfword at +6 of sound group a0's record (the group's wait in ticks, as the announcer's queue reads it: sim::stepAnnouncerQueue's `groupWait`). The sim's group record does not
// carry it (the loader keeps no such field yet), so the thunk reads the memory.
void thunk_293f20(Call& call) { call.setResult(call.readU16(sound_memory::kGroups + call.argument(0) * sound_memory::kGroupStride + 6)); }

}  // namespace kamata::v1
