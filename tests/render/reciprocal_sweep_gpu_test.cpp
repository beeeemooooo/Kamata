// The skin shader's division on the GPU, over every float (docs/BASELINES.md, K8 character skinning on the GPU): `softReciprocal` (src/render/execute/shaders/character_skin_math.hlsli, integer arithmetic only) is
// baked here into a shader of its own with the skin pass's flags, run on each hardware adapter for all 2^32 bit patterns in chunks, and every result is compared in its bits with the CPU's `1.0f / w` (zeros,
// denormals, the normals, the largest, infinities and every NaN, whose quieted payload is the x86 divide's). Exit 77 when no adapter can run the renderer.
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "g_reciprocal_sweep_cs.h"
#include "rhi/error.h"
#include "rhi/gpu.h"

namespace rhi = kamata::rhi;

namespace {

constexpr rhi::Layout kLayout = rhi::makeLayout("reciprocal-sweep", /*graphics*/ false, {rhi::constantsParam(0, 2)});   // the heap base of the set, the chunk's first bit pattern
constexpr std::uint32_t kChunk = 1u << 22;                                                                              // bit patterns a dispatch (16 MiB of results)

// One adapter: every bit pattern. Returns the number of results that differ (the first few are printed).
std::uint64_t sweep(rhi::Device& device) {
  const auto pipeline = device.computePipeline(kLayout, rhi::ShaderRef{"reciprocal-sweep", rhi::ShaderStage::Compute, g_reciprocal_sweep_cs, sizeof g_reciprocal_sweep_cs});
  rhi::BufferDesc result;
  result.bytes = std::uint64_t{kChunk} * 4;
  result.usage = rhi::UseShaderWrite | rhi::UseCopySrc;
  result.initial = rhi::UseShaderWrite;
  result.name = "reciprocal sweep results";
  const std::shared_ptr<rhi::Buffer> gpu = device.createBuffer(result);
  rhi::BufferDesc back;
  back.bytes = result.bytes;
  back.mem = rhi::Memory::Readback;
  back.name = "reciprocal sweep readback";
  const std::shared_ptr<rhi::Buffer> readback = device.createBuffer(back);
  const std::shared_ptr<rhi::DescriptorSet> set = device.createDescriptorSet(1, "reciprocal sweep");
  set->setBuffer(0, gpu.get(), kChunk, 0, true);
  std::uint64_t differing = 0;
  for (std::uint64_t first = 0; first < (std::uint64_t{1} << 32); first += kChunk) {
    rhi::CommandList* cl = device.begin();
    const std::uint32_t constants[2] = {set->baseIndex(), static_cast<std::uint32_t>(first)};
    cl->use(gpu.get(), rhi::UseShaderWrite);
    cl->bindLayout(kLayout);
    cl->setConstants(0, constants, 2);
    cl->setPipeline(pipeline.get());
    cl->dispatch(kChunk / 256, 1, 1);
    cl->use(gpu.get(), rhi::UseCopySrc);
    cl->copyBuffer(readback.get(), 0, gpu.get(), 0, result.bytes);
    device.submit(cl);
    device.flush();
    const std::uint32_t* got = reinterpret_cast<const std::uint32_t*>(readback->mapped());
    for (std::uint32_t i = 0; i < kChunk; ++i) {
      const volatile float w = std::bit_cast<float>(static_cast<std::uint32_t>(first) + i);   // (volatile: the CPU divides, it does not fold or approximate)
      const float expected = 1.0f / w;
      if (std::bit_cast<std::uint32_t>(expected) != got[i]) {
        if (++differing <= 8) std::printf("  w %08x: cpu %08x, gpu %08x\n", static_cast<std::uint32_t>(first) + i, std::bit_cast<std::uint32_t>(expected), got[i]);
      }
    }
  }
  return differing;
}

}  // namespace

int main() {
  const std::vector<std::string> adapters = rhi::Device::adapters();
  int failures = 0;
  bool ran = false;
  for (std::size_t a = 0; a < adapters.size(); ++a) {
    std::unique_ptr<rhi::Device> device;
    try {
      rhi::DeviceOptions options;
      options.adapter = std::to_string(a);
      options.debug = true;
      device = rhi::Device::create(rhi::builtBackend(), options);
    } catch (const rhi::Error& e) {
      std::printf("adapter %zu (%s): %s\n", a, adapters[a].c_str(), e.what());
      continue;
    }
    ran = true;
    std::printf("adapter %zu: %s\n", a, device->adapterName().c_str());
    try {
      const std::uint64_t differing = sweep(*device);
      std::printf("  all 2^32 reciprocals: %llu differ from the CPU's\n", static_cast<unsigned long long>(differing));
      if (differing != 0) ++failures;
      for (const rhi::DebugMessage& m : device->takeDebugMessages()) {
        if (m.error) ++failures;
      }
    } catch (const rhi::Error& e) {
      std::printf("  FAIL: %s\n", e.what());
      ++failures;
    }
  }
  if (!ran) {
    std::printf("no adapter could run the renderer\n");
    return 77;
  }
  if (failures == 0) std::printf("render_reciprocal_sweep_gpu: all checks passed\n");
  return failures == 0 ? 0 : 1;
}
