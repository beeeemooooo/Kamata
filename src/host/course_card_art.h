#pragma once
// The course card's 3D scenes for the menus (K8 U6, docs/formats/COURSE_CARD.md): read from the disc by the product's reader and converted once into the layer builder's art
// (`render::menu::MenuCourseCardArt`, flat, lent to the layers by pointer), with each scene's camera path length for the kit (the card's camera ring).
#include <array>
#include <cstdint>
#include <memory>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/menu/course_card.h"
#include "render/menu/course_card_view.h"
#include "ui/menu/kit/menu_kit.h"
#include "view/menu_scene_kinds.h"

namespace kamata::host {

// A scene as the builder holds it: the path's points, the visibility rows and the two models' strips in one flat vertex list (`stripStarts` ends with the end of the last strip).
render::menu::MenuCourseCardSceneArt courseCardArtOf(const assets::CourseCardScene& scene);

struct CourseCardArt {
  std::unique_ptr<render::menu::MenuCourseCardArt> art;           // null when the menus' projection or the executable's constants did not read
  std::array<std::uint32_t, view::kCourseCardScenes> points{};       // each scene's camera path length; 0 for a scene that did not read
  std::array<ui::menu::KitTables::CourseCardRows, view::kCourseCardScenes> rows{};   // each scene's visibility rows' near cut and fade, for the kit's easing; empty for a scene that did not read
};

// Reads the 14 scenes and the view's constants. `projection` and `mirrored` are the menus' projection block (the lattice's words; null when they did not read): the card draws with it at the menus'
// default focal length. Not fatal: a scene that does not read is empty and says why on stderr.
CourseCardArt readCourseCardArt(assets::GameFiles& game, const assets::ExecutableImage& image, const std::array<float, 9>* projection, bool mirrored);

}  // namespace kamata::host
