#pragma once
// The renderer's pipelines (docs/behaviour/render-execute.md 2): one per pass, made when the executor is, from the baked scene shader. One layout serves
// them all: root constants only, everything else reached by index in the descriptor set.
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include "render/execute/car_split.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/material.h"
#include "render/frontend/scene_ids.h"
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

struct Scene;

// The steps of one item of a scene mesh (`ScenePipelines::itemSteps`): they are for the item drawn whole with the material they were made from, which a draw is checked against (an animated variant's draw has another).
struct ItemSteps {
  std::uint32_t indexCount = 0;
  MaterialId material{};
  bool anyShift = false;   // the item's bounds hold for any shift of its coordinates (`Draw::uvShift`): a window glass's redraw, bounded over its whole texture (`itemAlphaBounds`); a shifted draw of another item takes its material's steps
  PassSteps steps;
};
constexpr std::uint64_t itemKey(MeshId mesh, std::uint32_t firstIndex) { return std::uint64_t{static_cast<std::uint32_t>(mesh)} << 32 | firstIndex; }

// A car part's item drawn split by triangle (`ScenePipelines::carSplits`, `makeCarSplits`): its runs (car_split.h) and the one step its solid runs take. The material's steps are drawn in their order as always; in the step
// that takes the pixels of alpha one (`oneStep`), the runs are drawn in index order, the solid ones with `solid`; the other steps skip the solid runs, none of whose pixels they would keep. The same pixels in the same
// order as the item's own steps: a solid run's pixels are the ones that step would draw, and the blend it leaves off is `Cs x 1 + Cd x 0`.
struct CarSplit {
  std::uint32_t indexCount = 0;
  MaterialId material{};
  unsigned oneStep = 0;
  PassStep solid;
  std::vector<TriangleRun> runs;
};

// The pipelines: the steps of each material (by `MaterialId`), made from the material's output state (`Material::state`, pass_state.h): equal states share their pipelines; and the shadows' own:
// the steps every shadow draw takes (the volume's front faces, its back faces, the darkening), and the halos' and glares' one.
struct ScenePipelines {
  std::vector<PassSteps> steps;
  std::vector<PassSteps> worldSteps;   // the same steps with the pixel shader of the draws that are not a car's (`worldShading`)
  // The steps of the course's and the sky's items whose alpha bounds (`itemAlphaBounds`) give fewer or cheaper steps than their material's, by `itemKey` (`makeItemSteps`); an item that is not here is drawn with its
  // material's steps.
  std::unordered_map<std::uint64_t, ItemSteps> itemSteps;
  // On a device that splits car items (`rhi::Caps::splitCarItems`): the car bodies' items that have solid runs, by `itemKey` (`makeCarSplits`); an item that is not here is drawn with its material's steps. Empty elsewhere.
  std::unordered_map<std::uint64_t, CarSplit> carSplits;
  PassSteps shadow;
  PassSteps halo, glare;   // the halos' and the glares' one step each, with their own pixel shader: additive, no depth attached (the shader tests the depth it reads), the colour alone written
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

// Fills `pipelines.itemSteps` (and `owned`) for the items of `scene`'s course blocks and sky. What an item's bounds change (alpha_bounds.h, `planSteps`):
// an alpha test every pixel passes or fails, and a band every pixel is in, are one step with no discard; an item whose every pixel has an alpha of one is drawn without its source-over blend (`Cs x 1 + Cd x 0`), and one
// that leaves the picture's alpha alone writes its own 1.0 there. That is the alpha already there (the colour is cleared to an alpha of one and the sky and the course leave it) except over a pixel of a batch a window's redraw
// covers, which wrote its texel's alpha: such a pixel under a later solid item now ends at 1.0. No draw reads that: the redraw reads the stencil mark, which a solid item leaves as the game's draw does, and the blends by
// the picture's alpha (the smoke's layers, the wheels' environment, the cinematic's character) read it only where a draw of their own object wrote it just before (`kSmokeLayerBlend`, `carBlendOf`, cinematic.md 7.2);
// the picture's alpha is not shown. A new draw that reads the picture's alpha over the course's own pixels must take this away (the mask of `makeStatePipeline`'s `solid`). Such a draw is opaque to a tile-based GPU (no discard, no blend, every channel written), which then shades only what is not hidden by a later one.
// Throws rhi::Error for a state the driver refuses.
void makeItemSteps(rhi::Device& device, const Scene& scene, ScenePipelines& pipelines);

// Fills `pipelines.carSplits` (and `owned`) for the items of `scene`'s cars' body parts, on a device that splits car items (nothing on another): an item whose material takes its alpha from the vertices and the texture
// (not the draw's tint: `Material::paintColour`), whose blend is source over or off, which writes the picture's alpha, whose steps keep the pixels of alpha one in a single step (`carSolidStep`, car_split.h),
// and which has solid runs (`splitCarItem`). Call after the materials'
// steps are made (`makeScenePipelines`). Throws rhi::Error for a state the driver refuses.
void makeCarSplits(rhi::Device& device, const Scene& scene, ScenePipelines& pipelines);

// Throws rhi::Error for a state the driver refuses.
ScenePipelines makeScenePipelines(rhi::Device& device, std::span<const Material> materials);

}  // namespace kamata::render
