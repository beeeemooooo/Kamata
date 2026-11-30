// The main menu's figure pack (R5.ALL entry 0x328, docs/formats/MENU_FIGURE_PACK.md) read from the user's disc by `assets::readMenuFigure`: the structure the format page states (30 parts of 8,832 vertices,
// 61 bones, 7 translation entries, the five motions' 401, 321, 321, 321 and 301 frames, one camera track of 10 rows) and that the strips and weights read (`readCharacterGeometry`, never run over this part set
// before). Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_DISC_CHD.
#include <cmath>
#include <cstdio>

#include "assets/game_files.h"
#include "assets/menu/menu_figure.h"
#include "check.h"
#include "disc_env.h"

int g_failures = 0;

using namespace kamata;

int main() {
  const char* disc = tests::discFromEnvironment();
  if (disc == nullptr) {
    std::printf("assets_menu_figure_disc: skipped, no KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return 77;
  }
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::fprintf(stderr, "%s\n", game.error.c_str());
    return 1;
  }
  auto pack = game.value->archive().readUnpacked(game.value->release().menu.scene.figureEntry);
  if (!pack.ok()) {
    std::fprintf(stderr, "entry 0x328: %s\n", pack.error.c_str());
    return 1;
  }
  const auto figure = assets::readMenuFigure(pack.value);
  if (!figure.ok()) {
    std::fprintf(stderr, "%s\n", figure.error.c_str());
    return 1;
  }
  const assets::MenuFigure& f = figure.value;
  std::size_t vertices = 0, skinned = 0, strips = 0;
  for (const assets::CharacterPart& part : f.parts) {
    vertices += part.positions.size();
    skinned += part.skinned ? 1 : 0;
    strips += part.strips.size();
  }
  std::printf("assets_menu_figure_disc: %zu parts (%zu skinned), %zu vertices, %zu strips, position scale %g; frames", f.parts.size(), skinned, vertices, strips, static_cast<double>(f.partSetHeader.positionScale));
  for (const assets::RotationTrack& r : f.rotations) std::printf(" %u", r.frames);
  std::printf("; camera rows %zu\n", f.camera.rows.size());
  for (const assets::CinematicCameraRow& row : f.camera.rows)
    std::printf("  eye %g %g %g lens %g target %g %g %g reference %g %g %g\n", row.eye[0], row.eye[1], row.eye[2], row.lens, row.target[0], row.target[1], row.target[2], row.reference[0], row.reference[1], row.reference[2]);
  CHECK(f.parts.size() == 30);
  CHECK(vertices == 8832);
  CHECK(f.hierarchy.parent.size() == assets::kMenuFigureBones && f.restOffsets.size() == assets::kMenuFigureBones && f.restPositions.size() == assets::kMenuFigureBones);
  const std::uint32_t frames[assets::kMenuFigureMotions] = {401, 321, 321, 321, 301};
  for (std::uint32_t m = 0; m < assets::kMenuFigureMotions; ++m) {
    CHECK(f.rotations[m].frames == frames[m] && f.translations[m].frames == frames[m]);
    CHECK(f.rotations[m].bones == assets::kMenuFigureBones && f.translations[m].entries == assets::kMenuFigureTranslationEntries);
  }
  std::size_t flagged = 0;
  for (const std::uint8_t flag : f.hierarchy.offsetFromTrack) flagged += flag != 0 ? 1 : 0;
  CHECK(flagged == assets::kMenuFigureTranslationEntries);
  CHECK(f.camera.rows.size() == 10);
  CHECK(std::fabs(f.partSetHeader.positionScale - 0.00093568f) < 1e-7f);
  return g_failures == 0 ? 0 : 1;
}
