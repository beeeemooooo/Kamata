#pragma once
// The shots' 2D effects of `0x235BA8` as the 2D layer's items (docs/behaviour/cinematic.md 4; register D879), in the game's order, after the letterbox: shot 1's banner, shot 2's flare and shot 37's flash over the screen
// (shot 37's ring sprites are a layer of their own, drawn before the grade: `cinematicPreGradeLayer`, D883 and D912); the cards are a picture of their own (`cinematic_card_draw.h`). The particles of shots 13 and 36 are not
// in the 2D layer: they are sparks of the scene, depth tested against the cars (`FrameInputs::cinematicParticles`, D2007). Plain data in, plain data out.
#include "render/frontend/cinematic_layer.h"

namespace kamata::render {

// Appends the effects of `frame` to `layer` (the banner's and the flare's quads).
void appendCinematicEffects(Layer2d& layer, const view::CinematicFrame& frame, const CinematicLayerPictures& pictures);

// Appends shot 37's ring sprites of `frame` to `layer` (the game draws them into the picture inside `0x235BA8`, before the post list's grade: the flash it draws over them is in the grade, `ColourGradeFacts::flashMix`).
void appendCinematicRings(Layer2d& layer, const view::CinematicFrame& frame, const CinematicLayerPictures& pictures);

}  // namespace kamata::render
