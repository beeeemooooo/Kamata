#pragma once
// What the frame commands draw from: the renderer's assets of one course and three cars, made from the user's disc by the loader's own call
// (`assets::buildRenderAssets`). The commands hand them to `render::prepareScene` like the host will.
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>

#include "assets/render_assets.h"
#include "core/outcome.h"
#include "core/vec4.h"
#include "sim/car_build.h"
#include "view/view_facts.h"

namespace kamata::tool {

// The cars the frame tools put in a race: the models 0 to kFrameCars - 1.
constexpr std::int32_t kFrameCars = 3;

// What the frame tools take of a car's model besides its geometry: the facts a race's adapter would make of it (docs/behaviour/view.md 1). A frame car carries no
// suspension state, so the wheels hang at the height the car build leaves them at.
struct FrameCarDraw {
  sim::BuiltCar built;   // the model's build: `sim::carDrawFrame` makes the pose and the wheels' anchors from it
};

struct FrameSource {
  assets::RenderAssets assets;
  std::array<FrameCarDraw, kFrameCars> cars;
};

// The assets of course `courseIndex` with one car of each model the release has (the colour entry `colour` (the first by default) and the number `number`): the cars' textures of every model, for the material sheets and the material table. No car facts.
core::Outcome<assets::RenderAssets> loadAssetsOfAllModels(const std::filesystem::path& disc, std::size_t courseIndex, unsigned threads, std::int32_t colour = 0, std::uint32_t number = 1);

// `cars` holds each frame car's model build. Makes the assets of course number `courseIndex` (the position in the release's course list) and of cars of the models 0, 1 and 2 (the first
// colour entry and the numbers 1 to 3: a car without a number fails at level 2, docs/status/k3-r2c.md), on `threads` threads. Fails with the message of the first thing that cannot be read.
core::Outcome<FrameSource> loadFrameSource(const std::filesystem::path& disc, std::size_t courseIndex, unsigned threads);

}  // namespace kamata::tool
