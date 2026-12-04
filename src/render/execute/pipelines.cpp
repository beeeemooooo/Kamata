#include "render/execute/pipelines.h"

#include <cstddef>

#include "render/execute/execute_layout.h"
#include "render/execute/step_plan.h"
#include "render/frontend/scene.h"
#include "rhi/error.h"

#include "g_scene_lit_ps.h"
#include "g_scene_lit_vs.h"
#include "g_scene_ps.h"
#include "g_scene_obj_ps.h"
#include "g_scene_obj_rt_ps.h"
#include "g_scene_obj_vs.h"
#include "g_scene_rt_hits_ps.h"
#include "g_scene_rt_ps.h"
#include "g_scene_rt_vs.h"
#include "g_scene_sref_ps.h"
#include "g_scene_vs.h"

namespace kamata::render {

namespace {

constexpr rhi::Layout kSceneLayout = rhi::makeLayout("scene", /*graphics*/ true, {rhi::constantsParam(0, ROOT_WORDS)});

// SceneVertex's attributes (scene.h): position, normal, colour, uv and the second colour in one vertex buffer.
constexpr rhi::VertexAttr kAttributes[] = {
    {"POSITION", 0, rhi::VertexFormat::Float3, 0, 0},
    {"NORMAL", 0, rhi::VertexFormat::Float3, 0, 12},
    {"COLOR", 0, rhi::VertexFormat::Float4, 0, 24},
    {"TEXCOORD", 0, rhi::VertexFormat::Float2, 0, 40},
    {"COLOR", 1, rhi::VertexFormat::Float3, 0, 48},
};
// The RT-lighting variant adds the baked light (render/raytrace/rt_bake.h: two float3 a vertex, in the buffer of slot 1, the same vertex index and base vertex as the scene's).
constexpr rhi::VertexAttr kLightingAttributes[] = {
    {"POSITION", 0, rhi::VertexFormat::Float3, 0, 0},
    {"NORMAL", 0, rhi::VertexFormat::Float3, 0, 12},
    {"COLOR", 0, rhi::VertexFormat::Float4, 0, 24},
    {"TEXCOORD", 0, rhi::VertexFormat::Float2, 0, 40},
    {"COLOR", 1, rhi::VertexFormat::Float3, 0, 48},
    {"TEXCOORD", 1, rhi::VertexFormat::Float3, 1, 0},
    {"TEXCOORD", 2, rhi::VertexFormat::Float3, 1, 12},
};
static_assert(sizeof(SceneVertex) == 60 && offsetof(SceneVertex, normal) == 12 && offsetof(SceneVertex, colour) == 24 && offsetof(SceneVertex, uv) == 40 && offsetof(SceneVertex, colourB) == 48);

constexpr rhi::BlendDesc kNoWrite = {false, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0};
// The shadow's: the picture towards the shadow's colour by its alpha (`Cs As + Cd (1 - As)`), colour only (the picture's alpha is the frame alpha the cars' marks read).
constexpr rhi::BlendDesc kDarken = {true, rhi::BlendFactor::SrcAlpha, rhi::BlendFactor::InvSrcAlpha, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x7};

// `rayTraced`: the ray-traced reflection variant of the scene shader (the environment passes of the cars and the scenery objects with ray-traced reflections on). `stencilFromShader`: the variant whose pixel shader
// writes the stencil reference (SV_StencilRef: the pixels of alpha one or more get the mark bit, the others none; the draws that name it take neither band).
// `objects` (RT lighting L3): 1 the objects' light variant (the car-shaded passes), 2 the same with the ray-traced reflections of the environment passes.
rhi::GraphicsDesc baseDesc(bool rayTraced = false, bool stencilFromShader = false, bool lighting = false, bool lightHits = false, int objects = 0) {
  rhi::GraphicsDesc d;
  d.layout = &kSceneLayout;
  if (objects != 0) {   // the objects' light variant (L3): the scene's own vertex layout
    d.vs = {"scene-obj-vs", rhi::ShaderStage::Vertex, g_scene_obj_vs, sizeof g_scene_obj_vs};
    d.ps = objects == 2 ? rhi::ShaderRef{"scene-obj-rt-ps", rhi::ShaderStage::Pixel, g_scene_obj_rt_ps, sizeof g_scene_obj_rt_ps} : rhi::ShaderRef{"scene-obj-ps", rhi::ShaderStage::Pixel, g_scene_obj_ps, sizeof g_scene_obj_ps};
  } else if (lighting) {   // the RT-lighting course variant (L2a): the baked light's second vertex buffer (kLightAttributes)
    d.vs = {"scene-lit-vs", rhi::ShaderStage::Vertex, g_scene_lit_vs, sizeof g_scene_lit_vs};
    d.ps = {"scene-lit-ps", rhi::ShaderStage::Pixel, g_scene_lit_ps, sizeof g_scene_lit_ps};
  } else if (rayTraced) {
    d.vs = {"scene-rt-vs", rhi::ShaderStage::Vertex, g_scene_rt_vs, sizeof g_scene_rt_vs};
    d.ps = lightHits ? rhi::ShaderRef{"scene-rt-hits-ps", rhi::ShaderStage::Pixel, g_scene_rt_hits_ps, sizeof g_scene_rt_hits_ps} : rhi::ShaderRef{"scene-rt-ps", rhi::ShaderStage::Pixel, g_scene_rt_ps, sizeof g_scene_rt_ps};
  } else {
    d.vs = {"scene-vs", rhi::ShaderStage::Vertex, g_scene_vs, sizeof g_scene_vs};
    d.ps = stencilFromShader ? rhi::ShaderRef{"scene-sref-ps", rhi::ShaderStage::Pixel, g_scene_sref_ps, sizeof g_scene_sref_ps} : rhi::ShaderRef{"scene-ps", rhi::ShaderStage::Pixel, g_scene_ps, sizeof g_scene_ps};
  }
  d.attrs = lighting ? kLightingAttributes : kAttributes;
  d.attrCount = lighting ? 7 : 5;
  d.colorFormats[0] = kSceneColourFormat;
  d.colorFormats[1] = kSceneMotionFormat;
  d.colorFormats[2] = kSceneReactiveFormat;
  d.depthFormat = kSceneDepthFormat;
  d.depthStencil.depthTest = true;
  d.depthStencil.depthWrite = true;
  d.depthStencil.depthFunc = rhi::Compare::GreaterEqual;  // reversed-Z: greater is nearer
  d.raster.cull = rhi::CullMode::None;                    // the strips alternate winding; the original culls by running code, not data
  return d;
}

[[noreturn]] void refuse(const char* what) { rhi::fail(rhi::kLimitExceeded, what, __FILE__, __LINE__); }

// ---- the pipelines of the pass states ----------------------------------------------------------------------------------------------------
//
// A draw is made with the output state of its material (render/frontend/pass_state.h; for a car docs/behaviour/car-draw-passes.md 2, for the course course-draw-passes.md 4). What the targets' hardware cannot do in one draw is split:
//
// * The alpha test's failure action writes different things for the pixels that pass and the ones that fail (colour and alpha without the depth, the depth alone, the colour without the
//   alpha), and the depth write is a pipeline state: a part whose test can fail is drawn twice, the shader taking the pixels that pass in one draw and the ones that fail in the other.
// * The picture's alpha is written as the draw's alpha, never blended: the alpha channel's blend is `One, Zero` whatever the colour's is. (The original also ORs the mark into it; see below.)
// * The destination alpha test and the mark are a stencil bit that mirrors the alpha's top bit (`kMarkStencilBit`). The picture's alpha itself keeps the draw's alpha: where the bit is set
//   the alpha is 0x80 or more and where it is clear it is below, so `Cs * Ad` is only read where the bit is clear, and the test keeps it from the other pixels. A draw that does not mark leaves
//   the top bit of the alpha it writes, which depends on the pixel, and a stencil op cannot see the shader's alpha: such a draw is made once for the pixels of alpha one or more (reference
//   one) and once for the others (reference zero). A draw that marks, or tests the bit, has a constant reference. (The pixel shader can give the reference itself, SV_StencilRef: where the device
//   says it may (`rhi::Caps::shaderStencilRef`) the pair is one step with a shader of its own, `g_scene_sref_ps`, K10 draw steps. The NVIDIA adapter's D3D12 driver refuses a pipeline whose shader
//   writes it, observed 2026-11-08, D261, and says so: the pair stays two steps there; a driver that says yes and refuses the pipeline falls back to the pair, `makeScenePipelines`.)
// * Blends: the four equations the draws use (ALPHA 0x44, 0x48, 0x58, 0x68) map to the colour blend (SrcAlpha, InvSrcAlpha), (SrcAlpha, One), (DestAlpha, One) and (One, One) with the
//   shader scaling the colour by the fixed factor. No dual-source blending: it would give up the motion and reactive targets (D3D12 allows it on target 0 only) and none of the four needs
//   a second source (D262).
rhi::Compare compareOf(Compare c) {
  switch (c) {
    case Compare::Never: return rhi::Compare::Never;
    case Compare::Always: return rhi::Compare::Always;
    case Compare::Less: return rhi::Compare::Less;
    case Compare::LessEqual: return rhi::Compare::LessEqual;
    case Compare::Equal: return rhi::Compare::Equal;
    case Compare::GreaterEqual: return rhi::Compare::GreaterEqual;
    case Compare::Greater: return rhi::Compare::Greater;
    case Compare::NotEqual: return rhi::Compare::NotEqual;
  }
  return rhi::Compare::Always;
}

// The colour blend of the equation `(A - B) * factor + D` (the alpha channel is the caller's: unblended). Only the equations the draws use are made; another is a state the model names and the
// executor does not draw yet.
rhi::BlendDesc blendOf(const BlendState& b) {
  rhi::BlendDesc d;
  if (!b.enabled) return d;
  d.enable = true;
  d.srcAlpha = rhi::BlendFactor::One;
  d.dstAlpha = rhi::BlendFactor::Zero;
  if (b.a != BlendTerm::Source || b.d != BlendTerm::Destination) refuse("a pass blend equation that is not (Cs - X) * factor + Cd");
  if (b.b == BlendTerm::Destination) {   // (Cs - Cd) * factor + Cd is Cs * factor + Cd * (1 - factor)
    if (b.factor == BlendFactor::Fixed) {   // the lerp by a constant of the cinematic's character: the constant is the command list's, set per step
      d.src = rhi::BlendFactor::Constant;
      d.dst = rhi::BlendFactor::InvConstant;
      return d;
    }
    if (b.factor != BlendFactor::SourceAlpha) refuse("a pass blend (Cs - Cd) * factor + Cd whose factor is not the source's alpha or a constant");
    d.src = rhi::BlendFactor::SrcAlpha;
    d.dst = rhi::BlendFactor::InvSrcAlpha;
    return d;
  }
  if (b.b != BlendTerm::Zero) refuse("a pass blend equation that is not (Cs - Cd) or (Cs - 0)");
  d.dst = rhi::BlendFactor::One;
  switch (b.factor) {
    case BlendFactor::SourceAlpha: d.src = rhi::BlendFactor::SrcAlpha; break;
    case BlendFactor::DestinationAlpha: d.src = rhi::BlendFactor::DestAlpha; break;
    case BlendFactor::Fixed: d.src = rhi::BlendFactor::One; break;  // the shader multiplies the colour by the fixed value
  }
  return d;
}

// The pipeline of one side of a state. `stencilFromShader`: the pixel shader writes the stencil reference (`PlannedStep::stencilFromShader`; never for the ray-traced variant of the shader).
std::shared_ptr<rhi::Pipeline> makeStatePipeline(rhi::Device& device, const OutputState& state, StepSide side, bool rayTraced, bool stencilFromShader, bool lighting, bool lightHits, int objects) {
  bool writeColour = state.write.colour, writeAlpha = state.write.alpha, writeDepth = state.depth.write;
  if (side == StepSide::Failing) {
    switch (state.alphaTest.onFail) {
      case AlphaFail::Keep: break;  // not drawn (sidesOf)
      case AlphaFail::ColourOnly: writeDepth = false; break;
      case AlphaFail::DepthOnly: writeColour = writeAlpha = false; break;
      case AlphaFail::RgbOnly: writeAlpha = writeDepth = false; break;
    }
  }
  rhi::GraphicsDesc d = baseDesc(rayTraced, stencilFromShader, lighting, lightHits, objects);
  d.depthStencil.depthFunc = compareOf(state.depth.compare);
  d.depthStencil.depthWrite = writeDepth;
  d.blend[0] = blendOf(state.blend);
  d.blend[0].writeMask = static_cast<std::uint8_t>((writeColour ? 0x7 : 0) | (writeAlpha ? 0x8 : 0));
  d.blend[1] = writeColour ? rhi::BlendDesc{false, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x3} : kNoWrite;
  d.blend[2] = writeColour ? rhi::BlendDesc{false, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x1} : kNoWrite;
  if (lighting || objects != 0) {   // RT lighting L4: the light target (the shader's alpha says whether the pixel stores its light: 1 stores, 0 keeps what is there)
    d.colorFormats[3] = kSceneLightFormat;
    d.blend[3] = writeColour ? rhi::BlendDesc{true, rhi::BlendFactor::SrcAlpha, rhi::BlendFactor::InvSrcAlpha, rhi::BlendFactor::Zero, rhi::BlendFactor::One, rhi::BlendOp::Add, rhi::BlendOp::Add, 0xF} : kNoWrite;
  }
  // The mark: written (the shader's reference replaces the bit) by a draw that writes the alpha and does not test the bit; a draw that tests it compares with the reference the shader gives
  // (set: one, clear: zero) and, if it marks, inverts the bit it passed on when that was clear (and leaves it when it was set). Marking without the alpha written, or writing the alpha without
  // marking after a test of the bit (except the character's below-one alphas, `WriteState::alphaBelowOne`), is not drawn by this function (the shadows have pipelines of their own, `makeShadowSteps`).
  // (a failing pixel of a test that keeps only the colour writes no alpha, so it marks none: the part draws of the cinematic's character, whose mode marks what it writes, D875)
  if (state.write.markAlpha && !writeAlpha && state.markTest == MarkTest::Off && side != StepSide::Failing) refuse("a pass draw that marks the alpha without writing it");
  d.depthStencil.stencil = true;
  d.depthStencil.stencilReadMask = kMarkStencilBit;
  d.depthStencil.stencilWriteMask = 0;
  if (state.markTest == MarkTest::Off) {
    d.depthStencil.stencilFunc = rhi::Compare::Always;
    d.depthStencil.stencilPass = writeAlpha ? rhi::StencilOp::Replace : rhi::StencilOp::Keep;
    d.depthStencil.stencilWriteMask = writeAlpha ? kMarkStencilBit : 0;
  } else {
    d.depthStencil.stencilFunc = rhi::Compare::Equal;
    // A draw that passed where the bit was clear and writes an alpha it does not mark leaves the bit clear only if that alpha is below one (`WriteState::alphaBelowOne`, the cinematic character's prelude and
    // environment passes: the texture's alpha times the vertex's, 0x7B at most in the hair's prelude, cinematic.md 6.3); any other such draw is refused.
    if (writeAlpha && !state.write.markAlpha && !state.write.alphaBelowOne && state.markTest == MarkTest::PassWhereClear) refuse("a pass draw that tests for a clear alpha mark and writes an alpha it does not mark, whose alpha is not below one");
    if (writeAlpha && state.write.markAlpha && state.markTest == MarkTest::PassWhereClear) {
      d.depthStencil.stencilPass = rhi::StencilOp::Invert;
      d.depthStencil.stencilWriteMask = kMarkStencilBit;
    }
    if (writeAlpha && !state.write.markAlpha && state.markTest == MarkTest::PassWhereSet) {   // the cinematic's shadow: a pixel it darkens loses its mark, once (the alpha it writes is below one: the vertex's 0x50)
      d.depthStencil.stencilPass = rhi::StencilOp::Zero;
      d.depthStencil.stencilWriteMask = kMarkStencilBit;
    }
  }
  return device.graphicsPipeline(d);
}

// The shadows (docs/behaviour/car-draw-passes.md 4): the road is darkened where it is inside a prism. Two steps count the prisms' faces that pass the depth test (the nearer faces
// add one, the farther ones take one off: where the road is inside a prism only the nearer face passes, so a count of one is left); the third blends black over the pixels with a
// count and clears it, so that two prisms of one car over a pixel darken it once (each draw is one car's: two cars' shadows darken it once each, as the game's). No colour is written until the third. The tests compare the count with `kShadowStencilRef`, the steps' reference.
PassSteps makeShadowSteps(rhi::Device& device, std::vector<std::shared_ptr<rhi::Pipeline>>& owned) {
  rhi::GraphicsDesc count = baseDesc();
  count.depthStencil.depthWrite = false;
  count.depthStencil.stencil = true;
  count.depthStencil.stencilFunc = rhi::Compare::Always;
  count.depthStencil.stencilWriteMask = kShadowCountMask;
  count.blend[0] = count.blend[1] = count.blend[2] = kNoWrite;
  // The faces that wind outward in the car's frame (scene_cars.cpp) look counter-clockwise from outside in the game's row-matrix, y-down world, so they are the front faces when the winding that
  // faces the camera is the counter-clockwise one (observed: the executor test's road reads dark only with this, 2026-11-09).
  count.raster.frontCounterClockwise = true;
  rhi::GraphicsDesc front = count;   // the faces that face the camera
  front.raster.cull = rhi::CullMode::Back;
  front.depthStencil.stencilPass = rhi::StencilOp::IncrSat;
  rhi::GraphicsDesc back = count;    // the faces that face away: they take one off a count that is not zero (`DecrSat` of a zero under the set mark would be 0x7F)
  back.raster.cull = rhi::CullMode::Front;
  back.depthStencil.stencilFunc = rhi::Compare::NotEqual;
  back.depthStencil.stencilReadMask = kShadowCountMask;
  back.depthStencil.stencilPass = rhi::StencilOp::DecrSat;
  rhi::GraphicsDesc darken = baseDesc();
  darken.depthStencil.depthTest = false;   // the count is the test
  darken.depthStencil.depthWrite = false;
  darken.depthStencil.stencil = true;
  darken.depthStencil.stencilFunc = rhi::Compare::NotEqual;
  darken.depthStencil.stencilPass = rhi::StencilOp::Zero;
  darken.depthStencil.stencilReadMask = kShadowCountMask;
  darken.depthStencil.stencilWriteMask = kShadowCountMask;
  darken.blend[0] = kDarken;
  darken.blend[1] = kNoWrite;
  darken.blend[2] = kNoWrite;
  PassSteps steps;
  for (const rhi::GraphicsDesc* desc : {&front, &back, &darken}) {
    owned.push_back(device.graphicsPipeline(*desc));
    steps.step[steps.count++] = {owned.back().get(), PASS_VARIANT_ALL, kShadowStencilRef};
  }
  return steps;
}

// The halos and the glares (docs/behaviour/course-lamps.md): added to the picture (`Cs As + Cd` with the shader's colour already multiplied by its alpha, so the blend is one and one), written to the colour alone, drawn
// with no depth attached: they test the depth in the shader, which reads it as a texture, so the scene's pass can end before them and the depth be made readable.
PassSteps makeOverlaySteps(rhi::Device& device, std::vector<std::shared_ptr<rhi::Pipeline>>& owned) {
  rhi::GraphicsDesc d = baseDesc();
  d.depthFormat = rhi::Format::Unknown;
  d.depthStencil.depthTest = false;
  d.depthStencil.depthWrite = false;
  d.blend[0] = {true, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::One, rhi::BlendFactor::Zero, rhi::BlendOp::Add, rhi::BlendOp::Add, 0x7};
  d.blend[1] = kNoWrite;
  d.blend[2] = kNoWrite;
  owned.push_back(device.graphicsPipeline(d));
  PassSteps steps;
  steps.step[steps.count++] = {owned.back().get(), PASS_VARIANT_ALL, 0};
  return steps;
}

// The driver refused a pipeline whose pixel shader writes the stencil reference (thrown by `makeMaterialSteps`, caught by `makeScenePipelines`).
struct ShaderStencilRefRefused {};

// Each material's steps (`planSteps`), the pipelines shared by equal output states. `stencilFromShader`: a band pair is one step whose pixel shader writes the stencil reference (not for the ray-traced variant of the shader,
// which keeps the pair). Throws rhi::Error for a state the driver refuses, ShaderStencilRefRefused for one whose shader writes the reference.
std::vector<PassSteps> makeMaterialSteps(rhi::Device& device, std::span<const Material> materials, std::vector<std::shared_ptr<rhi::Pipeline>>& owned, bool rayTraced = false, bool stencilFromShader = false,
                                         std::span<const float> lightingFactors = {}, bool lightHits = false, int objects = 0) {
  struct Made {
    OutputState state;
    StepSide side;
    bool stencilFromShader;
    rhi::Pipeline* pipeline;
  };
  const bool lighting = !lightingFactors.empty();   // the RT-lighting variant: only the materials with a factor (the course's lit surfaces) get steps; the others stay the default's
  const bool fromShader = stencilFromShader && !rayTraced && !lighting && objects == 0;
  std::vector<Made> cache;
  std::vector<PassSteps> all;
  for (std::size_t materialIndex = 0; materialIndex < materials.size(); ++materialIndex) {
    const Material& material = materials[materialIndex];
    const OutputState& state = material.state.output;
    PassSteps steps;
    if (lighting && !(materialIndex < lightingFactors.size() && lightingFactors[materialIndex] > 0.0f)) {
      all.push_back(steps);
      continue;
    }
    const StepPlan plan = planSteps(state, fromShader);
    for (unsigned i = 0; i < plan.count; ++i) {
      const PlannedStep& planned = plan.step[i];
      rhi::Pipeline* pipeline = nullptr;
      for (const Made& m : cache) {
        if (m.side == planned.side && m.stencilFromShader == planned.stencilFromShader && m.state == state) pipeline = m.pipeline;
      }
      if (pipeline == nullptr) {
        try {
          owned.push_back(makeStatePipeline(device, state, planned.side, rayTraced, planned.stencilFromShader, lighting, lightHits, objects));
        } catch (const rhi::Error&) {
          if (planned.stencilFromShader) throw ShaderStencilRefRefused{};   // only a pipeline whose shader writes the reference says anything of the driver's support for that
          throw;
        }
        pipeline = owned.back().get();
        cache.push_back({state, planned.side, planned.stencilFromShader, pipeline});
      }
      steps.step[steps.count++] = {pipeline, planned.pixels, planned.stencilRef, state.blend.fixed, planned.stencilFromShader};
    }
    all.push_back(steps);
  }
  return all;
}

}  // namespace

const rhi::Layout& sceneLayout() { return kSceneLayout; }

void makeRtReflectionSteps(rhi::Device& device, std::span<const Material> materials, ScenePipelines& pipelines, bool lightHits) {
  pipelines.rtReflectionSteps = makeMaterialSteps(device, materials, pipelines.owned, /*rayTraced*/ true, /*stencilFromShader*/ false, {}, lightHits);
}

void makeRtObjectSteps(rhi::Device& device, std::span<const Material> materials, bool withReflections, ScenePipelines& pipelines) {
  if (pipelines.rtObjectSteps.empty()) pipelines.rtObjectSteps = makeMaterialSteps(device, materials, pipelines.owned, /*rayTraced*/ false, /*stencilFromShader*/ false, {}, false, 1);
  if (withReflections && pipelines.rtObjectReflectSteps.empty()) pipelines.rtObjectReflectSteps = makeMaterialSteps(device, materials, pipelines.owned, /*rayTraced*/ true, /*stencilFromShader*/ false, {}, true, 2);
}

void makeRtLightingSteps(rhi::Device& device, std::span<const Material> materials, std::span<const float> factors, ScenePipelines& pipelines) {
  pipelines.rtLightingSteps = makeMaterialSteps(device, materials, pipelines.owned, /*rayTraced*/ false, /*stencilFromShader*/ false, factors);
}

ScenePipelines makeScenePipelines(rhi::Device& device, std::span<const Material> materials) {
  ScenePipelines made;
  made.shadow = makeShadowSteps(device, made.owned);
  made.overlay = makeOverlaySteps(device, made.owned);
  const std::size_t base = made.owned.size();
  made.stencilFromShader = device.caps().shaderStencilRef;
  try {
    made.steps = makeMaterialSteps(device, materials, made.owned, /*rayTraced*/ false, made.stencilFromShader);
  } catch (const ShaderStencilRefRefused&) {
    // The driver says it lets a shader write the stencil reference and refuses the pipeline (the NVIDIA adapter's refusal, D261, is of this kind): the band pairs stay two steps, as on a device that says no.
    made.owned.resize(base);
    made.stencilFromShader = false;
    made.steps = makeMaterialSteps(device, materials, made.owned);
  }
  return made;
}

}  // namespace kamata::render
