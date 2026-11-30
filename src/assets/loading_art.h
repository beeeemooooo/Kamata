#pragma once
// What the "Now Loading" screen reads of the executable (docs/behaviour/loading-screen.md 3), as the release row `LoadingRelease` names it: the picture (a 4-bit image of 496 x 32 texels with a palette of 16
// colours, white with an alpha, which the game keeps as a run of packets like the title's), the table of the ten glyph pieces the picture is cut into (`0x2443C0`'s), the curve a piece's size follows while it
// comes in (`0x244288`'s) and the three floats `0x245908` scales its layers by. Read once at load from the user's executable; never stored in the program. The host hands the words to `ui::LoadingScreen`
// (the ui layer does not include this one) and the picture to the renderer.
#include <array>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "assets/picture_run.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kLoadingPieces = 10;
inline constexpr std::uint32_t kLoadingCurveRows = 4;

// One piece of the table, the words as the executable holds them (32 bytes: the texture word, then twelve 16-bit words of which nine are read). The corner and the size of the part of the picture are in
// sixteenths of a texel (the chip's 12.4 texture coordinates); the anchor is the point of the piece (sixteenths of a pixel from its corner) the scale is about; the centre is where the anchor lies on the
// screen, as the chip's coordinate with the game's bias (0x8000 across, 0x8010 down); the threshold is the progress at which the piece starts to come in.
struct LoadingPieceWords {
  std::int16_t u = 0, v = 0, width = 0, height = 0;
  std::int16_t anchorX = 0, anchorY = 0;
  std::uint16_t centreX = 0, centreY = 0;
  std::int16_t threshold = 0;
};

struct LoadingWords {
  std::array<LoadingPieceWords, kLoadingPieces> pieces{};
  std::array<std::array<float, 4>, kLoadingCurveRows> curve{};   // each row: the piece's scale across and down, the span to the row's key, the key (a progress); the first row has no key
  float scaleStep = 0.0f, scaleBase = 0.0f, growStep = 0.0f;
};

struct LoadingArt {
  LoadingWords words;
  RunPicture picture;   // the one picture of the run
};

// Fails, saying what is wrong: a run that is not one 4-bit picture with its palette of 16, words the image lacks, a float that is not finite, a curve whose keys do not rise or whose spans are not positive, a piece
// that is empty or reads outside the picture, and a piece whose texture word does not name the run's picture (its block and its palette's).
core::Outcome<LoadingArt> readLoadingArt(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
