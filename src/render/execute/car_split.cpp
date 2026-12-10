#include "render/execute/car_split.h"

#include "render/execute/alpha_bounds.h"

namespace kamata::render {

std::vector<TriangleRun> splitCarItem(const Scene& scene, const SceneMesh& mesh, const MeshItem& item, std::uint32_t minSolid) {
  std::vector<TriangleRun> runs;
  if (item.indexCount == 0 || item.indexCount % 3 != 0) return runs;
  // Each triangle by its own bounds, neighbours of one kind joined.
  for (std::uint32_t first = item.firstIndex; first < item.firstIndex + item.indexCount; first += 3) {
    MeshItem triangle = item;
    triangle.firstIndex = first;
    triangle.indexCount = 3;
    const bool solid = alphaIsOne(itemAlphaBounds(scene, mesh, triangle));
    if (!runs.empty() && runs.back().solid == solid) runs.back().indexCount += 3;
    else runs.push_back({first, 3, solid});
  }
  // A short solid run is drawn with the steps of the runs around it, and then they are one run.
  std::vector<TriangleRun> joined;
  bool anySolid = false;
  for (TriangleRun run : runs) {
    if (run.solid && run.indexCount < 3 * minSolid) run.solid = false;
    anySolid = anySolid || run.solid;
    if (!joined.empty() && joined.back().solid == run.solid) joined.back().indexCount += run.indexCount;
    else joined.push_back(run);
  }
  if (!anySolid) joined.clear();
  return joined;
}

namespace {

// Whether a step of a material's plan draws the pixels of alpha one (a band pair's low half and a failing side whose pixels are all below one draw none), given the side of the alpha test such a pixel is on.
bool keepsAlphaOne(const PlannedStep& step, StepSide oneSide) {
  if ((step.pixels & PASS_VARIANT_BAND_LOW) != 0) return false;
  return step.side == StepSide::Whole || step.side == oneSide;
}

}  // namespace

std::optional<CarSolidStep> carSolidStep(const Material& material, bool stencilFromShader) {
  const OutputState& state = material.state.output;
  if (material.paintColour || !(isSourceOver(state.blend) || !state.blend.enabled) || !state.write.alpha) return std::nullopt;   // (a table colour's alpha is the draw's tint, not known here)
  constexpr AlphaBounds kOne{1.0f, 1.0f};
  const StepPlan one = planSteps(state, false, &kOne);
  if (one.count != 1 || one.step[0].markOnly) return std::nullopt;
  const StepPlan plan = planSteps(state, stencilFromShader);
  unsigned keeping = 0, oneStep = 0;
  for (unsigned i = 0; i < plan.count; ++i) {
    if (keepsAlphaOne(plan.step[i], one.step[0].side)) {
      ++keeping;
      oneStep = i;
    }
  }
  if (keeping != 1 || (!plan.step[oneStep].stencilFromShader && plan.step[oneStep].stencilRef != one.step[0].stencilRef)) return std::nullopt;
  return CarSolidStep{oneStep, one.step[0]};
}

}  // namespace kamata::render
