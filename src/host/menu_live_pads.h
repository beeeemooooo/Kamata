#pragma once
// The two pads' live set-up the menus' first tick copies into the record (`MenuContext::livePadConfig`, the 0xB8 bytes at `0x1DBFAF0`; `0x27A1A8` in docs/status/k8/k5.md item 2): the game's own control setup record for
// both players, as the owner's recorded races hold it (`defaultPadSetups`), written in the game's layout (`sim::padSetupToRecord`). Its own file because it includes the simulation and the menu screen does not.
#include "core/live_pad_setups.h"

namespace kamata::host {

core::LivePadSetups menuLivePadConfig();

}  // namespace kamata::host
