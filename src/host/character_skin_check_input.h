#pragma once
// What the start-up check of the character's GPU skinning (live/character_skin_check.h) needs of a scene, as one view, and where it puts its answer: the poser that makes the ticks, the static geometry the slots are
// paired by, the GPU's data the load made (the pass takes it) and the mode the scene poses with from then on.
#include "host/character_skin_data.h"
#include "host/cinematic_character.h"
#include "render/frontend/character_geometry.h"

namespace kamata::host {

struct CharacterSkinCheckInput {
  CinematicCharacterPoser& poser;
  const render::SceneCharacterGeometry& geometry;
  CharacterSkinSource& source;
  CharacterSkinning& mode;   // set by the check: the GPU when it passed, else the CPU
};

}  // namespace kamata::host
