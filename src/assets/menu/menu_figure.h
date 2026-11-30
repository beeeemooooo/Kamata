#pragma once
// The main menu's figure (docs/formats/MENU_FIGURE_PACK.md): R5.ALL entry 0x328, the pack the skinned-character viewer `0x2360A0` / `0x2364F0` draws the silhouette from. The pack is of the cinematic character's
// family, so this is a thin reader over the cinematic's section readers (cinematic_character.h, cinematic_cameras.h) with this pack's own section numbers: the part set, the skeleton, the five motions and the
// one camera track. Section 1 (the parts' pictures) is not read: the silhouette is one flat colour. Plain CPU data, read at load from the user's disc.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/cinematic_cameras.h"
#include "assets/cinematic_character.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kMenuFigureSections = 16;
inline constexpr std::uint32_t kMenuFigureBones = 61;
inline constexpr std::uint32_t kMenuFigureMotions = 5;               // motion m: rotations 5 + m, translations 10 + m (`0x2302C8` through `W + 0x275C`, `W + 0x2760`)
inline constexpr std::uint32_t kMenuFigureTranslationEntries = 7;    // the bones the hierarchy flags
inline constexpr std::uint32_t kMenuFigurePartSet = 0, kMenuFigureHierarchy = 2, kMenuFigureRestOffsets = 3, kMenuFigureRestPositions = 4;
inline constexpr std::uint32_t kMenuFigureFirstRotation = 5, kMenuFigureFirstTranslation = 10, kMenuFigureCamera = 15;

struct MenuFigure {
  CharacterPartSetHeader partSetHeader;              // section 0's scales (the positions' scale)
  std::vector<CharacterPart> parts;                  // section 0, with their strips and weights (`readCharacterGeometry`)
  CharacterHierarchy hierarchy;                      // section 2
  std::vector<std::array<float, 4>> restOffsets;     // section 3: each bone's offset from its parent
  std::vector<std::array<float, 4>> restPositions;   // section 4: each bone's rest position
  std::array<RotationTrack, kMenuFigureMotions> rotations;
  std::array<TranslationTrack, kMenuFigureMotions> translations;
  CinematicCameraTrack camera;                       // section 15: the rows `0x22CC50` steps through, one a tick
};

// Reads the pack. Refuses a pack that does not hold 16 sections, anything a section reader refuses, and a motion whose rotation and translation tracks differ in length.
core::Outcome<MenuFigure> readMenuFigure(std::span<const std::uint8_t> pack);

}  // namespace kamata::assets
