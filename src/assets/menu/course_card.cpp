#include "assets/menu/course_card.h"

#include <cstring>
#include <string>
#include <utility>

#include "assets/r5_pack.h"
#include "assets/release.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kSections = 5;
constexpr std::uint32_t kPathSection = 0, kRouteSection = 1, kVisibilitySection = 2, kBaseSection = 3, kPartsSection = 4;
constexpr std::uint32_t kTableRowBytes = 8;
constexpr std::size_t kVisibilityHeader = 8, kVisibilityRowBytes = 16, kVertexBytes = 16, kRouteVertexBytes = 8;
constexpr std::size_t kBaseParts = 3;   // `0x27E0B8` draws parts 0 to 2 of section 3

std::uint32_t le32(std::span<const std::uint8_t> b, std::size_t at) {
  return static_cast<std::uint32_t>(b[at]) | static_cast<std::uint32_t>(b[at + 1]) << 8 | static_cast<std::uint32_t>(b[at + 2]) << 16 | static_cast<std::uint32_t>(b[at + 3]) << 24;
}
float f32(std::span<const std::uint8_t> b, std::size_t at) {
  const std::uint32_t w = le32(b, at);
  float f;
  std::memcpy(&f, &w, 4);
  return f;
}

std::int16_t le16s(std::span<const std::uint8_t> b, std::size_t at) {
  return static_cast<std::int16_t>(static_cast<std::uint16_t>(b[at] | b[at + 1] << 8));
}

// A relocated model (`0x251680`): a count of parts, each part's offset from the model's start; a part is a halfword count of strips and a spare halfword, then the strips, each a word count of vertices and
// the vertices, `vertexBytes` each, read by `readVertex(bytes, at, vertex)`. The float models (sections 3 and 4) and the route (section 1) share it.
template <typename Part, typename ReadVertex>
core::Outcome<std::vector<Part>> parseModel(std::span<const std::uint8_t> model, const char* what, std::size_t vertexBytes, ReadVertex readVertex) {
  using Result = core::Outcome<std::vector<Part>>;
  const auto fail = [&](const std::string& why) { return Result::failure(std::string(what) + ": " + why); };
  if (model.size() < 4) return fail("shorter than its count");
  const std::uint32_t count = le32(model, 0);
  if (count == 0 || 4 + std::size_t{count} * 4 > model.size()) return fail("a part count of " + std::to_string(count) + " does not fit its " + std::to_string(model.size()) + " bytes");
  std::vector<Part> parts(count);
  for (std::uint32_t p = 0; p < count; ++p) {
    std::size_t at = le32(model, 4 + std::size_t{p} * 4);
    if (at + 4 > model.size()) return fail("part " + std::to_string(p) + " starts past the model");
    const std::uint32_t strips = static_cast<std::uint32_t>(model[at]) | static_cast<std::uint32_t>(model[at + 1]) << 8;
    at += 4;
    parts[p].strips.resize(strips);
    for (auto& strip : parts[p].strips) {
      if (at + 4 > model.size()) return fail("part " + std::to_string(p) + " runs past the model");
      const std::uint32_t vertices = le32(model, at);
      at += 4;
      if (at + std::size_t{vertices} * vertexBytes > model.size()) return fail("a strip of " + std::to_string(vertices) + " vertices in part " + std::to_string(p) + " runs past the model");
      strip.vertices.resize(vertices);
      for (auto& v : strip.vertices) {
        readVertex(model, at, v);
        at += vertexBytes;
      }
    }
  }
  return Result::success(std::move(parts));
}

core::Outcome<std::vector<CourseCardPart>> parseFloatModel(std::span<const std::uint8_t> model, const char* what) {
  return parseModel<CourseCardPart>(model, what, kVertexBytes, [](std::span<const std::uint8_t> b, std::size_t at, CourseCardVertex& v) {
    for (std::size_t k = 0; k < 3; ++k) v.position[k] = f32(b, at + 4 * k);
    for (std::size_t k = 0; k < 3; ++k) v.colour[k] = b[at + 12 + k];
  });
}

core::Outcome<std::vector<CourseCardRoutePart>> parseRoute(std::span<const std::uint8_t> model) {
  return parseModel<CourseCardRoutePart>(model, "section 1 (the route)", kRouteVertexBytes, [](std::span<const std::uint8_t> b, std::size_t at, CourseCardRouteVertex& v) {
    for (std::size_t k = 0; k < 3; ++k) v.position[k] = le16s(b, at + 2 * k);
  });
}

}  // namespace

core::Outcome<std::uint32_t> courseCardEntry(const GameFiles& game, const ExecutableImage& image, std::uint32_t slot) {
  using Result = core::Outcome<std::uint32_t>;
  if (slot >= kCourseCardScenes) return Result::failure("scene " + std::to_string(slot) + " is past the table's " + std::to_string(kCourseCardScenes));
  ImageReader reader(image);
  const std::uint32_t entry = reader.u32(game.release().menu.courseCardTable + slot * kTableRowBytes);
  if (!reader.status().ok()) return Result::failure("the course card table: " + reader.status().error);
  return Result::success(entry);
}

