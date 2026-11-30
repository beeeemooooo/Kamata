// D103: every block of the disc whose draw takes the stream's blend equation states one `convertCarMaterial` and `convertCourseMaterial` classify (source over, explicit or never written, add, or
// replace), so that the refusal of an unknown equation never fires on the game's own data and no fallback to source over is left: the 18 car models (the car passes), every course's props (drawn with the
// car builder's `Ordinary` pass) and every course's blocks, billboards and sprites. (The sky's records and the window glass set their own blend and do not read the stream's; the reflection and scenery
// passes likewise.) Prints how many surfaces hold each form. Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "assets/game_files.h"
#include "assets/geometry/car_model.h"
#include "assets/geometry/car_part.h"
#include "assets/geometry/course_geometry.h"
#include "assets/geometry/course_props.h"
#include "assets/geometry/file_view.h"
#include "check.h"
#include "disc_env.h"
#include "render/frontend/material.h"

using namespace kamata;
using namespace kamata::assets;
namespace geo = kamata::assets::geometry;

int g_failures = 0;

namespace {

using Form = std::tuple<bool, int, int, int, int>;   // blended, a, b, c, d of the stream's equation

Form formOf(const geo::Material& m) {
  return {m.primitive.blended, static_cast<int>(m.blend.a), static_cast<int>(m.blend.b), static_cast<int>(m.blend.c), static_cast<int>(m.blend.d)};
}

struct Tally {
  std::map<Form, std::uint64_t> forms;
  std::uint64_t surfaces = 0, conversions = 0;
};

void printTally(const char* what, const Tally& tally) {
  for (const auto& [form, count] : tally.forms) {
    std::printf("%s: blended %d, a %d b %d c %d d %d: %llu surfaces\n", what, std::get<0>(form) ? 1 : 0, std::get<1>(form), std::get<2>(form), std::get<3>(form), std::get<4>(form), static_cast<unsigned long long>(count));
  }
  std::printf("%s: %llu surfaces, %llu conversions\n", what, static_cast<unsigned long long>(tally.surfaces), static_cast<unsigned long long>(tally.conversions));
}

void checkPart(const geo::CarPart& part, const char* where, unsigned number, Tally& tally) {
  for (const geo::CarRange& range : part.mesh.ranges) {
    ++tally.surfaces;
    ++tally.forms[formOf(range.draw.material)];
    const render::CarSurface surface{render::TextureId{1}, true, false};
    for (const render::ModelPass pass : {render::ModelPass::Ordinary, render::ModelPass::Colour, render::ModelPass::AlphaOnly}) {
      const auto made = render::convertCarMaterial(range.draw.material, surface, pass);
      ++tally.conversions;
      CHECK(made.ok());
      if (!made.ok()) std::printf("FAIL: %s %u, block type %u: %s\n", where, number, static_cast<unsigned>(range.blockType), made.error.c_str());
    }
  }
}

void checkCourseMaterial(const geo::Material& material, unsigned course, Tally& tally) {
  ++tally.surfaces;
  ++tally.forms[formOf(material)];
  for (const bool translucent : {false, true}) {
    const auto made = render::convertCourseMaterial(material, {render::TextureId{1}, translucent});
    ++tally.conversions;
    CHECK(made.ok());
    if (!made.ok()) std::printf("FAIL: course %u: %s\n", course, made.error.c_str());
  }
}

}  // namespace

int main() {
  const char* disc = tests::discFromEnvironment();
  if (disc == nullptr) {
    std::printf("KAMATA_SKIP: no disc\n");
    return 77;
  }
  auto game = GameFiles::open(std::filesystem::path(disc));
  if (!game.ok()) {
    std::printf("FAIL: %s\n", game.error.c_str());
    return 1;
  }
  const GeometryRelease& row = game.value->release().geometry;
  CHECK(row.carModels == 18 && row.courseEntries.size() == 15);

  Tally cars;
  for (unsigned model = 0; model < row.carModels; ++model) {
    const auto entry = static_cast<std::uint16_t>(row.firstCarEntry + model * row.entriesPerCar);
    auto bytes = game.value->archive().readUnpacked(entry);
    CHECK(bytes.ok());
    if (!bytes.ok()) continue;
    const auto car = geo::liftCarModel(geo::FileView::stored(bytes.value));
    CHECK(car.ok());
    if (!car.ok()) {
      std::printf("FAIL: model %u: %s\n", model, car.error.c_str());
      continue;
    }
    for (const geo::CarPart& part : car.value.body) checkPart(part, "model", model, cars);
    for (const geo::CarPart& part : car.value.wheels) checkPart(part, "model", model, cars);
  }

  Tally props, courses;
  for (std::size_t course = 0; course < row.courseEntries.size(); ++course) {
    const auto number = static_cast<unsigned>(course);
    auto propsBytes = game.value->archive().readUnpacked(static_cast<std::uint16_t>(row.firstPropsEntry + course));
    CHECK(propsBytes.ok());
    if (propsBytes.ok()) {
      const auto lifted = geo::liftCourseProps(geo::FileView::stored(propsBytes.value));
      CHECK(lifted.ok());
      if (lifted.ok()) {
        for (const geo::CarPart& part : lifted.value.parts) checkPart(part, "props of course", number, props);
      }
    }
    auto courseBytes = game.value->archive().readUnpacked(row.courseEntries[course]);
    CHECK(courseBytes.ok());
    if (!courseBytes.ok()) continue;
    const auto lifted = geo::liftCourse(geo::FileView::stored(courseBytes.value), 4);
    CHECK(lifted.ok());
    if (!lifted.ok()) {
      std::printf("FAIL: course %u: %s\n", number, lifted.error.c_str());
      continue;
    }
    for (const geo::CourseBlock& block : lifted.value.blocks) {
      for (const geo::PassGeometry& pass : block.passes) {
        for (const geo::DrawRange& range : pass.mesh.ranges) checkCourseMaterial(range.material, number, courses);
        for (const geo::BillboardBatch& billboards : pass.billboards) checkCourseMaterial(billboards.material, number, courses);
        for (const geo::SpriteInstance& sprite : pass.sprites) checkCourseMaterial(sprite.material, number, courses);
      }
    }
  }
  CHECK(cars.surfaces > 0 && props.surfaces > 0 && courses.surfaces > 0);
  printTally("cars", cars);
  printTally("props", props);
  printTally("course", courses);
  std::printf("%d failures\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
