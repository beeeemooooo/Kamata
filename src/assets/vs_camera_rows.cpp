#include "assets/vs_camera_rows.h"

#include <cmath>
#include <string>

namespace kamata::assets {

namespace {

constexpr std::uint32_t kRowBytes = 0x20, kEyeAt = 0x10;

bool finite(const VsCameraRow& row) {
  return std::isfinite(row.pitch) && std::isfinite(row.yaw) && std::isfinite(row.roll) && std::isfinite(row.eye[0]) && std::isfinite(row.eye[1]) && std::isfinite(row.eye[2]);
}

}  // namespace

core::Outcome<std::vector<VsCameraRow>> readVsCameraRows(const ExecutableImage& image, const MenuSceneRelease& scene) {
  using Result = core::Outcome<std::vector<VsCameraRow>>;
  ImageReader reader(image);
  std::vector<VsCameraRow> rows;
  for (std::uint32_t i = 0; i < scene.vsCameraRowCount; ++i) {
    VsCameraRow row;
    row.address = scene.vsCameraRows + kRowBytes * i;
    row.pitch = reader.f32(row.address);
    row.yaw = reader.f32(row.address + 4);
    row.roll = reader.f32(row.address + 8);
    for (std::uint32_t axis = 0; axis < 3; ++axis) row.eye[axis] = reader.f32(row.address + kEyeAt + 4 * axis);
    rows.push_back(row);
  }
  if (!reader.status().ok()) return Result::failure("the VS car page's camera rows: " + reader.status().error);
  for (const VsCameraRow& row : rows) {
    if (!finite(row)) return Result::failure("the VS car page's camera row at " + std::to_string(row.address) + " is not finite");
  }
  return Result::success(std::move(rows));
}

const VsCameraRow* vsCameraRowOfCar(const std::vector<VsCameraRow>& rows, std::uint32_t carRow) {
  if (rows.empty()) return nullptr;
  const std::size_t shared = rows.size() - 1;
  return &rows[carRow < shared ? carRow : shared];
}

}  // namespace kamata::assets
