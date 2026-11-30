#pragma once
// The cinematic's camera tracks (docs/formats/CINEMATIC.md 4): sections 0x6C to 0x8B of R5.ALL entry 897, the character pack. A track is one row of 64 bytes for every tick of its shot; the game's `0x22CC50` reads a
// row's eye, target, reference point and lens each tick and does not interpolate. The rest of the pack (the character, its skeleton and animations, the cards, the banner) is named in the format page and not read here.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCharacterPackSections = 148;
inline constexpr std::uint32_t kCameraFirstSection = 0x6C;
inline constexpr std::uint32_t kCameraTracks = 32;  // sections 0x6C to 0x8B (one, 0x7F, is never played)
inline constexpr std::uint32_t kFlareSection = 0x8C;
inline constexpr std::uint32_t kRingsSection = 0x8D;   // shot 37's ring picture: one 16 by 16 32-bit image (docs/behaviour/cinematic.md 4.2)
inline constexpr std::uint32_t kCardFirstSection = 0x8E;  // five cards, 0x8E to 0x92, each a compressed chain of pictures
inline constexpr std::uint32_t kBannerSection = 0x93;

struct CinematicCameraRow {
  std::array<float, 3> eye{};
  float lens = 0;  // the focal length (`0x22CC50` stores word 3 where the projection reads it)
  std::array<float, 3> target{};
  std::array<float, 3> reference{};  // the point the game takes a second direction from (`0x22CC50` subtracts it from the eye)
};

struct CinematicCameraTrack {
  std::vector<CinematicCameraRow> rows;  // one for every tick of the shot after its pre-roll
};

struct CinematicCameras {
  std::array<CinematicCameraTrack, kCameraTracks> tracks;
  // The track of character-pack section `section` (0x6C to 0x8B).
  const CinematicCameraTrack& track(std::uint32_t section) const { return tracks[section - kCameraFirstSection]; }
};

// One track: a section of the form above (the character pack's 0x6C to 0x8B, the menus' figure pack's section 15: docs/formats/MENU_FIGURE_PACK.md). Refuses what `readCinematicCameras` refuses of a track.
core::Outcome<CinematicCameraTrack> readCinematicCameraTrack(std::span<const std::uint8_t> section);

// Reads the 32 tracks of the character pack. Refuses a pack that does not hold 148 sections and a track whose header is not `4`, a positive row count and `15`, whose size is not 16 + 64 rows, or that holds a word
// that is not finite.
core::Outcome<CinematicCameras> readCinematicCameras(std::span<const std::uint8_t> pack);

}  // namespace kamata::assets
