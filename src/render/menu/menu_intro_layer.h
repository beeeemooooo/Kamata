#pragma once
// The opening of New Entry as 2D geometry (docs/formats/MENU_INTRO.md, docs/status/k8/r5.md): the quads the game's five layer writers and the caption's inline packets make (`0x24B150` to `0x24AC20`, `0x24A388`),
// from the intro's frame, the timeline's slots and the pictures the host made. Pure: plain data in, `Quad2d`s out, in the layer's own 640 by 448 space (the game's `x = X - 1728`, `y = 2 * (Y - 1936)`, X and Y in
// pixels of the chip's coordinate); the caller anchors the groups (all of them in the middle of a wider layer: the opening is one 4:3 composition) and orders them by `depth`.
#include <array>
#include <cstdint>
#include <vector>

#include "render/frontend/layer2d.h"
#include "render/frontend/texture_id.h"

namespace kamata::render::menu {

inline constexpr std::size_t kIntroPictures = 13;

// A sprite of one of the writers' tables: the picture it is cut from (`kNoPicture`: none) and its window in texels of that picture's sheet.
inline constexpr std::uint8_t kNoPicture = 0xFF;
struct IntroSpriteArt {
  std::uint8_t picture = kNoPicture;
  float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
};
// The records of the four bodies (`assets::IntroTables`): the chip's coordinate words are x in the low half and y in the high, in sixteenths.
struct IntroGrowArt {
  IntroSpriteArt grow, settled;
  std::uint16_t centreX = 0, centreY = 0, halfWidth = 0, halfHeight = 0;
  std::uint32_t settledStart = 0, settledEnd = 0;
};
struct IntroFixedArt {
  IntroSpriteArt sprite;
  std::uint32_t start = 0, end = 0;
};
struct IntroPlacedArt {
  IntroSpriteArt sprite;
  std::int32_t width = 0, height = 0, x = 0, y = 0;
};
struct IntroBodiesArt {
  std::array<IntroGrowArt, 18> grow;
  std::array<IntroFixedArt, 8> pairs;
  std::array<IntroPlacedArt, 3> labels;
  std::array<IntroPlacedArt, 5> panels;
  IntroPlacedArt corner;
  std::array<std::int32_t, 4> travelFrom{}, travelTo{};
  float growStep = 0, smoothStep = 0, smoothBase = 0, colourStep = 0, fadeStep = 0;
  IntroSpriteArt plate;     // the title plate's sprite: its window (a half texel in from the cell, as the code's coordinates are) and picture
  IntroSpriteArt closing;   // the last body's one sprite (the closing line): its window and the picture it is cut from; its corners are the code's immediates
};

// What the host made of the opening's pack: a texture for each picture and its size in texels, and the tables
// (`assets::IntroTables`: the bodies' records and the plate's and the closing line's sprites). Without them (`hasBodies` false) the plate and the bodies are left out.
struct MenuIntroArt {
  struct Picture {
    TextureId texture = kNoTexture;
    std::uint16_t width = 0, height = 0;
  };
  std::array<Picture, kIntroPictures> pictures{};
  bool hasBodies = false;   // the tables read: the plate and the bodies are drawn (without them the pictures, bars, lines and captions are)
  IntroBodiesArt bodies;
};

// One slot's draw as the game calls `0x23FC28` (the request `view::MenuSceneKind::IntroSlot`): the picture, its ratio, its centre's offset from the screen's centre in sixteenths and its size.
struct IntroSlotDraw {
  std::uint32_t picture = 0;
  float ratio = 0.0f;
  float x = 0.0f, y = 0.0f;
  std::uint32_t width = 0, height = 0;
};

struct IntroInput {
  std::uint32_t frame = 0;
  int boxAlpha = 0;       // the fade box's alpha (0 to 255)
  int cursorAlpha = 0;    // 0: no cursor
  int cursorY = 0;        // the line the cursor sits on, in layer pixels
  float cursorX = 0.0f;   // where the text on that line ends
  std::vector<IntroSlotDraw> slots;
};

// A layer of the opening, drawn in the order of `depth` (a larger depth over a smaller one).
struct IntroGroup {
  std::uint32_t depth = 0;
  std::vector<Quad2d> quads;
};

// The depths of the groups: the opening's own order, from the pictures to the cursor. The caption's text (depth 0xFFFFFF in `menu_layer.cpp`) lies between the fade box and the cursor.
inline constexpr std::uint32_t kIntroDepthPictures = 1, kIntroDepthBodies = 2, kIntroDepthDim = 3, kIntroDepthScanLines = 4, kIntroDepthBars = 5, kIntroDepthPlate = 6, kIntroDepthFirstBody = 7, kIntroDepthBox = 8, kIntroDepthCursor = 0x1000000;
// The bodies 2 to 4 are drawn before the dimming quad and the first body after it: the game inserts the first one's packets into the list the dimming quad and the plate are in, which it runs back to front.

// The groups of one tick of the opening. An empty group is left out.
std::vector<IntroGroup> buildIntroLayers(const IntroInput& input, const MenuIntroArt& art);

}  // namespace kamata::render::menu
