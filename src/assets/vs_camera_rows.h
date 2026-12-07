#pragma once
// The camera rows of the VS car page (D2009, `0x2B4458`), read from the user's executable. The page hands `0x220E10` the address of the row of its car (`0x314330 + 0x20 * row` for the rows below 0x17, else the
// row `0x314610`, which follows them): eight floats, the angles about x, y and z (`0x220C88`) and then the eye at +0x10. The page's request names the car's row; the host finds its camera row here (one source).
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

struct VsCameraRow {
  std::uint32_t address = 0;               // where the row lies in the executable
  float pitch = 0.0f, yaw = 0.0f, roll = 0.0f;   // the angles about x, y and z
  std::array<float, 3> eye{};
};

// Every row from `scene.vsCameraRows` on (`vsCameraRowCount` of them, the shared one last). Refuses a word that is not finite or a read outside the executable.
core::Outcome<std::vector<VsCameraRow>> readVsCameraRows(const ExecutableImage& image, const MenuSceneRelease& scene);

// The camera row of the car table's row `carRow`: the car's own for the rows below the shared one (the table's last, `0x314610`: the rows from 0x17 on share it), or null for an empty table.
const VsCameraRow* vsCameraRowOfCar(const std::vector<VsCameraRow>& rows, std::uint32_t carRow);

}  // namespace kamata::assets
