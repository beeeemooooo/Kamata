#pragma once
// The opening cinematic's city (docs/formats/CINEMATIC.md 3): R5.ALL entry 896, a pack of 23 sections. The split is the pack's own (r5_pack.h) with the cinematic's roles named; the models and skies are lifted by the
// course lifters (geometry/course_geometry.h), which read the same forms: a model is a course model without the course file's header, a sky is a course sky. Nothing here decides what the cinematic draws when.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/course_pack.h"
#include "assets/geometry/course_geometry.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCinematicScenes = 10;     // the scene chunks the script selects (`SelectScene` 0 to 9)
inline constexpr std::uint32_t kCityPackSections = 23;
inline constexpr std::uint32_t kCityNodeSection = 0;       // a course pack's section 0 (CINEMATIC.md 3.2)
inline constexpr std::uint32_t kCityReserveSection = 1;    // 9,088 bytes the game's code never reads
inline constexpr std::uint32_t kCityChainSection = 2;      // the transfer chain the script's `SendChain 3` sends (the city's textures)
inline constexpr std::uint32_t kCityFirstModelSection = 3; // scene chunk n: model section 3 + n, sky section 13 + n
inline constexpr std::uint32_t kCityFirstSkySection = 13;

// The sections as byte ranges of the pack, which must outlive them.
struct CinematicCitySections {
  std::span<const std::uint8_t> nodeTable;
  std::span<const std::uint8_t> reserve;
  std::span<const std::uint8_t> textureChain;
  std::array<std::span<const std::uint8_t>, kCinematicScenes> models;
  std::array<std::span<const std::uint8_t>, kCinematicScenes> skies;
};

// Cuts entry 896. Fails when the pack does not hold 23 sections or its offsets are not a pack's.
core::Outcome<CinematicCitySections> splitCinematicCity(std::span<const std::uint8_t> pack);

// The section a script step's pack word names. The game's `arg * 4 + pack` reads word `arg`, and word 0 of a pack is its count, so word `n` is section `n - 1` (`SendChain`'s argument). Fails for a word that is not a section.
core::Outcome<std::uint32_t> cinematicPackWordSection(std::uint32_t word);

struct CinematicScene {
  geometry::CourseGeometry model;           // the blocks and the visibility lists (no sky, no chain)
  std::vector<geometry::PassGeometry> sky;  // the sky's records (three in every scene)
};

struct CinematicCity {
  CourseNodeTable nodes;
  std::array<CinematicScene, kCinematicScenes> scenes;
};

// Lifts the node table, the ten models and the ten skies. Strict like the course lifters; the first section that fails is named.
core::Outcome<CinematicCity> liftCinematicCity(const CinematicCitySections& sections, unsigned threads = 1);

}  // namespace kamata::assets
