#pragma once
// The cinematic's 2D picture as the 2D layer's quads and triangles (docs/behaviour/cinematic.md 3.1 and 4; registers D873, D879): two black bars (alpha 0x80, the game's one) over the screen's top 46 lines and bottom 42, the
// decaying white flash (the chip's ALPHA 0x68: Cd + Cs * FIX / 128, an additive white of the strength over 128), and the shots' effects of `0x235BA8` (cinematic_effects_layer.h). The layer is drawn after the scene's picture and
// its post passes (the 2D layer's place in the frame), so the bars cover the depth of field's picture too (ours: the game draws its bars first and the scene's passes after, and the oracle's frames show the bars black; the order
// is [assumed] to be of no difference to the picture). Plain data in, plain data out: no graphics API.
#include <cstdint>
#include <vector>

#include "render/frontend/layer2d.h"
#include "render/frontend/screen_fill.h"
#include "view/cinematic_frame.h"

namespace kamata::render {

// The 2D layer's pictures the cinematic's effects name (the host made them at load: sheets of the frame builder's `HudArt`, `kFirstHudTexture` plus the sheet): the banner (section 0x93) and the set of pictures of
// `assets::CinematicTextures` (the cards' and the flare's), by that set's index, which is what the frame carries (`view::kCinematicNoPicture` for none).
struct CinematicLayerPictures {
  TextureId banner = kNoTexture;
  std::vector<TextureId> pictures;   // by index of the set, made at load

  TextureId pictureOf(std::uint16_t index) const { return index < pictures.size() ? pictures[index] : kNoTexture; }
};

// The layer for `frame` on an output of `aspect` (width over height): the game's 640 columns in the middle of the layer, as the 3D picture's horizontal-plus projection has them, and every element enlarged by `fill`
// (screen_fill.h; none by default: the game's screen); the bars keep the layer's whole width (a wider output than 4:3 gets wider bars) and only their lines are moved. A tick with nothing to draw gives an empty layer.
Layer2d cinematicLayer(const view::CinematicFrame& frame, float aspect, const CinematicLayerPictures& pictures, const ScreenFill& fill = {});

// The layer the game draws into the picture before its grade: shot 37's rings (it draws them inside `0x235BA8`, before the post list, so the flash and the grade and the depth of field go over them, and the bars are not under
// them: D889, D912). The frame builder takes it as `FrameInputs::preGradeLayer`; the recorder draws it into the scene's colour. Empty for a tick with no rings. Placed and enlarged as `cinematicLayer`'s.
Layer2d cinematicPreGradeLayer(const view::CinematicFrame& frame, float aspect, const CinematicLayerPictures& pictures, const ScreenFill& fill = {});

}  // namespace kamata::render
