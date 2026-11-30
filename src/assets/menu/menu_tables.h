#pragma once
// The small tables the menus' kit and screens read from the user's executable (docs/status/k8/requests/h0-kit-tables.md, h1-lattice-and-text-readers.md, k3-hint-sprite-table.md), as plain data: the gauge's steps,
// the button-hint strip's sprite ids, the 3D letters' advances for the profile strip, the text routine's advances, the name entry's keyboard and default names, the colour presets, the status report's car rows and
// spinner. Their addresses are `MenuRelease::tables` (the release row), nothing of the game is in the program; the host copies the values into the kit's own types (assets does not include `ui`).
#include <array>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::size_t kMenuGaugeSteps = 20, kMenuHintRows = 2, kMenuHintWords = 9, kMenuTextFonts = 12, kMenuTextCells = 0x60;
inline constexpr std::size_t kMenuKeyboardBytes = 8 * 14, kMenuDefaultTeamBytes = 17, kMenuDefaultDriverBytes = 9, kMenuPresets = 4, kMenuPresetBytes = 12, kMenuCarRows = 32, kMenuSpinnerBytes = 4;
inline constexpr std::size_t kMenuCarRowHalves = 6;   // the car table's row (12 bytes) as halfwords: 0 the model, 1 the engine, 2 the team's voice entry, 4 the car's class and 5 its variant (what the car select hands the car's builder, `0x2694D0`)

struct MenuTableData {
  std::array<std::int32_t, kMenuGaugeSteps> gauge{};
  float gaugeDivisor = 0.0f;
  std::array<std::array<std::uint32_t, kMenuHintWords>, kMenuHintRows> hintSprites{};
  std::array<float, 256> profileAdvance{};   // by the character's byte: a signed offset into the 3D letters' advances (a terminator byte reads the entry before the table, as the game's loop does)
  float profileScale = 0.0f;
  std::array<std::array<std::int8_t, kMenuTextCells>, kMenuTextFonts> textAdvance{};   // by font % 12 and character: the text routine's advances
  std::array<std::uint16_t, kMenuTextFonts> textNarrow{};                              // by font % 12: a character's width in the narrow mode
  std::array<std::uint8_t, kMenuKeyboardBytes> keyboard{};
  std::array<std::uint8_t, kMenuDefaultTeamBytes> defaultTeamName{};     // the string with its terminator, the rest zero
  std::array<std::uint8_t, kMenuDefaultDriverBytes> defaultDriverName{};
  std::array<std::array<std::uint8_t, kMenuPresetBytes>, kMenuPresets> teamPresets{};
  std::array<std::array<std::uint16_t, kMenuCarRowHalves>, kMenuCarRows> carRows{};
  std::array<std::uint8_t, kMenuSpinnerBytes> statusSpinner{};
};

// Reads the tables at the addresses of `release.menu.tables` from the executable. Fails, saying the first address the image cannot answer, or for a gauge divisor that is not a positive number.
core::Outcome<MenuTableData> readMenuTables(const ExecutableImage& image, const ReleaseInfo& release);

// The layout and animation file's sections (`MenuRelease::layoutEntry`, an R5 pack of 15 sections; docs/status/k8/requests/k5-text-bank.md): each section's bytes as the file holds them (the offsets inside are
// relative to the section). Fails for an entry that is not a pack.
core::Outcome<std::vector<std::vector<std::uint8_t>>> readMenuLayoutSections(GameFiles& game);

}  // namespace kamata::assets
