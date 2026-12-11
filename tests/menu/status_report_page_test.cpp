// The status report's page (0x24DE90, states 4 and 5) over made-up words: its glow, the oval `0x25A110(0x104, 0x8C, 0x140, 0xB0)` (the call at 0x24E4AC, its return address 0x24E4B4).
// The page once recorded the call with `MenuKit::directPacket`, which keeps the packet's words in the call's `extra` and its integers empty, so the layer's oval read half-axes of 0 round (0, 0): a quarter
// of the picture went black and a light wedge, ending at the 4:3 screen's right edge, filled the lower right of a wide window. Every other page that calls the oval records it as a race helper
// (`kit::ext::race::helper`: the address in `ints[0]`, the arguments after it); this test holds the status page to the same record.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "ui/menu/machine/menu_machine.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
using kamata::view::MenuCall;
using kamata::view::MenuPrimitive;

class Fake : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn fn, std::span<const std::int32_t>) override { return fn == SoundFn::MusicQuery ? 4 : 0; }
  std::uint32_t random(Site) override { return 0; }
  std::int32_t loader(Site, LoaderFn, std::span<const std::int32_t>) override { return 1; }
};

struct Rig {
  Fake services;
  KitTables tables;
  CallRecorder recorder;
  kamata::career::Record record{};
  kamata::view::MenuCallFrame frame;
  MenuState state = makeMenuStart();
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  Rig() { tables.gaugeDivisor = 1000.0f; }
  MenuResult step(const char* name) {
    frame.clear();
    recorder.reset();
    MenuKit kit(state, pads, context);
    const std::size_t row = static_cast<std::size_t>(findScreenByName(name));
    return screenRegistry()[row].step(kit, row);
  }
};

constexpr std::uint32_t kOvalAddress = 0x25A110, kOvalCallSite = 0x24E4B4;

// The calls of the oval a tick of the page records.
std::vector<MenuCall> ovalCalls(std::uint32_t state) {
  Rig r;
  r.state.block[word::kState] = state;
  r.step("status_report");
  std::vector<MenuCall> out;
  for (const MenuCall& c : r.frame.calls)
    if (c.primitive == MenuPrimitive::DirectPacket && c.ints[0] == kOvalAddress) out.push_back(c);
  return out;
}

void theGlowIsTheOvalWithItsArguments() {
  for (const std::uint32_t state : {4u, 5u}) {
    const std::vector<MenuCall> calls = ovalCalls(state);
    CHECK(calls.size() == 1);
    if (calls.size() != 1) continue;
    const MenuCall& c = calls[0];
    CHECK(c.site == kOvalCallSite && c.intCount == 5);   // the address and four arguments: a call with fewer is not drawn (menu_race_helpers.cpp)
    CHECK(c.ints[1] == 0x104 && c.ints[2] == 0x8C && c.ints[3] == 0x140 && c.ints[4] == 0xB0);   // half-axes 260 and 140 round (320, 176)
  }
}

}  // namespace

int main() {
  theGlowIsTheOvalWithItsArguments();
  if (g_failures != 0) {
    std::printf("menu status report page: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("menu status report page: all checks passed\n");
  return 0;
}
