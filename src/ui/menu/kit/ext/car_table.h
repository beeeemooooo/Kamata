#pragma once
// The executable's car table and car names, as the menus read them (K8 U5: one read path for the garage, the factory and the turntable; the other screens still name the addresses themselves, register row
// D1946). The table `0x304A48` has 12 bytes a row: halfword 0 the car's model, halfword 1 its engine, 2 the team (its voice bank), then the class and the variant; the names `0x304B90` are 0x18 bytes each, by
// model. The rows are read once with the menus' tables (`ExeTables::carRows`, parsed by the production reader or the test module); with no tables wired a row reads 0, as the executable reader's halfwords do.
#include <cstddef>
#include <cstdint>

#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::car_table {

inline constexpr std::uint32_t kTable = 0x304A48, kRowBytes = 12, kNames = 0x304B90, kNameBytes = 0x18;
// The second table `0x304D89`, 0x2E bytes a row: the class's text at +0, its name kind +0xA, its class +0xB, ... and the three ratings (signed bytes: acceleration, speed, handling) at +0x29.
inline constexpr std::uint32_t kSpecTable = 0x304D89, kSpecRowBytes = 0x2E, kSpecRatings = 0x29;
inline constexpr int kListedRows = 0x12;   // the rows the garage's car view and the factory's car page list (the specials after them are not listed)
// A row's halfwords (`ExeTables::carRows`): 0 the model, 1 the engine, 2 the team (its voice bank).
inline constexpr std::size_t kModelColumn = 0, kEngineColumn = 1, kTeamColumn = 2;

// A halfword of a row (`row` wraps at the rows kept, `exe::kCarRows`, as the record's car index does in the screens that read it).
inline std::uint16_t half(const exe::ExeTables& tables, std::uint32_t row, std::size_t column) { return tables.carRows[row % exe::kCarRows][column]; }
inline std::uint16_t half(const MenuKit& kit, std::uint32_t row, std::size_t column) {
  const exe::ExeTables* tables = kit.context().tables.exe;
  return tables ? half(*tables, row, column) : 0;
}
inline std::uint32_t modelOf(const MenuKit& kit, std::uint32_t row) { return half(kit, row, kModelColumn); }
inline std::uint32_t engineOf(const MenuKit& kit, std::uint32_t row) { return half(kit, row, kEngineColumn); }
inline std::uint32_t nameAddress(std::uint32_t model) { return kNames + kNameBytes * model; }
inline std::uint32_t nameText(std::uint32_t model) { return exeText(nameAddress(model)); }

}  // namespace kamata::ui::menu::kit::ext::car_table
