#pragma once
// What a material's output state draws, as a list of steps (docs/behaviour/render-execute.md 2; K10 draw steps): which pixels of the draw each step takes and the stencil reference it draws with. The pipelines of the
// steps are `makeScenePipelines`'s; this is the decision alone, from the state and one device fact, so that it is tested with no device.
//
// The hardware cannot do in one draw what the alpha test's failure action and the stencil mark ask: the pixels that pass the test and the ones that fail it write different things (a step each), and a draw that
// writes the picture's alpha without marking it leaves the alpha's top bit, which depends on the pixel, in the stencil, so it is drawn once for the pixels of alpha one or more (reference 0x80) and once for the others
// (reference 0). A device whose pixel shader may write the stencil reference (`rhi::Caps::shaderStencilRef`) draws that pair as one step that gives the reference itself.
#include <array>
#include <cstdint>

#include "render/frontend/pass_state.h"

namespace kamata::render {

// The part of the alpha test a step takes: all the pixels of the draw (no test that can fail them), the ones that pass it, or the ones that fail it.
enum class StepSide : std::uint8_t { Whole, Passing, Failing };

struct PlannedStep {
  StepSide side = StepSide::Whole;
  std::uint32_t pixels = 0;        // the draw's root word: the side and, for one half of a band pair, the band (`PASS_VARIANT_*`, execute_layout.h)
  std::uint8_t stencilRef = 0;     // the reference the step draws with (0 when the shader gives it)
  bool stencilFromShader = false;  // the pixel shader writes the reference (the step takes the place of a band pair)
  bool operator==(const PlannedStep&) const = default;
};

struct StepPlan {
  std::array<PlannedStep, 4> step;   // the most a state names: the passing and the failing pixels, each split by band
  unsigned count = 0;
  bool operator==(const StepPlan&) const = default;
};

// The steps `state` is drawn with. `stencilFromShader`: the device lets the pixel shader write the stencil reference, so a band pair is one step.
StepPlan planSteps(const OutputState& state, bool stencilFromShader);

}  // namespace kamata::render
