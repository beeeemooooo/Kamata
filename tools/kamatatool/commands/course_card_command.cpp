#include "commands/course_card_command.h"

#include <cstdio>
#include <filesystem>
#include <string>

#include "assets/executable_image.h"
#include "assets/file_system.h"
#include "assets/game_files.h"
#include "assets/menu/course_card.h"
#include "command.h"
#include "core/hash.h"
#include "expectations.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool course-card <disc> [--expect key=value]...\n";

struct Counts {
  std::size_t parts = 0, strips = 0, vertices = 0;
};

Counts mixModel(std::uint64_t& digest, const std::vector<assets::CourseCardPart>& model) {
  Counts c;
  c.parts = model.size();
  for (const assets::CourseCardPart& part : model) {
    c.strips += part.strips.size();
    for (const assets::CourseCardStrip& strip : part.strips) {
      c.vertices += strip.vertices.size();
      for (const assets::CourseCardVertex& v : strip.vertices) {
        digest = core::fnv1a64(v.position.data(), sizeof v.position, digest);
        digest = core::fnv1a64(v.colour.data(), sizeof v.colour, digest);
      }
    }
  }
  return c;
}

// Section 1 (the route) has its own digest, so that the stored digest of the rest did not move when it was first read.
Counts mixRoute(std::uint64_t& digest, const std::vector<assets::CourseCardRoutePart>& route) {
  Counts c;
  c.parts = route.size();
  for (const assets::CourseCardRoutePart& part : route) {
    c.strips += part.strips.size();
    for (const assets::CourseCardRouteStrip& strip : part.strips) {
      c.vertices += strip.vertices.size();
      for (const assets::CourseCardRouteVertex& v : strip.vertices) digest = core::fnv1a64(v.position.data(), sizeof v.position, digest);
    }
  }
  return c;
}

}  // namespace

int runCourseCard(std::span<const std::string_view> args) {
  if (args.empty()) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  Expectations expectations;
  for (std::size_t i = 1; i < args.size(); ++i) {
    if (args[i] == "--expect" && i + 1 < args.size() && expectations.add(args[i + 1])) {
      ++i;
    } else {
      std::fputs(kUsage, stderr);
      return kExitError;
    }
  }
  auto game = assets::GameFiles::open(std::filesystem::path(std::string(args[0])));
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) { std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }

  std::uint64_t digest = core::kFnvOffset, routeDigest = core::kFnvOffset;
  std::size_t read = 0, points = 0, rows = 0;
  Counts total, routeTotal;
  for (std::uint32_t slot = 0; slot < assets::kCourseCardScenes; ++slot) {
    const auto scene = assets::readCourseCardScene(*game.value, image.value, slot);
    if (!scene.ok()) {
      std::printf("scene %u: %s\n", slot, scene.error.c_str());
      continue;
    }
    const assets::CourseCardScene& s = scene.value;
    ++read;
    points += s.path.nodes.size();
    rows += s.rows.size();
    for (const assets::CourseNode& node : s.path.nodes) digest = core::fnv1a64(node.point.data(), 3 * sizeof(float), digest);
    for (const assets::CourseCardVisibilityRow& r : s.rows) {
      const std::uint8_t cutAndFade[2] = {r.nearCut, r.fade};
      digest = core::fnv1a64(cutAndFade, sizeof cutAndFade, digest);
      digest = core::fnv1a64(r.parts.data(), r.parts.size(), digest);
    }
    const Counts base = mixModel(digest, s.base), parts = mixModel(digest, s.parts), route = mixRoute(routeDigest, s.route);
    total.parts += base.parts + parts.parts;
    total.strips += base.strips + parts.strips;
    total.vertices += base.vertices + parts.vertices;
    routeTotal.parts += route.parts;
    routeTotal.strips += route.strips;
    routeTotal.vertices += route.vertices;
    std::printf("scene %u: entry %u, %zu path points, %zu rows of %u, base %zu parts %zu strips %zu vertices, parts %zu parts %zu strips %zu vertices, route %zu parts %zu strips %zu vertices\n", slot, s.entry,
                s.path.nodes.size(), s.rows.size(), s.pointsPerRow, base.parts, base.strips, base.vertices, parts.parts, parts.strips, parts.vertices, route.parts, route.strips, route.vertices);
  }
  const auto layouts = assets::readCourseNameLayouts(*game.value);
  std::uint64_t layoutDigest = core::kFnvOffset;
  if (layouts.ok()) {
    for (const assets::CourseNameLayout& name : layouts.value) {
      for (const assets::CourseNameLetter& l : name) {
        const float v[3] = {l.x, l.y, l.scale};
        layoutDigest = core::fnv1a64(v, sizeof v, layoutDigest);
      }
    }
    const assets::CourseNameLayout& first = layouts.value.front();
    std::printf("name letters: %zu names; name 0 letters 0 to 2 at (%.2f, %.2f, %.3f) (%.2f, %.2f, %.3f) (%.2f, %.2f, %.3f), digest %s\n", layouts.value.size(), first[0].x, first[0].y, first[0].scale, first[1].x, first[1].y,
                first[1].scale, first[2].x, first[2].y, first[2].scale, core::toHex16(layoutDigest).c_str());
  } else {
    std::printf("name letters: %s\n", layouts.error.c_str());
  }
  const auto figure = [&](const std::string& key) -> std::string {
    if (key == "names") return layouts.ok() ? std::to_string(layouts.value.size()) : std::string("0");
    if (key == "names_digest") return core::toHex16(layoutDigest);
    if (key == "scenes") return std::to_string(read);
    if (key == "points") return std::to_string(points);
    if (key == "rows") return std::to_string(rows);
    if (key == "strips") return std::to_string(total.strips);
    if (key == "vertices") return std::to_string(total.vertices);
    if (key == "digest") return core::toHex16(digest);
    if (key == "route_strips") return std::to_string(routeTotal.strips);
    if (key == "route_vertices") return std::to_string(routeTotal.vertices);
    if (key == "route_digest") return core::toHex16(routeDigest);
    return {};
  };
  std::printf("scenes %zu, points %zu, rows %zu, strips %zu, vertices %zu, digest %s; route strips %zu, vertices %zu, digest %s\n", read, points, rows, total.strips, total.vertices, figure("digest").c_str(),
              routeTotal.strips, routeTotal.vertices, figure("route_digest").c_str());
  return expectations.check(figure, read == assets::kCourseCardScenes ? kExitOk : kExitError);
}

}  // namespace kamata::tool
