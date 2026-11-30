#pragma once
// Where the game's draws put a screen's top left corner in the chip's coordinates, shared by the screens that place sprites in the chip's own words (the title's table, the loading screen's pieces): the chip's
// offset of the field's centre (x 2048 - 320, y 2048 - 112) removed, and a field line being two rows of the 448-row picture (docs/behaviour/render-title.md 2; the picture the renderer's `ScreenDraw` is in).
namespace kamata::ui {

inline constexpr float kChipOffsetX = 1728.0f, kChipOffsetY = 1936.0f;

// A coordinate in the chip's sixteenths, as a pixel of the 640 x 448 picture.
inline constexpr float chipScreenX(float sixteenths) { return sixteenths / 16.0f - kChipOffsetX; }
inline constexpr float chipScreenY(float sixteenths) { return (sixteenths / 16.0f - kChipOffsetY) * 2.0f; }

}  // namespace kamata::ui
