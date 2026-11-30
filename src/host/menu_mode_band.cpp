#include "host/menu_mode_band.h"

#include "assets/menu/menu_mode_picture.h"
#include "view/menu_scene_kinds.h"

namespace kamata::host {

namespace {
constexpr auto kPictureRequest = static_cast<std::uint16_t>(view::MenuSceneKind::Picture), kPictureSwizzle = static_cast<std::uint16_t>(view::MenuSceneKind::PictureSwizzle);   // the registry's kinds of `0x274428` and `0x274528` (view/menu_scene_kinds.h)
}  // namespace

core::Outcome<MenuModeBand> MenuModeBand::read(assets::GameFiles& game, std::uint32_t sheet) {
  using Result = core::Outcome<MenuModeBand>;
  auto pack = assets::readModePicturePack(game);
  if (!pack.ok()) return Result::failure("the mode pictures: " + pack.error);
  return Result::success(MenuModeBand(std::move(pack.value), sheet));
}

assets::RgbaSheet MenuModeBand::blank() {
  assets::RgbaSheet sheet;
  sheet.width = assets::kModePictureWidth;
  sheet.height = assets::kModePictureHeight;
  sheet.rgba.assign(std::size_t{sheet.width} * sheet.height * 4, 0);
  return sheet;
}

std::optional<ModeBandRequest> MenuModeBand::requestOf(const view::MenuCallFrame& frame) {
  std::optional<ModeBandRequest> request;
  bool swapped = false;
  for (const view::MenuSceneRequest& scene : frame.scenes) {
    if (scene.kind == kPictureRequest && !request) request = ModeBandRequest{scene.words[0], scene.words[1], false};
    if (scene.kind == kPictureSwizzle) swapped = true;
  }
  if (request) request->swapped = swapped;
  return request;
}

core::Outcome<assets::RgbaSheet> MenuModeBand::picture(const ModeBandRequest& request) const {
  using Result = core::Outcome<assets::RgbaSheet>;
  const auto decoded = assets::decodeModePicture(pack_, request.item, request.frame);
  if (!decoded.ok()) return Result::failure(decoded.error);
  return Result::success(assets::modePictureSheet(decoded.value, request.swapped));
}

}  // namespace kamata::host
