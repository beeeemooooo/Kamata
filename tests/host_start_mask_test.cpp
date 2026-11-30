// The Start mask (src/host/start_mask.h; docs/behaviour/race-flow-host.md 5): the press that entered a screen is hidden from it until it has been let go, and a new press is the player's. No disc, no window.
#include <cstdio>

#include "check.h"
#include "host/control_state.h"
#include "host/start_mask.h"

int g_failures = 0;

using namespace kamata;

int main() {
  host::StartMask mask;
  host::ControlState down;
  down.start = true;
  CHECK(mask.apply(down).start);   // not armed: nothing is hidden
  mask.arm();
  CHECK(!mask.apply(down).start && mask.armed());
  host::ControlState enter = down;
  enter.start = false;
  enter.confirm = true;
  CHECK(!mask.apply(enter).confirm && mask.armed());   // Enter is both
  CHECK(!mask.apply({}).start && !mask.armed());       // let go: disarmed
  CHECK(mask.apply(down).start);                       // and a new press is the player's
  if (g_failures != 0) return 1;
  std::printf("host_start_mask_unit: all checks passed\n");
  return 0;
}
