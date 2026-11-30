#include "assets/hud/hud_sign_panel.h"

namespace kamata::assets {

constexpr std::uint32_t kRowBytes = 24;   // texture register (8), x, y, u, v, width, height (halfwords at +8, +10, +12, +14, +16, +18)

core::Outcome<HudSignPanelRow> readHudSignPanelRow(const ExecutableImage& image, const HudRelease& release) {
  using Result = core::Outcome<HudSignPanelRow>;
  ImageReader reader(image);
  const std::uint32_t at = release.signPanelRows + kRowBytes * release.signPanelRow;
  HudSignPanelRow row;
  row.texture = static_cast<std::uint64_t>(reader.u32(at)) | static_cast<std::uint64_t>(reader.u32(at + 4)) << 32;
  row.x = static_cast<std::int16_t>(reader.u16(at + 8));
  row.y = static_cast<std::int16_t>(reader.u16(at + 10));
  row.u = static_cast<std::int16_t>(reader.u16(at + 12));
  row.v = static_cast<std::int16_t>(reader.u16(at + 14));
  row.width = static_cast<std::int16_t>(reader.u16(at + 16));
  row.height = static_cast<std::int16_t>(reader.u16(at + 18));
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  if (row.width <= 0 || row.height <= 0) return Result::failure("HUD sign panel: the row has no size");
  return Result::success(row);
}

}  // namespace kamata::assets
