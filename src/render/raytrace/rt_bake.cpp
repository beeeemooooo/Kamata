#include "render/raytrace/rt_bake.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <vector>

#include "render/frontend/rt_lighting_values.h"
#include "render/frontend/rt_shadows.h"
#include "render/raytrace/rt_layout.h"

#include "g_rt_bake_bounce_cs.h"
#include "g_rt_bake_cs.h"

namespace kamata::render {

namespace {

constexpr int kRootWords = 56;
constexpr rhi::Layout kLayout = rhi::makeLayout("rt-bake", /*graphics*/ false, {rhi::constantsParam(0, kRootWords)});

struct RootWords {
  std::uint32_t ids[4];
  float sunAndExposure[4];
  float sunColourAndBias[4];
  float skyAndLength[4];
  float groundAndRange[4];
  float lampParams[4];
  float gridOriginAndCell[4];
  std::uint32_t gridDim[4];
  std::uint32_t samples[4];
  float bounceParams[4];
  float fillColour[4];
  float emitOriginAndCell[4];
  std::uint32_t emitDim[4];
  float emitParams[4];
};
static_assert(sizeof(RootWords) == kRootWords * 4);

// The bake's own descriptor set: the lamp grid's cells, its lamp indices and the lamps' data, and the stream the dispatch writes.
constexpr std::uint32_t kSlotCellStart = RT_BAKE_SLOT_CELL_START, kSlotLampOfCell = RT_BAKE_SLOT_LAMP_OF_CELL, kSlotLampData = RT_BAKE_SLOT_LAMP_DATA, kSlotOutput = RT_BAKE_SLOT_OUTPUT, kSlotFirst = RT_BAKE_SLOT_FIRST, kSlotAlbedo = RT_BAKE_SLOT_ALBEDO,
                              kSlotEmitCells = RT_BAKE_SLOT_EMIT_CELLS, kSlotEmitOfCell = RT_BAKE_SLOT_EMIT_OF_CELL, kSlotEmitData = RT_BAKE_SLOT_EMIT_DATA, kSetSize = RT_BAKE_SET_SIZE;

std::shared_ptr<rhi::Buffer> uploadOf(rhi::Device& device, const void* data, std::uint64_t bytes, std::uint32_t stride, const char* name, std::uint64_t& total) {
  rhi::BufferDesc d;
  d.bytes = std::max<std::uint64_t>(bytes, 16);   // (a buffer is never empty: a grid with no lamps still binds one)
  d.mem = rhi::Memory::Upload;
  d.stride = stride;
  d.name = name;
  total += d.bytes;
  return device.createBuffer(d, data, bytes);
}

// Every buffer the bake reads and writes; they outlive the dispatch.
struct BakeBuffers {
  std::shared_ptr<rhi::Buffer> cellStart, lampOfCell, lamps, emitCells, emitOfCell, emitData, albedo, stream, first;
  std::uint64_t streamBytes = 0;
};

// The lamps', emitters' and materials' uploads, then the stream the dispatch writes and the first pass's light.
BakeBuffers createBakeBuffers(rhi::Device& device, const RtLightingBake& input, std::uint32_t vertices, RtBakeStats& stats) {
  const RtLampGrid& grid = input.lamps;
  // The lamps' data: two float4 each (the position, the colour).
  std::vector<float> lampData(grid.lamps.size() * 8, 0.0f);
  for (std::size_t i = 0; i < grid.lamps.size(); ++i) {
    for (int k = 0; k < 3; ++k) {
      lampData[i * 8 + static_cast<std::size_t>(k)] = grid.lamps[i].position[k];
      lampData[i * 8 + 4 + static_cast<std::size_t>(k)] = grid.lamps[i].colour[k];
    }
  }
  BakeBuffers b;
  std::uint64_t inputBytes = 0;
  b.cellStart = uploadOf(device, grid.cellStart.data(), grid.cellStart.size() * 4, 4, "rt bake lamp cells", inputBytes);
  b.lampOfCell = uploadOf(device, grid.lampOfCell.data(), grid.lampOfCell.size() * 4, 4, "rt bake lamp indices", inputBytes);
  b.lamps = uploadOf(device, lampData.data(), lampData.size() * 4, 16, "rt bake lamps", inputBytes);
  const RtLampGrid& emit = input.emitters.grid;
  b.emitCells = uploadOf(device, emit.cellStart.data(), emit.cellStart.size() * 4, 4, "rt bake emitter cells", inputBytes);
  b.emitOfCell = uploadOf(device, emit.lampOfCell.data(), emit.lampOfCell.size() * 4, 4, "rt bake emitter indices", inputBytes);
  b.emitData = uploadOf(device, input.emitters.triangles.data(), input.emitters.triangles.size() * 4, 16, "rt bake emitters", inputBytes);
  rhi::BufferDesc outDesc;
  outDesc.bytes = std::uint64_t{std::max(vertices, 1u)} * kRtLightStreamStride;
  outDesc.mem = rhi::Memory::Gpu;
  outDesc.usage = rhi::UseShaderWrite | rhi::UseVertex;
  outDesc.stride = 0;   // raw: the shader stores words; the course pipeline reads two float3 a vertex
  outDesc.name = "rt course light";
  b.stream = device.createBuffer(outDesc);
  b.streamBytes = outDesc.bytes;
  stats.streamBytes = outDesc.bytes;
  rhi::BufferDesc firstDesc = outDesc;   // the first pass's light: read by the second (a hit's light), freed after the bake
  firstDesc.usage = rhi::UseShaderWrite;
  firstDesc.name = "rt course light, first pass";
  b.first = device.createBuffer(firstDesc);
  b.albedo = uploadOf(device, input.bounceAlbedo.data(), input.bounceAlbedo.size() * 4, 16, "rt bake material albedo", inputBytes);
  stats.inputBytes = inputBytes;
  return b;
}

std::shared_ptr<rhi::DescriptorSet> createBakeSet(rhi::Device& device, const BakeBuffers& b, const RtLightingBake& input, std::uint32_t vertices, rhi::Buffer& tunnel) {
  const RtLampGrid& grid = input.lamps;
  const RtLampGrid& emit = input.emitters.grid;
  const std::shared_ptr<rhi::DescriptorSet> set = device.createDescriptorSet(kSetSize, "rt bake");
  set->setBuffer(kSlotCellStart, b.cellStart.get(), static_cast<std::uint32_t>(std::max<std::size_t>(grid.cellStart.size(), 1)), 4);
  set->setBuffer(kSlotLampOfCell, b.lampOfCell.get(), static_cast<std::uint32_t>(std::max<std::size_t>(grid.lampOfCell.size(), 1)), 4);
  set->setBuffer(kSlotLampData, b.lamps.get(), static_cast<std::uint32_t>(std::max<std::size_t>(grid.lamps.size() * 2, 1)), 16);
  set->setBuffer(kSlotOutput, b.stream.get(), static_cast<std::uint32_t>(b.streamBytes / 4), 0, true);
  set->setBuffer(kSlotFirst, b.first.get(), static_cast<std::uint32_t>(b.streamBytes / 4), 0, true);
  set->setBuffer(kSlotAlbedo, b.albedo.get(), static_cast<std::uint32_t>(std::max<std::size_t>(input.bounceAlbedo.size() / 4, 1)), 16);
  set->setBuffer(kSlotEmitCells, b.emitCells.get(), static_cast<std::uint32_t>(std::max<std::size_t>(emit.cellStart.size(), 1)), 4);
  set->setBuffer(kSlotEmitOfCell, b.emitOfCell.get(), static_cast<std::uint32_t>(std::max<std::size_t>(emit.lampOfCell.size(), 1)), 4);
  set->setBuffer(RT_BAKE_SLOT_TUNNEL, &tunnel, std::max(vertices, 1u), 4);
  set->setBuffer(kSlotEmitData, b.emitData.get(), static_cast<std::uint32_t>(std::max<std::size_t>(input.emitters.triangles.size() / 4, 1)), 16);
  return set;
}

// The dispatch's root constants: the scene's and the bake set's descriptors, the sun, sky, lamp and emitter parameters.
RootWords makeRootWords(RayTraceScene& scene, rhi::DescriptorSet& set, const RtLightingBake& input, std::uint32_t vertices) {
  const RtLampGrid& grid = input.lamps;
  const RtLampGrid& emit = input.emitters.grid;
  RootWords words{};
  words.ids[0] = scene.set(0).baseIndex();
  words.ids[1] = set.baseIndex();
  words.ids[2] = vertices;
  words.ids[3] = input.sunOn ? 1u : 0u;
  words.sunAndExposure[0] = input.sun.x;
  words.sunAndExposure[1] = input.sun.y;
  words.sunAndExposure[2] = input.sun.z;
  words.sunAndExposure[3] = kRtBakeExposure;
  for (int k = 0; k < 3; ++k) {
    words.sunColourAndBias[k] = input.sunColour[k];
    words.skyAndLength[k] = input.skyColour[k];
    words.groundAndRange[k] = kRtGroundAmbient[k];
    words.gridOriginAndCell[k] = grid.origin[k];
    words.gridDim[k] = grid.dim[k];
  }
  words.sunColourAndBias[3] = kRtBakeRayBias;
  words.skyAndLength[3] = kRtBakeRayLength;
  words.groundAndRange[3] = kRtLampRange;
  words.lampParams[0] = kRtLampClearance;
  words.lampParams[1] = kRtLightMinFacing;
  words.lampParams[2] = kRtFallbackLight;
  words.lampParams[3] = kRtFallbackGameFactor;
  words.gridOriginAndCell[3] = grid.cell;
  words.gridDim[3] = static_cast<std::uint32_t>(grid.lamps.size());
  words.samples[0] = kRtBakeSkySamples;
  words.samples[1] = kRtBounceSamples;
  words.bounceParams[0] = kRtBounceStrength;
  words.bounceParams[1] = kRtHemisphereHorizonBias;
  for (int k = 0; k < 3; ++k) {
    words.emitOriginAndCell[k] = emit.origin[k];
    words.emitDim[k] = emit.dim[k];
    words.fillColour[k] = kRtVerticalFill[k];
  }
  words.fillColour[3] = kRtGameColourShare;
  words.emitOriginAndCell[3] = emit.cell;
  words.emitDim[3] = static_cast<std::uint32_t>(emit.lamps.size());
  words.emitParams[0] = kRtEmitterRange;
  words.emitParams[1] = kRtEmitterClearance;
  return words;
}

}  // namespace

std::shared_ptr<rhi::Buffer> bakeCourseLight(rhi::Device& device, RayTraceScene& scene, const RtLightingBake& input, std::uint32_t vertices, rhi::Buffer& tunnel, RtBakeStats& stats) {
  const auto begun = std::chrono::steady_clock::now();
  stats = {};
  stats.vertices = vertices;
  const BakeBuffers buffers = createBakeBuffers(device, input, vertices, stats);
  const std::shared_ptr<rhi::DescriptorSet> set = createBakeSet(device, buffers, input, vertices, tunnel);
  const rhi::ShaderRef cs{"rt-bake-cs", rhi::ShaderStage::Compute, g_rt_bake_cs, sizeof g_rt_bake_cs};
  const std::shared_ptr<rhi::Pipeline> pipeline = device.computePipeline(kLayout, cs);
  const rhi::ShaderRef bounceCs{"rt-bake-bounce-cs", rhi::ShaderStage::Compute, g_rt_bake_bounce_cs, sizeof g_rt_bake_bounce_cs};
  const std::shared_ptr<rhi::Pipeline> bouncePipeline = device.computePipeline(kLayout, bounceCs);
  const RootWords words = makeRootWords(scene, *set, input, vertices);
  rhi::Buffer* first = buffers.first.get();

  // The course alone as the structure's instances: the stream's order and padding are the usual (`RayTraceScene::record`).
  RayTracingFrame frame;
  frame.on = true;
  frame.instances.push_back({RtKind::Course, 0, 0, 0, core::identity()});
  const std::shared_ptr<rhi::TimestampSet> stamps = device.createTimestamps(2);
  rhi::CommandList* cl = device.begin();
  scene.record(*cl, frame, 0);
  cl->use(&scene.vertices(), rhi::UseVertex | rhi::UseNonPixelRead);
  cl->use(&scene.indices(), rhi::UseIndex | rhi::UseNonPixelRead);
  cl->use(buffers.stream.get(), rhi::UseShaderWrite);
  cl->use(first, rhi::UseShaderWrite);
  cl->beginScope("rt-bake");
  cl->timestamp(stamps.get(), 0);
  cl->bindLayout(kLayout);
  cl->setConstants(0, &words, kRootWords);
  cl->setPipeline(pipeline.get());
  cl->dispatch((vertices + 63) / 64, 1, 1);
  cl->storageBarrier(first);   // (the second pass reads every vertex's first-pass light)
  cl->setPipeline(bouncePipeline.get());
  cl->dispatch((vertices + 63) / 64, 1, 1);
  cl->timestamp(stamps.get(), 1);
  cl->endScope();
  cl->use(buffers.stream.get(), rhi::UseVertex);
  cl->resolveTimestamps(stamps.get(), 0, 2);
  const std::uint64_t fence = device.submit(cl);
  device.wait(fence);
  std::uint64_t t[2];
  device.readTimestamps(*stamps, 0, 2, t);
  stats.gpuMs = static_cast<double>(t[1] - t[0]) * 1000.0 / static_cast<double>(device.caps().timestampFrequency);
  stats.cpuMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begun).count();
  return buffers.stream;
}

}  // namespace kamata::render
