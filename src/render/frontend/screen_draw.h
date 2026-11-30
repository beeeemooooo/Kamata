#pragma once
// The picture of a screen outside the race (the title, the loading screen; later the menus) as the renderer draws it (docs/behaviour/render-screen.md; register D520): a list of four-cornered
// primitives in the game's own screen, back to front, as plain data. It is made from a screen's frame (`view::TitleFrame`, ...) by that screen's builder (`buildTitleDraw`, ...), and
// `render::ScreenPass` draws any of them. No graphics API type, no pointer, no descriptor slot, no wall-clock value: the same frame gives the same `hashScreenDraw` on every compiler and every run.
//
// It is not the 2D layer (`Layer2d`, the HUD's): that one is frozen, is part of the race's command stream, and has no colour per corner on a textured quad, no texture read in perspective and no
// multiplying blend, all of which the game's screens draw with. It is not the logo's list either (`LogoDraw`), whose picture reads the field before it.
//
// The unit is the game's screen of 640 x 448 pixels, the origin at the top left, x to the right and y down (the game places these draws in a field of 224 lines: a builder doubles them). A picture starts
// from black. Colours are straight floats in which 1 is the chip's 0x80 ("one"); a colour or an alpha above 1 is held to 1 by the RGBA8 target; only `Multiply` keeps an alpha above 1, up to 2 (`screen.hlsl`), as the chip's blend multiplies by it and holds the result at white.
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include "render/frontend/game_screen.h"

namespace kamata::render {

// Version 1: the first list.
constexpr std::uint32_t kScreenDrawVersion = 1;

// The list's unit is a pixel of the game's screen (`game_screen.h`).
constexpr float kScreenWidth = static_cast<float>(kGameScreenColumns);
constexpr float kScreenHeight = static_cast<float>(kGameScreenRows);

constexpr std::uint32_t kNoScreenImage = 0xFFFFFFFFu;

// The picture as it is drawn so far, read as an image: the pass copies it once before each run of consecutive primitives that name this image, so they all read the picture as it was before the run. The cinematic's cards read their own picture so (the bars,
// `0xB0` over the picture: a glow).
constexpr std::uint32_t kDrawnScreenImage = 0xFFFFFFFEu;

// How a primitive meets what is under it: the chip's ALPHA register values the screens use. `Cs` is the primitive's colour (its texel times its corner colour), `As` its alpha, `Cd` what is under it.
enum class ScreenBlend : std::uint8_t {
  Over,       // 0x44: (Cs - Cd) * As + Cd
  Add,        // 0x48: Cs * As + Cd
  Multiply,   // 0x89: Cd * As (the primitive's colour is not read; an alpha above 1 brightens)
  Subtract,   // 0x42: Cd - Cs * As (the cinematic's dark fades; the sum is held at black)
};

enum class ScreenFilter : std::uint8_t { Point, Linear };
enum class ScreenWrap : std::uint8_t { Clamp, Repeat };

// One corner: its place, its texture coordinate and its colour. The texture coordinate is homogeneous, as the chip's S, T and Q: the picture is read at (s / q, t / q), 0 to 1 across it, and s, t and q
// are each interpolated across the primitive in the screen (a flat sprite has q = 1 at every corner).
struct ScreenCorner {
  float x = 0.0f, y = 0.0f;
  float s = 0.0f, t = 0.0f, q = 1.0f;
  float red = 1.0f, green = 1.0f, blue = 1.0f, alpha = 1.0f;
};

// One primitive: four corners in the order of a strip (the triangles are corners 0, 1, 2 and 1, 2, 3; a rectangle gives top left, top right, bottom left, bottom right), the picture it reads (an index
// into the images the pass was made with, or `kNoScreenImage`: the corner colours alone) and how. A picture's colour and alpha multiply the corner's.
struct ScreenQuad {
  std::array<ScreenCorner, 4> corners;
  std::uint32_t image = kNoScreenImage;
  ScreenBlend blend = ScreenBlend::Over;
  ScreenFilter filter = ScreenFilter::Linear;
  ScreenWrap wrap = ScreenWrap::Clamp;
};

struct ScreenDraw {
  std::vector<ScreenQuad> quads;   // drawn in order, the first at the back
  // The rows the primitives may reach, in the screen's 448 (the chip's scissor: the cinematic's cards stop at the letterbox's rows); outside them the picture stays black. The default is the whole screen, and a draw that has
  // it hashes as it did before the fields existed.
  float clipTop = 0.0f, clipBottom = kScreenHeight;
};

// The most primitives a picture may hold (the pass's buffers are sized by it). A draw over it is refused by the pass, never cut.
constexpr std::size_t kMaxScreenQuads = 1024;
constexpr bool withinCapacity(const ScreenDraw& draw) { return draw.quads.size() <= kMaxScreenQuads; }

// The value-by-value hash (version first, the count, then every primitive in order, every field by value).
std::uint64_t hashScreenDraw(const ScreenDraw& draw);

// A rectangle of one colour with no picture: (x0, y0) to (x1, y1).
ScreenQuad screenFill(float x0, float y0, float x1, float y1, float red, float green, float blue, float alpha, ScreenBlend blend = ScreenBlend::Over);

static_assert(std::is_trivially_copyable_v<ScreenQuad>, "a primitive is plain data");

}  // namespace kamata::render
