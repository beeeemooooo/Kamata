#pragma once
// How the game's menus reach the flow (fast boot, docs/status/k8/fast-boot.md): the windowed run builds them on a worker behind the menus' entry, as the game loads them behind its menu entry
// (`0x24D1D8`, `MenuEntryFlowScreen`: the loader `0x24C838` runs from the entry's first tick; owner 2026-11-24, "load when the original game does it"). The entry says when it has begun (`begin`) and asks
// when it needs them: `poll` never waits, `finish` waits. Once ready, both return the same parts, which outlive the flow; a setup that failed returns its cause,
// every time it is asked.
#include "core/outcome.h"
#include "host/menu_parts.h"

namespace kamata::host {

class MenuArrival {
 public:
  virtual ~MenuArrival() = default;
  // The menus' entry from the title has begun: the build starts, unless it has (idempotent). `poll` and `finish` start it too, so a caller that never says it has begun still gets the menus (the only such callers are the tests that drive a `MenuLoader` through `finish`: the entry always calls `begin` first, `host_menu_entry` checks it).
  virtual void begin() = 0;
  // The menus' parts when they are ready, else null (still loading). A failure is the setup's.
  virtual core::Outcome<const MenuParts*> poll() = 0;
  // The menus' parts, waited for. A failure is the setup's.
  virtual core::Outcome<const MenuParts*> finish() = 0;
};

}  // namespace kamata::host
