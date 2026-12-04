#pragma once
// The renderer's pipelines (docs/behaviour/render-execute.md 2): one per pass, made when the executor is, from the baked scene shader. One layout serves
// them all: root constants only, everything else reached by index in the descriptor set.
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "render/frontend/command_stream.h"
#include "render/frontend/material.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::render {

// The stencil bits the shadows own: a count of the shadow volumes' faces that pass the depth test (front faces add one, back faces take one off, so what is left is the number of volumes the
// road is inside of, which the darken pass tests and clears so that a pixel in two prisms of one car darkens once (two cars' shadows darken it once each, as the game's)). The counting ops act on the whole stencil value, which is why the mark is the top bit:
// the count's writes are masked to the bits below it, and a count never reaches them (the back faces only take one off a count that is not zero; the front faces would wrap a clear mark at 128 faces over one pixel, which a car's footprint cannot make).
inline constexpr std::uint8_t kShadowCountMask = 0x7F;
// The reference of the shadow passes' stencil tests: the back faces take one off a count that is not zero (`DecrSat` acts on the whole value, so a zero count under the set mark would
// wrap to the mask's top), and the darken pass draws where the count is not zero.
inline constexpr std::uint8_t kShadowStencilRef = 0;
static_assert((kMarkStencilBit & kShadowCountMask) == 0, "the car passes' mark and the shadows' count own different stencil bits");

// The layout of every scene pipeline.
const rhi::Layout& sceneLayout();

// One draw of a surface: the pipeline, the pixels it takes (`PASS_VARIANT_*`, execute_layout.h) and its stencil reference. A material's state names up to four: the pixels that pass its alpha test
// (twice where the stencil mark depends on the pixel: the pixels of alpha one or more, then the others) and the ones that fail it where the failure still writes something.
struct PassStep {
  rhi::Pipeline* pipeline = nullptr;
  std::uint32_t variant = 0;
  std::uint8_t stencilRef = 0;
  std::uint8_t blendConstant = 0;   // the blend's constant over 128, for a pipeline whose blend reads it (`BlendFactor::Fixed` of `(Cs - Cd) * factor + Cd`)
  bool stencilFromShader = false;   // the pixel shader writes the stencil reference: `stencilRef` is not set (K10 draw steps)
};
struct PassSteps {
  std::array<PassStep, 4> step;  // the most a state names: the passing and the failing pixels, each split by band
  unsigned count = 0;
};

// The pipelines: the steps of each material (by `MaterialId`), made from the material's output state (`Material::state`, pass_state.h): equal states share their pipelines; and the shadows' own:
// the steps every shadow draw takes (the volume's front faces, its back faces, the darkening), and the halos' and glares' one.
struct ScenePipelines {
  std::vector<PassSteps> steps;
  PassSteps shadow;
  PassSteps overlay;   // the halos' and the glares' one step: additive, no depth attached (the shader tests the depth it reads), the colour alone written
  std::vector<std::shared_ptr<rhi::Pipeline>> owned;   // the pipelines the steps point into
  // The ray-traced reflection variant (K9 RT3): the steps of each material made with the scene shader compiled for it, used for a car's environment pass when reflections are on. Empty unless
  // `makeRtReflectionSteps` was called (only when ray-traced reflections are on).
  std::vector<PassSteps> rtReflectionSteps;
  // The RT-lighting variant (L2a): the steps of the course's lit surfaces made with the scene shader compiled for the baked light (a second vertex buffer); an entry with no step is a material the variant does not draw (it
  // keeps `steps`'). Empty unless `makeRtLightingSteps` was called (only with RT lighting on).
  std::vector<PassSteps> rtLightingSteps;
  // RT lighting L3: the steps of every material made with the objects' light variant (the car-shaded passes: props, scenery objects, car bodies, glass and the environment passes), and the one for the environment passes
  // when ray-traced reflections are on (the reflection variant with the objects' light). Empty unless `makeRtObjectSteps` was called.
  std::vector<PassSteps> rtObjectSteps, rtObjectReflectSteps;
  // The band pairs of the pass states are one step each, the pixel shader writing the stencil reference (K10 draw steps): the device says it may and its driver made the pipelines. False: they are two steps (a device
  // that says no, or one that says yes and refused the pipeline: `makeScenePipelines` falls back).
  bool stencilFromShader = false;
};

// Fills `pipelines.rtReflectionSteps` (and `owned`) for `materials`. Throws rhi::Error for a state the driver refuses.
// `lightHits` (RT lighting, L2b): the pixel shader whose hits on the course read the baked light (the course's baked light and factors are in the ray-tracing set).
void makeRtReflectionSteps(rhi::Device& device, std::span<const Material> materials, ScenePipelines& pipelines, bool lightHits = false);

// Fills `pipelines.rtLightingSteps` (and `owned`): the steps of the materials whose `factors` entry (by MaterialId) is above 0. Throws rhi::Error for a state the driver refuses.
void makeRtLightingSteps(rhi::Device& device, std::span<const Material> materials, std::span<const float> factors, ScenePipelines& pipelines);

// Fills `pipelines.rtObjectSteps` (and, with `withReflections`, `rtObjectReflectSteps`), each only if it is empty. Throws rhi::Error for a state the driver refuses.
void makeRtObjectSteps(rhi::Device& device, std::span<const Material> materials, bool withReflections, ScenePipelines& pipelines);

// Throws rhi::Error for a state the driver refuses.
ScenePipelines makeScenePipelines(rhi::Device& device, std::span<const Material> materials);

}  // namespace kamata::render
