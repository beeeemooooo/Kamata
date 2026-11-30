#pragma once
// The Namco logo of one tick as the renderer draws it (docs/behaviour/render-logo.md; K3b logo L3): the list of primitives of the game's per-tick draw, in the game's own screen, as plain data. It is
// made from the logo screen's `view::LogoFrame` (the arguments of the game's draw calls) by `buildLogoDraw`, and `render::LogoPass` draws it. No graphics API type, no pointer, no descriptor slot,
// no wall-clock value: the same facts give the same `hashLogoDraw` on every compiler and every run.
//
// The unit is the game's field of 640 x 224 pixels (each field line is two rows of the 448 the picture shows), the origin at the top left, x to the right and y down, floats in pixels. Colours are the
// game's bytes: the colour channels 0 to 255 and the alpha 0 to 128 with 0x80 meaning one (`kLogoAlphaOne`). The lists are drawn in one fixed order, the order of the game's GS stream (render-logo.md 2): the model's base list, the
// feedback (the previous field's picture laid over), the model's environment list, the sprites, the points, the black shade and last the dots' streaks. The logo's picture is its own double
// buffer: it is not the scene and not the 2D layer, because the feedback reads the field before it back (a 2D layer is cleared every frame and has no history).
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "render/frontend/game_screen.h"

namespace kamata::render {

// Version 1: the first draw list. Every field starts from black: the logo's tick clears its picture first (assumed: `0x220E10`, not read).
constexpr std::uint32_t kLogoDrawVersion = 1;

// The game's field, the unit of every coordinate below.
constexpr float kLogoWidth = static_cast<float>(kGameScreenColumns);
constexpr float kLogoHeight = 224.0f;
// The rows of the picture the field is shown as (each field line is two): the logo is drawn into a picture of 640 by this, times a whole number.
constexpr std::uint32_t kLogoRows = kGameScreenRows;
constexpr std::uint32_t kLogoRowsPerLine = 2;
// The byte a colour's alpha is one at (the graphics chip's 0x80); a larger alpha adds more than the source.
constexpr std::uint32_t kLogoAlphaOne = 0x80;

struct LogoColour {
  std::uint8_t red = 0, green = 0, blue = 0;
  std::uint8_t alpha = static_cast<std::uint8_t>(kLogoAlphaOne);
};

// One dot of the wordmark drawn as a point (the second phase: `0x2B83D0`): the one pixel that holds (x, y), blended over what is there by the alpha (the game's blend "source over") after the
// fog has pulled the colour towards black by `fog` (255: no fog, 0: black).
struct LogoPoint {
  float x = 0.0f, y = 0.0f;
  LogoColour colour;
  std::uint8_t fog = 255;
};

// A triangle of one colour, added to the picture by the alpha (the first phase's streak of a dot: `0x2B7F90`).
struct LogoTriangle {
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f;
  LogoColour colour;
};

// A rectangle of one of the logo file's pictures (`assets::LogoFile::images`; the atlas's pieces), drawn at (x0, y0) to (x1, y1) with the picture's texels from (u0, v0) to (u1, v1) (0 to 1 across the
// picture), multiplied by the colour (0x80 is one) and blended: added by the alpha (the game's 0x48) or over by it (0x44).
struct LogoSprite {
  std::uint32_t image = 0;
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
  float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
  LogoColour colour;
  bool additive = false;
};

// One of the model's five parts (the letters n, a, m, c and o as a thin plate), drawn in 3D when `draw` is set: turned about the x axis by `rotationX` and moved by `translation` (the game's pose, `0x2B9198`).
struct LogoPart {
  bool draw = false;
  float rotationX = 0.0f;
  float translationY = 0.0f, translationZ = 0.0f;
};
constexpr std::size_t kLogoParts = 5;

struct LogoDraw {
  std::vector<LogoTriangle> triangles;
  std::array<LogoPart, kLogoParts> parts;
  std::vector<LogoSprite> sprites;
  std::vector<LogoPoint> points;
  float shade = 0.0f;                    // the black rectangle over the whole field, drawn over by this alpha (0 to 1; 0 draws nothing)
  std::uint32_t feedbackAlpha = 0;       // the nine copies of the previous field's picture are laid over by this alpha byte over `kLogoAlphaOne` times the picture's alpha (0: no feedback)
};

// The most of each list a draw may hold (the pass's buffers are sized by them): 2,729 dots, each three triangles or a point, and room for the sprites.
constexpr std::size_t kMaxLogoTriangles = 4096 * 3;
constexpr std::size_t kMaxLogoPoints = 4096;
constexpr std::size_t kMaxLogoSprites = 256;
constexpr bool withinCapacity(const LogoDraw& draw) { return draw.triangles.size() <= kMaxLogoTriangles && draw.points.size() <= kMaxLogoPoints && draw.sprites.size() <= kMaxLogoSprites; }

// The value-by-value hash (version first, then every list in order, every field by value; the counts are mixed in, never the capacity). It does not check the capacity: the pass and `buildLogoDraw` refuse a draw over it.
std::uint64_t hashLogoDraw(const LogoDraw& draw);

static_assert(std::is_trivially_copyable_v<LogoPoint> && std::is_trivially_copyable_v<LogoTriangle> && std::is_trivially_copyable_v<LogoSprite>, "the lists are plain data");

}  // namespace kamata::render
