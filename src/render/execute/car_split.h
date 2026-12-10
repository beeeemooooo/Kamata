#pragma once
// The split of a car part's item by triangle (K13 round 9, ours; a device with `rhi::Caps::splitCarItems`: Metal by default, Direct3D 12 with `--dev-car-split on`): the runs of triangles whose every pixel has an alpha of one, which can
// be drawn solid (no blend, no discard, every channel written: opaque to a tile-based GPU), and the runs of the others, which keep their material's steps. Pure (no device): `makeCarSplits` (pipelines.h) makes
// the pipelines, the executor draws the runs (docs/behaviour/render-execute.md 2.3).
//
// A car's body is one material over thousands of triangles whose alpha varies inside the item (of the default cars' 31,652 triangles, 9,063 are one everywhere), so the item's bounds (`itemAlphaBounds`) settle
// nothing and every car draw is three blended, discarding steps: the pixels that pass the alpha test and are one or more (the mark set), the ones that pass below one, and the ones that fail.
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "render/execute/step_plan.h"
#include "render/frontend/scene.h"

namespace kamata::render {

// A run of an item's triangles, in the mesh's indices (as `Draw::firstIndex`): solid (every pixel's alpha is one) or not.
struct TriangleRun {
  std::uint32_t firstIndex = 0, indexCount = 0;
  bool solid = false;
  bool operator==(const TriangleRun&) const = default;
};

// The fewest triangles a solid run must have to be drawn as one (a shorter one joins the runs around it, drawn with the material's steps: always the same picture, one draw fewer).
inline constexpr std::uint32_t kMinSolidRunTriangles = 8;

// The runs of `item` of `mesh` in index order, which together cover the item: each triangle's bounds are `itemAlphaBounds` of that triangle alone (its three vertices and the texels its coordinates can reach), and a
// triangle is solid when they say one (`alphaIsOne`). Solid runs shorter than `minSolid` triangles are joined to their neighbours, and neighbouring runs of one kind are one. Empty when no run is solid (nothing
// to split), for an item whose index count is not a whole number of triangles, or one that is not bounded.
std::vector<TriangleRun> splitCarItem(const Scene& scene, const SceneMesh& mesh, const MeshItem& item, std::uint32_t minSolid = kMinSolidRunTriangles);

// What a car item's material makes of its solid runs: `oneStep`, the one step of the material's plan (`planSteps(state, stencilFromShader)`) that keeps the pixels of alpha one, and `solid`, the step those
// pixels take when they are drawn alone (`planSteps` with an alpha of one: one step, no discard).
struct CarSolidStep {
  unsigned oneStep = 0;
  PlannedStep solid;
  bool operator==(const CarSolidStep&) const = default;
};

// The split's step for `material`, or nothing when its items are not split (docs/behaviour/render-execute.md 2.3): a material whose alpha is the draw's tint (`Material::paintColour`), a blend other than
// source over (or none), a state that leaves the picture's alpha alone (the solid pipeline writes all four channels with no blend: the alpha 1.0 it would write and the mark it would leave are not the
// game's there), one whose pixels of alpha one would be kept by more than one step (or none), or whose step for them draws with another stencil reference than the solid one.
std::optional<CarSolidStep> carSolidStep(const Material& material, bool stencilFromShader);

// The draws of a split item in their order (the executor's `recordSplit`): the material's `stepCount` steps in their order, and in each the runs in index order, a solid run only in `oneStep` (with the
// split's own pipeline, `solid` true), every other run in every step. `draw(step, run, solid)` for each.
template <typename Draw>
void forEachSplitDraw(unsigned stepCount, unsigned oneStep, std::span<const TriangleRun> runs, Draw&& draw) {
  for (unsigned step = 0; step < stepCount; ++step) {
    for (std::size_t run = 0; run < runs.size(); ++run) {
      if (runs[run].solid && step != oneStep) continue;   // none of a solid run's pixels is kept by another step
      draw(step, run, runs[run].solid);
    }
  }
}

}  // namespace kamata::render
