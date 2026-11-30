#include "assets/hud/map_marker_row.h"

#include <string>

namespace kamata::assets {

constexpr std::uint32_t kRowBytes = 12;   // dx, dy, scale

core::Outcome<HudMapMarkerRow> readHudMapMarkerRow(const ExecutableImage& image, const HudRelease& release, std::uint32_t map) {
  using Result = core::Outcome<HudMapMarkerRow>;
  if (map >= release.mapMarkerRowCount) return Result::failure("HUD map markers: the map " + std::to_string(map) + " has no row (the executable's table has " + std::to_string(release.mapMarkerRowCount) + ")");
  ImageReader reader(image);
  const std::uint32_t at = release.mapMarkerRows + kRowBytes * map;
  HudMapMarkerRow row;
  row.dx = static_cast<std::int32_t>(reader.u32(at));
  row.dy = static_cast<std::int32_t>(reader.u32(at + 4));
  row.scale = reader.f32(at + 8);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  if (!(row.scale > 0.0f)) return Result::failure("HUD map markers: the map " + std::to_string(map) + " has a scale of " + std::to_string(row.scale));
  return Result::success(row);
}

}  // namespace kamata::assets
