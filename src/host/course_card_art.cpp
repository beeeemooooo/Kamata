#include "host/course_card_art.h"

#include <cstdio>

#include "assets/release.h"

namespace kamata::host {
namespace {

static_assert(assets::kCourseCardScenes == view::kCourseCardScenes, "the reader's scene count is the view's slot rule's");

// The card's focal length (word 0 of `0x1DE0CB0`): the card's control `0x266490` writes 0x44000000 (512.0) there on its first tick, with the camera block's start; the main menu's 593.0 (`0x333714`) is the
// lattice's. An immediate of that code (the oracle's traces agree: k8-u6-c2 ticks 3600 to 3780).
constexpr float kMenuFocal = 512.0f;

}  // namespace

render::menu::MenuCourseCardSceneArt courseCardArtOf(const assets::CourseCardScene& scene) {
  render::menu::MenuCourseCardSceneArt out;
  for (const assets::CourseNode& node : scene.path.nodes) out.path.push_back({node.point[0], node.point[1], node.point[2]});
  out.pointsPerRow = scene.pointsPerRow;
  for (const assets::CourseCardVisibilityRow& row : scene.rows) {
    std::array<std::uint8_t, 16> r{};
    r[0] = row.nearCut, r[1] = row.fade;
    for (std::size_t p = 0; p < row.parts.size(); ++p) r[2 + p] = row.parts[p];
    out.rows.push_back(r);
  }
  const auto model = [&](const std::vector<assets::CourseCardPart>& parts, std::vector<std::array<std::uint32_t, 2>>& ranges) {
    for (const assets::CourseCardPart& part : parts) {
      const auto first = static_cast<std::uint32_t>(out.stripStarts.size());
      for (const assets::CourseCardStrip& strip : part.strips) {
        out.stripStarts.push_back(static_cast<std::uint32_t>(out.vertices.size()));
        for (const assets::CourseCardVertex& v : strip.vertices)
          out.vertices.push_back({v.position, static_cast<std::uint32_t>(v.colour[0]) | static_cast<std::uint32_t>(v.colour[1]) << 8 | static_cast<std::uint32_t>(v.colour[2]) << 16});
      }
      ranges.push_back({first, static_cast<std::uint32_t>(out.stripStarts.size())});
    }
  };
  model(scene.base, out.base);
  model(scene.parts, out.parts);
  out.stripStarts.push_back(static_cast<std::uint32_t>(out.vertices.size()));   // the end of the last strip
  if (!scene.route.empty()) {   // `0x258D08` draws part 0
    for (const assets::CourseCardRouteStrip& strip : scene.route[0].strips) {
      out.routeStripStarts.push_back(static_cast<std::uint32_t>(out.routeVertices.size()));
      for (const assets::CourseCardRouteVertex& v : strip.vertices) out.routeVertices.push_back(v.position);
    }
    out.routeStripStarts.push_back(static_cast<std::uint32_t>(out.routeVertices.size()));
  }
  return out;
}

CourseCardArt readCourseCardArt(assets::GameFiles& game, const assets::ExecutableImage& image, const std::array<float, 9>* projection, bool mirrored) {
  CourseCardArt result;
  auto art = std::make_unique<render::menu::MenuCourseCardArt>();
  art->scenes.resize(view::kCourseCardScenes);
  for (std::uint32_t slot = 0; slot < view::kCourseCardScenes; ++slot) {
    auto scene = assets::readCourseCardScene(game, image, slot);
    if (!scene.ok()) {
      std::fprintf(stderr, "menus: no course card scene %u (%s)\n", slot, scene.error.c_str());
      continue;
    }
    result.points[slot] = static_cast<std::uint32_t>(scene.value.path.nodes.size());
    result.rows[slot].pointsPerRow = scene.value.pointsPerRow;
    for (const assets::CourseCardVisibilityRow& row : scene.value.rows) result.rows[slot].cutAndFade.push_back({row.nearCut, row.fade});
    art->scenes[slot] = courseCardArtOf(scene.value);
  }
  if (auto layouts = assets::readCourseNameLayouts(game); layouts.ok()) {
    for (const assets::CourseNameLayout& name : layouts.value) {
      std::array<std::array<float, 3>, assets::kCourseNameLetters> places{};
      for (std::size_t l = 0; l < name.size(); ++l) places[l] = {name[l].x, name[l].y, name[l].scale};
      art->nameLetters.push_back(places);
    }
  } else {
    std::fprintf(stderr, "menus: the course card's name letters are not drawn (%s)\n", layouts.error.c_str());
  }
  assets::ImageReader reader(image);
  art->eyeDrop = reader.f32(game.release().menu.courseCardEyeDrop);
  art->farLimit = reader.f32(game.release().menu.courseCardFarLimit);
  art->routeFarLimit = reader.f32(game.release().menu.courseCardRouteFarLimit);
  if (projection == nullptr || !reader.status().ok()) {
    std::fprintf(stderr, "menus: the course card's view is not drawn (%s)\n", projection == nullptr ? "no projection" : reader.status().error.c_str());
    return result;
  }
  art->projection = *projection;
  art->projection[0] = kMenuFocal;   // the menus' default focal length, not the main menu's 593 (the lattice's)
  art->mirrored = mirrored;
  result.art = std::move(art);
  return result;
}

}  // namespace kamata::host
