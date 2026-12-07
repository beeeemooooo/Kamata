#pragma once
// The tables the menu screens read from the user's executable, in one place (the kit's `KitTables::exe`). Nothing here is the game's data written in Kamata's source: the production reader (lane R, request
// docs/status/k8/requests/u1a-names-tables.md) and the test module (`tests/menu/exe_image.*`, `readExeTables`) fill it from the executable. It began as the name-entry screen's tables (U1a, "NamesTables") and grew
// with the status report's (the car table, the spinner, the new record's defaults); it was renamed by K8 K4 to say what it is. The save store is not here any more: it is `MenuContext::store`.
#include <array>
#include <cstdint>
#include <memory>

#include "career/new_record.h"

namespace kamata::ui::menu::kit::ext::exe {

inline constexpr std::size_t kKeyboardColumns = 14;   // the pages' width: a key is `keyboard[(page + row) * 14 + column]`
inline constexpr std::size_t kKeyboardRows = 8;
inline constexpr std::size_t kPresetCount = 4;        // the team colour presets: 12 bytes each (four lines of RGB)
inline constexpr std::size_t kCarRowHalves = 6;      // the car table's 12-byte row as halfwords (assets::kMenuCarRowHalves)
inline constexpr std::size_t kCarRowClass = 4, kCarRowVariant = 5;   // the halfwords of a car row the builder and the VS menu read for the class and the variant
inline constexpr std::size_t kCarRows = 32;           // rows of the car table kept (the record's car index is below the game's 18 cars plus the specials)

// Random access to the user's executable image by the game's RAM address: the way a screen reads a table of the game by address and stride (integer words, halfwords, bytes, floats; a table of pointers to strings is
// read as words and the pointer used as an executable text reference). Production backs it with the assets lane's reader, the test module with the executable image. A screen reaches it through
// `MenuKit::exeWord` and its siblings; with no reader wired they answer 0 and a row that depends on them is not proved.
class ExeReader {
 public:
  virtual ~ExeReader() = default;
  virtual std::uint8_t byte(std::uint32_t address) const = 0;
  virtual std::uint16_t half(std::uint32_t address) const = 0;
  virtual std::uint32_t word(std::uint32_t address) const = 0;
  virtual float real(std::uint32_t address) const = 0;
};

// The car table `0x304A48`: a row's halfwords (0 the model, 1 the engine, 2 the team's voice entry, 4 the class, 5 the variant).
using CarRows = std::array<std::array<std::uint16_t, kCarRowHalves>, kCarRows>;

struct ExeTables {
  // The image itself, for tables no field below names (the runner's course list, captions, music and sound entries).
  const ExeReader* image = nullptr;
  // Name entry: the keyboard's character grid, 8 rows of 14 characters, the executable's own string at 0x32E680 (a space is a blank key).
  std::array<std::uint8_t, kKeyboardColumns * kKeyboardRows> keyboard{};
  // Name entry: the names a fresh entry shows when its own is empty (the strings at 0x32E6F8 and 0x32E708), with their terminators.
  std::array<std::uint8_t, 17> defaultTeamName{};
  std::array<std::uint8_t, 9> defaultDriverName{};
  // Name entry: the team colour presets (0x3055F8): `team_colours[slot]` is set from one of these when the colour page is confirmed.
  std::array<std::array<std::uint8_t, 12>, kPresetCount> teamPresets{};
  // Status report: the table the report reads by the record's car (`0x304A48`, rows of 12 bytes; the report reads three halfwords of a row: the model the loader takes, the paint it loads and the voice entry of
  // the letter) and the four characters its waiting text cycles through (`0x333D28`).
  CarRows carRows{};   // a row's halfwords: 0 the model, 1 the engine, 2 the team's voice entry, 4 the class, 5 the variant
  std::array<std::uint8_t, 4> statusSpinner{};
  // Difficulty exit: the new record's defaults, one template a difficulty, from the executable (`career::fresh_record` joins one with the difficulty chosen); null where no reader ran, then the difficulty screen's
  // exit writes the difficulty alone. Shared so that the tables stay cheap to copy.
  std::shared_ptr<const career::RecordDefaults> recordDefaults;
};

}  // namespace kamata::ui::menu::kit::ext::exe
