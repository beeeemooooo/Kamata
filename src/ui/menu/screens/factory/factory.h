#pragma once
// Screen 16, the factory (car pattern, colour, wheels) (docs/behaviour/menus/factory.md): the main page (state 0), the name entries (1 and 2), the colour page (3), the car number editor (4) and the car page (6).
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::ui::menu {

MenuResult stepFactory(MenuKit& kit, std::size_t row);

namespace factory {

// The screen's own words the walks mirror, in order (its pool's first words, `FactoryPool` in factory_internal.h): the car page's five gp words 0x3342DC to 0x3342EC, its backups 0x1E30B90 to 0x1E30C37 (42 words),
// the number editor's step 0x3349C8, its machine's record 0x1DAC350 to 0x1DAC35C and its five animations, entries 4 to 8 of the table 0x1DABEC0 (0x1DABF20 to 0x1DABF8F).
inline constexpr std::size_t kPoolWords = 5 + 42 + 1 + 4 + 30;
inline constexpr std::array<std::uint32_t, kPoolWords> kPoolAddresses = [] {
  std::array<std::uint32_t, kPoolWords> out{};
  std::size_t i = 0;
  for (std::uint32_t a = 0x3342DC; a <= 0x3342EC; a += 4) out[i++] = a;
  for (std::uint32_t a = 0x1E30B90; a < 0x1E30C38; a += 4) out[i++] = a;
  out[i++] = 0x3349C8;
  for (std::uint32_t a = 0x1DAC350; a < 0x1DAC360; a += 4) out[i++] = a;
  for (std::uint32_t a = 0x1DABF20; a < 0x1DABF98; a += 4) out[i++] = a;
  return out;
}();
// The car page's two polls of a paint load (`0x274240(model, index % 3, index / 3)`): the machine's load of state 6 (`0x28F580`) and the car sub-page's reload (`0x28E148` page 5). The host's answer waits there
// for the scene's set of the page's car (D1946).
inline constexpr Site kPaintLoadSite = 0x290018, kCarPaintReloadSite = 0x28F4A4;
// The words the walks' screen-word control changes: the car page's page word (`0x3342DC`) for the car page's rows, the number editor's number (its record's fourth word, `0x1DAC35C`) for the editor's rows
// (checked against the pool's layout in factory_internal.h).
inline constexpr std::size_t kPageWord = 0;
inline constexpr std::size_t kNumberWord = 5 + 42 + 1 + 3;

}  // namespace factory

}  // namespace kamata::ui::menu
