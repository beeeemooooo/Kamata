#include "assets/menu/menu_figure.h"

#include <string>
#include <utility>

#include "assets/r5_pack.h"

namespace kamata::assets {

core::Outcome<MenuFigure> readMenuFigure(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<MenuFigure>;
  const auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure("the figure pack: " + count.error);
  if (count.value != kMenuFigureSections) return Result::failure("the figure pack holds " + std::to_string(count.value) + " sections, not " + std::to_string(kMenuFigureSections));
  MenuFigure out;
  std::span<const std::uint8_t> s;
  std::string error;
  // Section `index` into `s`; false (with `error` set) when it does not read.
  const auto get = [&](std::uint32_t index) {
    const auto section = r5PackSection(pack, index);
    if (!section.ok()) error = "the figure pack, section " + std::to_string(index) + ": " + section.error;
    else s = section.value;
    return section.ok();
  };
  const auto fail = [](std::uint32_t index, const std::string& why) { return Result::failure("the figure pack, section " + std::to_string(index) + ": " + why); };

  if (!get(kMenuFigurePartSet)) return Result::failure(error);
  if (auto header = readCharacterPartSetHeader(s); header.ok()) out.partSetHeader = header.value; else return fail(kMenuFigurePartSet, header.error);
  if (auto parts = readCharacterParts(s, kMenuFigureBones); parts.ok()) out.parts = std::move(parts.value); else return fail(kMenuFigurePartSet, parts.error);
  if (const core::Status geometry = readCharacterGeometry(s, out.parts); !geometry.ok()) return fail(kMenuFigurePartSet, geometry.error);
  if (!get(kMenuFigureHierarchy)) return Result::failure(error);
  if (auto hierarchy = readHierarchy(s, kMenuFigureBones); hierarchy.ok()) out.hierarchy = std::move(hierarchy.value); else return fail(kMenuFigureHierarchy, hierarchy.error);
  if (!get(kMenuFigureRestOffsets)) return Result::failure(error);
  if (auto offsets = readRestOffsets(s, kMenuFigureBones); offsets.ok()) out.restOffsets = std::move(offsets.value); else return fail(kMenuFigureRestOffsets, offsets.error);
  if (!get(kMenuFigureRestPositions)) return Result::failure(error);
  if (auto positions = readRestOffsets(s, kMenuFigureBones); positions.ok()) out.restPositions = std::move(positions.value); else return fail(kMenuFigureRestPositions, positions.error);
  for (std::uint32_t m = 0; m < kMenuFigureMotions; ++m) {
    if (!get(kMenuFigureFirstRotation + m)) return Result::failure(error);
    if (auto track = readRotationTrack(s, kMenuFigureBones); track.ok()) out.rotations[m] = std::move(track.value); else return fail(kMenuFigureFirstRotation + m, track.error);
    if (!get(kMenuFigureFirstTranslation + m)) return Result::failure(error);
    if (auto track = readTranslationTrack(s, kMenuFigureTranslationEntries); track.ok()) out.translations[m] = std::move(track.value); else return fail(kMenuFigureFirstTranslation + m, track.error);
    if (out.rotations[m].frames != out.translations[m].frames) return fail(kMenuFigureFirstRotation + m, "its frames differ from the translation track's");
  }
  if (!get(kMenuFigureCamera)) return Result::failure(error);
  if (auto camera = readCinematicCameraTrack(s); camera.ok()) out.camera = std::move(camera.value); else return fail(kMenuFigureCamera, camera.error);
  return Result::success(std::move(out));
}

}  // namespace kamata::assets
