#pragma once
// A part's skin groups as the ui's skinning functions take them (`ui::SkinGroup`): the one conversion from the assets' groups, shared by the poser (which calls the functions) and the builder of the GPU's data (which
// makes the runs from the same groups, `ui::forEachSkinRun`).
#include <vector>

#include "assets/cinematic_character.h"
#include "ui/cinematic/character_skin.h"

namespace kamata::host {

inline std::vector<ui::SkinGroup> skinGroupsOf(const assets::CharacterPart& part) {
  std::vector<ui::SkinGroup> groups;
  groups.reserve(part.groups.size());
  for (const assets::CharacterSkinGroup& g : part.groups) groups.push_back({g.bones, g.vertexCount});
  return groups;
}

}  // namespace kamata::host
