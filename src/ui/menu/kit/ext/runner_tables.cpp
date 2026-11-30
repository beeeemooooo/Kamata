#include "ui/menu/kit/ext/runner_tables.h"

namespace kamata::ui::menu::kit::ext::runner {

namespace {
constexpr std::uint32_t kOrderRow = 0x3053C8, kVariantRow = 0x305438;   // the sixth rows of the courses and of the times of day by round: the Grand Prix's random rounds are written here
}  // namespace

std::uint32_t tableWord(MenuKit& kit, std::uint32_t address) {
  const auto& outside = kit.state().outside;
  if (outside[outside_word::kGpShuffled] != 0) {
    if (address >= kOrderRow && address < kOrderRow + 16) return outside[outside_word::kGpOrder + (address - kOrderRow) / 4];
    if (address >= kVariantRow && address < kVariantRow + 16) return outside[outside_word::kGpVariant + (address - kVariantRow) / 4];
  }
  return kit.exeWord(address);
}

std::int32_t tableHalf(MenuKit& kit, std::uint32_t address) { return static_cast<std::int16_t>(kit.exeHalf(address)); }

float tableReal(MenuKit& kit, std::uint32_t address) { return kit.exeReal(address); }

}  // namespace kamata::ui::menu::kit::ext::runner
