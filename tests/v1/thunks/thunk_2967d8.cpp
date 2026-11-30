#include "sound_map.h"

namespace kamata::v1 {

// Stops the handle a0 (sim::stopHandleAt): when it holds a voice and is playing, the voice is released; the result in v0 is the release's, else 0.
void thunk_2967d8(Call& call) {
  GuestSoundTables tables(call);
  const bool stopped = sim::stopHandleAt(tables, call.argument(0));
  tables.flush();
  call.setResult(stopped ? 1 : 0);
}

}  // namespace kamata::v1
