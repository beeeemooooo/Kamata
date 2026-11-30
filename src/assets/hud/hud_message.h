#pragma once
// What the mesh text is made of (docs/formats/HUD.md 6): the glyph meshes of the common file with the advance of each character, and the message line's string and scales. The glyphs
// and the advances are the executable's and the disc's, read at load.
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/hud/hud_mesh.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

constexpr std::uint32_t kMeshGlyphs = 0x5E;                 // the glyphs of a mesh font: the characters from `!` to `~` (the space has none)
constexpr std::uint32_t kMeshAdvances = kMeshGlyphs + 1;    // the space has an advance too
constexpr std::uint32_t kMessageScales = 6;   // the message line's three and the TIME UP banner's three, the executable's order
constexpr std::uint32_t kGlyphColourIndex = 64;             // every vertex of every glyph (the draw adds 0xA3: table word 0xE3)

struct HudMeshFont {
  std::vector<HudMesh> glyphs;                              // by character - 0x21
  std::array<float, kMeshAdvances> advance{};               // by character - 0x20
  float terminatorAdvance = 0.0f;   // the table's word 32 before its start, which the width routine `0x2596B8` reads for the NUL that ends a string (the original reads one word too many; D352)
};

// The floats of the start countdown (`0x256B88`, docs/behaviour/hud.md 9.14) as the executable keeps them, 11 in a row from `HudRelease::countdownConstants`, and the string it shows after its 1.
constexpr std::uint32_t kCountdownConstants = 11;
struct HudCountdown {
  std::string goText;            // "   GO": the spaces advance the cursor and draw nothing
  float ringDegree = 0.0f;       // pi / 180: the ring's angles are in degrees
  float ringStep = 0.0f;         // 14.4 degrees: one dash of the 25
  float ringHalfTurn = 0.0f;     // pi: the first dash's angle
  float ringSqueeze = 0.0f;      // 0.96: the ring's y
  float ringLength = 0.0f;       // 0.3 of a step: the arc a dash covers
  float digitScale = 0.0f;       // 2.2
  float digitDegree = 0.0f;      // pi / 180: the digit's turn ramps are in degrees
  float digitQuarter = 0.0f;     // pi / 2: where the digit's turn about y starts from
  float goX = 0.0f;              // 321: the GO's centre, to which the width routine adds its minus half
  float goGrowth = 0.0f;         // 0.28: the GO's scale per step of its ramps
  float goDegree = 0.0f;         // pi / 180: the GO's turn about x
};

// The scales are in the executable's order: the message line's (while it fades in, while it fades out, and in between), then the TIME UP banner's (while it fades in, at rest, and its glow).
struct HudMessage {
  std::string text;                                         // "WRONG   WAY": the spaces advance the cursor and draw nothing
  std::string timeUp;                                       // " TIME    UP"
  std::array<float, kMessageScales> scales{};
};

// The font's meshes from section `release.commonGlyphSection` of the common file `pack` and its advances from the executable. Fails, saying why, for a pack that is not one, a mesh that does
// not read, a vertex whose colour index is not `kGlyphColourIndex` or a table the executable cannot answer.
core::Outcome<HudMeshFont> readHudMeshFont(std::span<const std::uint8_t> commonPack, const ExecutableImage& image, const HudRelease& release);

// The start countdown's floats and GO string (`HudRelease::countdownConstants`, `goText`). Fails for a string that is empty, unterminated or holds a character the mesh font has no advance for.
core::Outcome<HudCountdown> readHudCountdown(const ExecutableImage& image, const HudRelease& release);

// The message string and scales. Fails for a string that is empty, unterminated or holds a character the mesh font has no advance for (outside 0x20 to 0x7E).
core::Outcome<HudMessage> readHudMessage(const ExecutableImage& image, const HudRelease& release);

}  // namespace kamata::assets
