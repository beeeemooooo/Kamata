#pragma once
// What a material's output state draws, as a list of steps (docs/behaviour/render-execute.md 2; K10 draw steps): which pixels of the draw each step takes and the stencil reference it draws with. The pipelines of the
// steps are `makeScenePipelines`'s; this is the decision alone, from the state and one device fact, so that it is tested with no device.
//
// The hardware cannot do in one draw what the alpha test's failure action and the stencil mark ask: the pixels that pass the test and the ones that fail it write different things (a step each), and a draw that
// writes the picture's alpha without marking it leaves the alpha's top bit, which depends on the pixel, in the stencil, so it is drawn once for the pixels of alpha one or more (reference 0x80) and once for the others
// (reference 0). A device whose pixel shader may write the stencil reference (`rhi::Caps::shaderStencilRef`) draws that pair as one step that gives the reference itself.
#include <array>
#include <cstdint>

#include "render/execute/execute_layout.h"
#include "render/frontend/pass_state.h"

namespace kamata::render {

// The part of the alpha test a step takes: all the pixels of the draw (no test that can fail them), the ones that pass it, or the ones that fail it.
enum class StepSide : std::uint8_t { Whole, Passing, Failing };

// The shader discards when `gVariant & 3` names the passing or the failing side, or a band bit is set; PASS_VARIANT_ALL is none of them. A new variant bit needs the shader's discard list and `takesEveryPixel` looked at.
static_assert(PASS_VARIANT_ALL == 0 && (PASS_VARIANT_PASSING | PASS_VARIANT_FAILING | PASS_VARIANT_BAND_HIGH | PASS_VARIANT_BAND_LOW) == 15, "scene.hlsl's discards are the variant bits; takesEveryPixel is the step with none set");

struct PlannedStep {
  StepSide side = StepSide::Whole;
  std::uint32_t pixels = 0;        // the draw's root word: the side and, for one half of a band pair, the band (`PASS_VARIANT_*`, execute_layout.h)
  std::uint8_t stencilRef = 0;     // the reference the step draws with (0 when the shader gives it)
  bool stencilFromShader = false;  // the pixel shader writes the reference (the step takes the place of a band pair)
  bool markOnly = false;           // the step writes the stencil reference alone, on the pixels where the draw's own depth is the picture's (the second step of a band pair drawn whole first: `planSteps` with bounds)
  bool operator==(const PlannedStep&) const = default;
};

struct StepPlan {
  std::array<PlannedStep, 4> step;   // the most a state names: the passing and the failing pixels, each split by band
  unsigned count = 0;
  bool operator==(const StepPlan&) const = default;
};

// Whether a step takes every pixel of its draw with no test of its own: the pixel shader then needs no `discard` (scene.hlsl's discards are all behind `gVariant`: the alpha test's two sides, the two bands), and a tile-based GPU keeps its
// hidden-surface removal for the draw. A step whose shader writes the stencil reference is not one: that shader is its own. (`planSteps` makes only `PASS_VARIANT_ALL` for a whole side; the static_assert ties it to the shader's discard list.)
constexpr bool takesEveryPixel(const PlannedStep& step) { return step.pixels == PASS_VARIANT_ALL && !step.stencilFromShader; }

// What is known of the alpha every pixel of a draw carries (scene.hlsl's `alpha`, 1.0 is the byte 0x80): each pixel's is within [lo, hi]. The default says nothing.
struct AlphaBounds {
  float lo = 0.0f, hi = 1.0f;
  bool operator==(const AlphaBounds&) const = default;
};

// Every pixel's alpha is one: a source-over blend by it is the draw's colour as it is, and the alpha it would write is 1.0.
// No slack is taken off as the tests' and the bands' bounds have (step_plan.cpp): a bound of one is exact (a vertex alpha of 1.0 or more times a texel byte of 255, the product held at one), and what is left out for it
// (the blend, the alpha left alone) is exact only at one. (The rasteriser's interpolation of vertices that are all one may still round a last bit off: far below what the picture's formats hold.)
constexpr bool alphaIsOne(const AlphaBounds& alpha) { return alpha.lo >= 1.0f; }

// The blend `(Cs - Cd) * As + Cd` (source over by the source's alpha): with an alpha of one it is `Cs`.
constexpr bool isSourceOver(const BlendState& b) { return b.enabled && b.a == BlendTerm::Source && b.b == BlendTerm::Destination && b.factor == BlendFactor::SourceAlpha && b.d == BlendTerm::Destination; }

// The steps `state` is drawn with. `stencilFromShader`: the device lets the pixel shader write the stencil reference, so a band pair is one step.
// `alpha` (`makeItemSteps` gives it; none: the material's steps): the bounds of the draw's alpha. An alpha test every pixel passes, or every pixel fails, is one step that
// takes every pixel (the side's pipeline, no `discard`; none at all when the failing pixels write nothing), and a band pair whose pixels are all on one side of one is that band's step alone. The pixels drawn and what each
// writes are the same as the unresolved steps': the steps left out are the ones whose every pixel the shader would discard.
// With bounds, a band pair that is left of a draw with no alpha test and no blend, which writes the depth under the usual test, is drawn whole first (`wholeThenMark`): every pixel with the mark's reference and no discard
// (an opaque draw to a tile-based GPU), then the mark cleared where the surviving pixel's alpha is below one (`markOnly`: the stencil alone, on the pixels whose depth is the draw's own). The colour, alpha, depth and mark
// left are the pair's wherever the draw's pixels at one place differ in depth (the nearest survives either way). Two of them at one depth and of different bands would not be: the pair leaves the low band's colour and
// no mark, the whole draw the later triangle's colour and the mark step no mark, so a high pixel drawn last would lose its mark and a later draw that tests it (a window's glass) would draw over a wall. `tiesInPlane`
// says the draw has such pixels (two of its triangles cover a common part of one plane, `itemOverlapsItselfInPlane`): its pair is kept. (Two triangles that cross share a line of pixels at most, whose depths are equal
// only by chance of the rounding; the mark step's own depth is the whole step's bit for bit, the device's vertex positions being invariant: metal_pipeline.mm.)
StepPlan planSteps(const OutputState& state, bool stencilFromShader, const AlphaBounds* alpha = nullptr, bool tiesInPlane = false);

}  // namespace kamata::render
