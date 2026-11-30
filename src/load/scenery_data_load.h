#pragma once
// `sim::SceneryData` from the disc (docs/behaviour/scenery-objects.md): the events of the race's table (`assets::readSceneryEvents`), the five skeletons, the animations the events name and the wing-beat tracks of the
// course group's pack (`assets::SceneryPack`), and the words of the executable's data section the motion reads. The loader reads no file: the caller hands it the pack's bytes. A course with no events gives an
// empty record (the step then does nothing).
#include <cstdint>
#include <span>
#include <vector>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "assets/scenery_models.h"
#include "core/outcome.h"
#include "sim/scenery_data.h"

namespace kamata::load {

struct SceneryRequest {
  std::uint32_t group = 0;           // the course group (the hub's word +0x18)
  std::uint32_t courseSub = 0;       // the course of the group (the hub's word +0x1C): the events that exist on it are checked against `lightNodes`
  bool reverse = false;       // the hub's direction word (+0x10) is not zero
  bool replayTable = false;          // the replay's and demo's table (the silence word is not zero) rather than the race's
  std::uint32_t lightNodes = 0;      // how many nodes the course's light covers: an event that exists on the course names a light node below it
};

// Fails, saying why, for what `assets::readSceneryEvents` and the pack's lifts refuse, an event of a type with no row of `sim::kSceneryTypes` (0xE to 0x11), a skeleton of more than one bone with fewer bones than its type has parts (the draw gives part `i` bone `i`), a skeleton with fewer bones than its type's motion moves, more
// flagged bones than its animation's translation track holds triples, a wing-beat track with fewer bones than the bird's skeleton, a light node outside the course's light, and a word of the executable that is not in its
// file bytes or is not the copy of pi or 2 pi the others are.
core::Outcome<sim::SceneryData> loadSceneryData(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, std::span<const std::uint8_t> pack, const SceneryRequest& request);

// The types of scenery object the race's table of events names, ascending, each with the parts, texture chain and environment pass the game's start function and draw give it (`sim::kSceneryTypes`): what the
// renderer's assets lift (`assets::liftScenery`). Fails for what `assets::readSceneryEvents` refuses and for an event of a type with no row of the table.
core::Outcome<std::vector<assets::SceneryTypeRequest>> sceneryTypeRequests(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, std::uint32_t group, bool reverse, bool replayTable);

}  // namespace kamata::load
