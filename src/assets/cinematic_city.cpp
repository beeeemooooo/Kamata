#include "assets/cinematic_city.h"

#include <string>

#include "assets/r5_pack.h"
#include "core/status.h"

namespace kamata::assets {

core::Outcome<CinematicCitySections> splitCinematicCity(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<CinematicCitySections>;
  const auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure("the city pack: " + count.error);
  if (count.value != kCityPackSections) return Result::failure("the city pack holds " + std::to_string(count.value) + " sections, not " + std::to_string(kCityPackSections));
  CinematicCitySections out;
  const auto take = [&](std::uint32_t index, std::span<const std::uint8_t>& into) -> core::Status {
    const auto section = r5PackSection(pack, index);
    if (!section.ok()) return core::failed("the city pack: " + section.error);
    into = section.value;
    return core::done();
  };
  if (const auto s = take(kCityNodeSection, out.nodeTable); !s.ok()) return Result::failure(s.error);
  if (const auto s = take(kCityReserveSection, out.reserve); !s.ok()) return Result::failure(s.error);
  if (const auto s = take(kCityChainSection, out.textureChain); !s.ok()) return Result::failure(s.error);
  for (std::uint32_t n = 0; n < kCinematicScenes; ++n) {
    if (const auto s = take(kCityFirstModelSection + n, out.models[n]); !s.ok()) return Result::failure(s.error);
    if (const auto s = take(kCityFirstSkySection + n, out.skies[n]); !s.ok()) return Result::failure(s.error);
  }
  return Result::success(out);
}

core::Outcome<std::uint32_t> cinematicPackWordSection(std::uint32_t word) {
  if (word == 0 || word > kCityPackSections) return core::Outcome<std::uint32_t>::failure("the city pack has no word " + std::to_string(word) + " that names a section");
  return core::Outcome<std::uint32_t>::success(word - 1);
}

core::Outcome<CinematicCity> liftCinematicCity(const CinematicCitySections& sections, unsigned threads) {
  using Result = core::Outcome<CinematicCity>;
  CinematicCity city;
  auto nodes = parseCourseNodeTable(sections.nodeTable);
  if (!nodes.ok()) return Result::failure("the city pack, section " + std::to_string(kCityNodeSection) + ": " + nodes.error);
  city.nodes = std::move(nodes.value);
  for (std::uint32_t n = 0; n < kCinematicScenes; ++n) {
    const std::string model = "the city pack, section " + std::to_string(kCityFirstModelSection + n) + ": ";
    const std::string sky = "the city pack, section " + std::to_string(kCityFirstSkySection + n) + ": ";
    auto lifted = geometry::liftCourseModel(geometry::FileView::stored(sections.models[n]), 0, threads);
    if (!lifted.ok()) return Result::failure(model + lifted.error);
    city.scenes[n].model = std::move(lifted.value);
    auto records = geometry::liftCourseSky(geometry::FileView::stored(sections.skies[n]), 0);
    if (!records.ok()) return Result::failure(sky + records.error);
    city.scenes[n].sky = std::move(records.value);
  }
  return Result::success(std::move(city));
}

}  // namespace kamata::assets
