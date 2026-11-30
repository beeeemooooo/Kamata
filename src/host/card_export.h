#pragma once
// Export of the careers as the game's memory card folder (docs/formats/SAVE.md sections 1 and 6): the data file, `icon.sys` and the three icons.
// The icons are not made here: they are sections of the disc's pack (R5.ALL entry 886, two sets), which the caller reads and hands over as bytes.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/status.h"
#include "host/career_file.h"

namespace kamata::host {

// One icon set: `icon.sys` and `icon1.ico` to `icon3.ico`.
struct IconSet {
  std::vector<std::uint8_t> iconSys;
  std::array<std::vector<std::uint8_t>, 3> icons;
};

// The two sets of the pack: [0] for a career below Grand Prix class 5, [1] from class 5 on.
using IconSets = std::array<IconSet, 2>;

// Writes the card folder `folder` (made when missing): the icon set that the data file's flag names (`icon.sys`, `icon1.ico` to `icon3.ico`), then the data file under
// `dataFileName`, as the game orders them. Each file is written through a temporary file. Fails, naming the file, on the first write that fails; fails before writing when no career is used.
core::Status exportCardFolder(const std::string& folder, const std::string& dataFileName, const Careers& careers, const IconSets& icons);

}  // namespace kamata::host
