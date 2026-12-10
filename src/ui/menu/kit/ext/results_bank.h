#pragma once
// The sound driver's voice bank loads and the calls around them that the menus make (K8 U6): `0x299F50` (the status report's car voice) and `0x29A0E0` (the results' bank, the Grand Prix standings `0x26C030` state
// 0xE) are the same three-step machine over different entries and step words; `0x29A230` and `0x29A1F0` are the stop and the release around the standings' page. Each is a function of the game's sound library: the
// port makes only the calls the oracle logs at the menu code's sites or as the loader's polls (the library's own calls inside them are filtered by the walks as the library's; the host's sound keeps no state
// they change). Proved by W7 (the status report's voice) and W40 (run `k8-u6-h6`, ticks 5592 to 5607); the step machine by `menu_results_bank_unit`.
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::bank {

// The sites of one voice load's two logged calls: its stream wait's start and its poll of the bank's load (`LoaderFn::BankLoad`).
struct VoiceLoadSites {
  Site streamWait;
  Site loadPoll;
  // `0x29A0E0`'s step 0 ends by setting the reverb's depth on both halves (`0x295C58(half, 0x1FFF, 0x1FFF, -1)`, Kamata#23: the results' announcer); `0x299F50` sets none. The two calls' sites, 0: no call.
  Site reverbDepth[2] = {0, 0};
  std::int32_t depth = 0;
};

// One step of a voice bank load, one call a tick, over the caller's step word (`step`, the game's own word: one machine per word, never two at once). Step 0 stops the music (a library call), starts the stream wait
// and the library's resets; step 1 polls the load `0x2A00D8(entry, 3, 0)` until it is done; step 2 sets the bank up (library calls) and ends, the step word back at 0. 1 on the call that ends, else 0. A step word
// past 2 is not one the game writes: it stays and the load never ends (the walk then fails on the missing polls).
int voiceLoadStep(MenuKit& kit, std::uint32_t& step, const VoiceLoadSites& sites, int entry);

// `0x29A0E0`: the results' bank (entry 0x3D7) over its step word `0x3343BC` (`outside_word::kResultsBankStep`).
int resultsBankLoad(MenuKit& kit);

// `0x29A230`: the race's voices and stream end (`0x2A06B8`, `0x2A13A0`, library calls), the stream wait starts (a loader poll at its own site), the library's resets, then a tail call of `0x2A0F30` whose return
// address is the caller's: `tailSite`. Its arguments (a buffer address of the library and its size) are host values: the call is made without them.
void voicesStop(MenuKit& kit, Site tailSite);

// `0x29A1F0`: the results' bank released, a tail call of `0x2A0368(0x3D7)` whose return address is the caller's: `tailSite`.
void resultsBankRelease(MenuKit& kit, Site tailSite);

}  // namespace kamata::ui::menu::kit::ext::bank