core::Outcome<CourseCardScene> parseCourseCardScene(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<CourseCardScene>;
  const auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure(count.error);
  if (count.value != kSections) return Result::failure("a pack of " + std::to_string(count.value) + " sections, not " + std::to_string(kSections));
  std::array<std::span<const std::uint8_t>, kSections> s;
  for (std::uint32_t i = 0; i < kSections; ++i) {
    const auto section = r5PackSection(pack, i);
    if (!section.ok()) return Result::failure("section " + std::to_string(i) + ": " + section.error);
    s[i] = section.value;
  }
  CourseCardScene scene;
  auto path = parseCourseNodeTable(s[kPathSection]);
  if (!path.ok()) return Result::failure("section 0 (the camera path): " + path.error);
  scene.path = std::move(path.value);

  const std::span<const std::uint8_t> v = s[kVisibilitySection];
  if (v.size() < kVisibilityHeader) return Result::failure("section 2 (the visibility) is shorter than its header");
  const std::uint32_t rows = le32(v, 0);
  scene.pointsPerRow = le32(v, 4);
  if (kVisibilityHeader + std::size_t{rows} * kVisibilityRowBytes > v.size()) return Result::failure("section 2: " + std::to_string(rows) + " rows do not fit its " + std::to_string(v.size()) + " bytes");
  if (scene.pointsPerRow == 0 || std::size_t{rows} * scene.pointsPerRow < scene.path.nodes.size())
    return Result::failure("section 2: " + std::to_string(rows) + " rows of " + std::to_string(scene.pointsPerRow) + " points do not cover the path's " + std::to_string(scene.path.nodes.size()));
  scene.rows.resize(rows);
  for (std::uint32_t r = 0; r < rows; ++r) {
    const std::size_t at = kVisibilityHeader + std::size_t{r} * kVisibilityRowBytes;
    scene.rows[r].nearCut = v[at];
    scene.rows[r].fade = v[at + 1];
    for (std::size_t p = 0; p < kCourseCardParts; ++p) scene.rows[r].parts[p] = v[at + 2 + p];
  }

  auto route = parseRoute(s[kRouteSection]);
  if (!route.ok()) return Result::failure(route.error);
  scene.route = std::move(route.value);
  auto base = parseFloatModel(s[kBaseSection], "section 3 (the base model)");
  if (!base.ok()) return Result::failure(base.error);
  if (base.value.size() < kBaseParts) return Result::failure("section 3 has " + std::to_string(base.value.size()) + " parts, fewer than the 3 the card draws");
  scene.base = std::move(base.value);
  auto parts = parseFloatModel(s[kPartsSection], "section 4 (the parts model)");
  if (!parts.ok()) return Result::failure(parts.error);
  if (parts.value.size() < kCourseCardParts) return Result::failure("section 4 has " + std::to_string(parts.value.size()) + " parts, fewer than the 14 a visibility row flags");
  scene.parts = std::move(parts.value);
  return Result::success(std::move(scene));
}

core::Outcome<std::vector<CourseNameLayout>> parseCourseNameLayouts(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<std::vector<CourseNameLayout>>;
  constexpr std::size_t kRecord = 0x100, kLetter = 16;
  if (bytes.empty() || bytes.size() % kRecord != 0) return Result::failure("the name letters' places: " + std::to_string(bytes.size()) + " bytes are not whole records of 0x100");
  std::vector<CourseNameLayout> out(bytes.size() / kRecord);
  for (std::size_t r = 0; r < out.size(); ++r) {
    for (std::size_t l = 0; l < kCourseNameLetters; ++l) {
      const std::size_t at = r * kRecord + l * kLetter;
      out[r][l] = {f32(bytes, at), f32(bytes, at + 4), f32(bytes, at + 8)};
    }
  }
  return Result::success(std::move(out));
}

core::Outcome<std::vector<CourseNameLayout>> readCourseNameLayouts(GameFiles& game) {
  using Result = core::Outcome<std::vector<CourseNameLayout>>;
  const std::uint32_t entry = game.release().menu.courseNameLayoutEntry;
  const auto bytes = game.archive().readUnpacked(entry);
  if (!bytes.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + bytes.error);
  auto layouts = parseCourseNameLayouts(bytes.value);
  if (!layouts.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + layouts.error);
  return layouts;
}

core::Outcome<CourseCardScene> readCourseCardScene(GameFiles& game, const ExecutableImage& image, std::uint32_t slot) {
  using Result = core::Outcome<CourseCardScene>;
  const auto entry = courseCardEntry(game, image, slot);
  if (!entry.ok()) return Result::failure(entry.error);
  const auto bytes = game.archive().readUnpacked(entry.value);
  if (!bytes.ok()) return Result::failure("entry " + std::to_string(entry.value) + ": " + bytes.error);
  auto scene = parseCourseCardScene(bytes.value);
  if (!scene.ok()) return Result::failure("entry " + std::to_string(entry.value) + ": " + scene.error);
  scene.value.entry = entry.value;
  return scene;
}

}  // namespace kamata::assets
