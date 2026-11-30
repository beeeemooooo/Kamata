#pragma once
// The GPU's static skinning data for the opening cinematic's character (D2000): the vertices of the 44 parts and the shadow's and of every frame of every vertex animation, the weights, and each part's runs as the ui's
// one rule makes them (`ui::forEachSkinRun`), in the plain terms of `render::CharacterSkinData`. The host is the layer that knows the assets and the ui's maths; the skin pass packs the result for the shader.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "assets/cinematic_character.h"
#include "core/outcome.h"
#include "render/frontend/character_geometry.h"
#include "render/frontend/character_skin_data.h"

namespace kamata::host {

// `geometry` is the character's static geometry (`render::buildCharacterGeometry`: the slots the data's parts write). Fails for a character the GPU may not skin (`geometry.gpuRefusal`, with its reason) or one that
// does not have the 44 parts and the shadow's.
core::Outcome<render::CharacterSkinData> buildCharacterSkinData(const assets::CinematicCharacter& character, const render::SceneCharacterGeometry& geometry);

// What a scene's load makes of the GPU's data, and keeps until the skin pass takes it (the pass is made from it once; the scene's copy is then empty): the data, its fingerprint (the cache of the start-up check
// compares it, so a later load of the same character needs no data) or why there is none.
struct CharacterSkinSource {
  std::unique_ptr<render::CharacterSkinData> data;
  std::uint64_t fingerprint = 0;
  std::string error;   // empty when the GPU may skin the character and the data was made; else why not (the refusal of the geometry, or the failure)
};
CharacterSkinSource makeCharacterSkinSource(const assets::CinematicCharacter& character, const render::SceneCharacterGeometry& geometry);

}  // namespace kamata::host
