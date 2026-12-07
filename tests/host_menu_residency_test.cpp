// K8 menus V5: the page-scoped residency rule of the options menu's deferred picture files (host/menu_layers.h `residentFiles`, `sendsDeferred`; `MenuLayers::observe` applies them at every tick). The files 800 to 807
// count as resident only while one of the sending pages (controller 1 and 2 setup, screen position, brightness) runs: sending page -> options menu -> sound page must not show them again. No GPU, no disc.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/release.h"
#include "check.h"
#include "host/menu_layers.h"
#include "host/menu_services.h"
#include "ui/menu/kit/ext/car_scene_load.h"

int g_failures = 0;

namespace {

using namespace kamata;

constexpr std::uint32_t kGroup = 0x0000;
constexpr std::uint32_t screenOf(std::uint32_t page) { return (kGroup << 16) | page; }

}  // namespace

int main() {
  const std::array<std::uint32_t, 2> deferred = {800, 8};
  const std::array<std::uint32_t, 4> sending = {screenOf(6), screenOf(7), screenOf(9), screenOf(0xA)};
  const std::vector<std::uint32_t> loaded = {799, 800, 801, 802, 807, 808};

  CHECK(host::sendsDeferred(sending, screenOf(6)));
  CHECK(host::sendsDeferred(sending, screenOf(0xA)));
  CHECK(!host::sendsDeferred(sending, screenOf(5)));
  CHECK(!host::sendsDeferred(sending, screenOf(8)));

  const std::vector<std::uint32_t> without = {799, 808};
  CHECK(host::residentFiles(loaded, deferred, false) == without);
  CHECK(host::residentFiles(loaded, deferred, true) == loaded);
  CHECK(host::residentFiles({}, deferred, true).empty());

  // The transition: controller 1 (sends) -> options (state 0, loads again, same list) -> sound page. The decision follows the page each tick, with no memory of an earlier send.
  const std::array<std::uint32_t, 4> pages = {6, 5, 8, 9};
  const std::array<bool, 4> shown = {true, false, false, true};
  for (std::size_t i = 0; i < pages.size(); ++i) {
    const bool sent = host::sendsDeferred(sending, screenOf(pages[i]));
    CHECK(sent == shown[i]);
    CHECK((host::residentFiles(loaded, deferred, sent) == loaded) == shown[i]);
  }
  // D1679: a page's packet writer `0x258350(n)` sends file 799 + n - 0x14 again, which makes its pictures the chip's last (brightness: slot 0x14, the bars `0x32` and `0x33` are entry 799's, not 800's).
  const assets::MenuRelease::SendTable table{.firstFile = 799, .firstSlot = 0x14, .count = 9};
  const auto frameOf = [](std::initializer_list<std::uint32_t> slots) {
    view::MenuCallFrame frame;
    for (const std::uint32_t slot : slots) {
      view::MenuCall call;
      call.primitive = view::MenuPrimitive::DirectPacket;
      call.ints[0] = 0x258350;
      call.extra[0] = slot;
      frame.calls.push_back(call);
    }
    view::MenuCall other;   // another direct packet of the frame is not a send
    other.primitive = view::MenuPrimitive::DirectPacket;
    other.ints[0] = 0x25B730;
    other.extra[0] = 0x15;
    frame.calls.push_back(other);
    return frame;
  };
  using Files = std::vector<std::uint32_t>;
  CHECK(host::filesSentBy(frameOf({0x14}), table) == Files{799});
  CHECK(host::filesSentBy(frameOf({0x17, 0x14}), table) == (Files{802, 799}));   // the controller page: the pad's picture, then the bar's, in call order
  CHECK(host::filesSentBy(frameOf({}), table).empty());
  CHECK(host::filesSentBy(frameOf({0x13}), table).empty() && host::filesSentBy(frameOf({0x14 + 9}), table).empty());   // outside the nine files
  CHECK(host::filesSentBy(frameOf({0x14}), {}).empty());   // no table
  const Files all = {799, 800, 801, 802, 803, 804, 805, 806, 807};
  CHECK(host::sentLast(all, {799}) == (Files{800, 801, 802, 803, 804, 805, 806, 807, 799}));
  CHECK(host::sentLast(all, {802, 799}) == (Files{800, 801, 803, 804, 805, 806, 807, 802, 799}));   // each in turn: the last sent is the chip's last
  CHECK(host::sentLast(all, {}) == all && host::sentLast(all, {900}) == all);
  CHECK(host::sentLast(host::residentFiles(all, deferred, false), {799}) == Files{799});   // not sending: only 799 resident

  // D2009, the VS menu: its entry's load (887 to 895, heap 2) copies its addresses over the slots, and stays under the menu's heap mark when the car page loads 744 into the same heap.
  const std::array<std::uint32_t, 2> sendLoads = {799, 887};
  CHECK(host::sendTableOf({}, table, sendLoads).firstFile == 799);                       // neither loaded: the table's own
  CHECK(host::sendTableOf({521, 522, 523}, table, sendLoads).firstFile == 799);          // another screen's load (load game's card panel sends 0x14 there): unchanged
  CHECK(host::sendTableOf(all, table, sendLoads).firstFile == 799);                      // the options' load
  const Files vsLoaded = {887, 888, 889, 890, 891, 892, 893, 894, 895, 744};
  CHECK(host::sendTableOf(vsLoaded, table, sendLoads).firstFile == 887);                 // the VS menu's load, the car page's above it
  CHECK(host::filesSentBy(frameOf({0x14}), host::sendTableOf(vsLoaded, table, sendLoads)) == Files{887});
  CHECK(host::sentLast(vsLoaded, {887}) == (Files{888, 889, 890, 891, 892, 893, 894, 895, 744, 887}));   // the panel's picture is the chip's last

  const assets::MenuRelease::HeapMarkLoad mark{.heap = 2, .first = 887, .count = 9, .aboveFirst = 744, .aboveCount = 1};
  // The release table's load above the mark is the car scene's first entry the menus load (`ui::menu::kCarSceneEntry`): the two name one number from two layers.
  for (const assets::ReleaseInfo& release : assets::knownReleases()) CHECK(release.menu.vsHeapMark.aboveFirst == static_cast<std::uint32_t>(ui::menu::kCarSceneEntry));
  CHECK(mark.aboveFirst == static_cast<std::uint32_t>(ui::menu::kCarSceneEntry));
  const auto load = [](host::HostMenuServices& s, std::int32_t first, std::int32_t count, std::int32_t heap) {
    const std::array<std::int32_t, 3> args = {first, count, heap};
    s.loader(0, ui::menu::LoaderFn::ResourceLoad, args);
  };
  {
    host::HostMenuServices s;   // without the mark (every screen but the VS menu's run before D2009): a load into a heap replaces it
    s.quiet(true);
    load(s, 887, 9, 2);
    load(s, 744, 1, 2);
    CHECK(s.loadedEntries() == Files{744});
  }
  {
    host::HostMenuServices s;
    s.quiet(true);
    s.useHeapMark(mark);
    load(s, 887, 9, 2);
    load(s, 744, 1, 2);
    CHECK(s.loadedEntries() == vsLoaded);   // the car page's load above the mark
    load(s, 744, 1, 2);
    CHECK(s.loadedEntries() == vsLoaded);   // its next poll
    load(s, 672, 2, 2);                     // another load into the heap (load game's card list `0x274120(0x2A0, 2, 2)`, after the VS menu): both replaced
    CHECK(s.loadedEntries() == (Files{672, 673}));
    load(s, 521, 3, 2);
    load(s, 744, 1, 2);                     // the car page's load without the VS menu's under it replaces as before
    CHECK(s.loadedEntries() == Files{744});
  }
  return g_failures == 0 ? 0 : 1;
}
