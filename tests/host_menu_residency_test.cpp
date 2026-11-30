// K8 menus V5: the page-scoped residency rule of the options menu's deferred picture files (host/menu_layers.h `residentFiles`, `sendsDeferred`; `MenuLayers::observe` applies them at every tick). The files 800 to 807
// count as resident only while one of the sending pages (controller 1 and 2 setup, screen position, brightness) runs: sending page -> options menu -> sound page must not show them again. No GPU, no disc.
#include <array>
#include <cstdint>
#include <vector>

#include "check.h"
#include "host/menu_layers.h"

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
  return g_failures == 0 ? 0 : 1;
}
