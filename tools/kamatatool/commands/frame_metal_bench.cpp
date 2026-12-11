#include "commands/frame_metal_bench.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

#include "command.h"
#include "frame_submit.h"
#include "rhi/metal/metal_test_hooks.h"

namespace kamata::tool {
namespace {

double medianOf(std::vector<double> v) {
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}

double minOf(const std::vector<double>& v) { return v.empty() ? 0.0 : *std::min_element(v.begin(), v.end()); }

}  // namespace

void metalBenchStart(rhi::Device& gpu) { rhi::metal::keepLastCommandBufferForTest(gpu); }

int metalBench(rhi::Device& gpu, render::Executor& executor, const render::CommandStream& stream, const render::SceneTargets& targets, std::uint32_t iterations) {
  std::printf("first frame: GPU %.3f ms (the command buffer's own times; the pipelines were made before it)\n", rhi::metal::lastGpuMsForTest(gpu));
  std::vector<double> record, gpuMs, wall;
  std::uint64_t encoders = 0;
  for (std::uint32_t i = 0; i < iterations; ++i) {
    const std::uint64_t before = rhi::metal::encodersOpenedForTest(gpu);
    rhi::CommandList* cl = gpu.begin();
    const auto t0 = std::chrono::steady_clock::now();
    const core::Status status = executor.record(*cl, stream, targets, 0);
    const auto t1 = std::chrono::steady_clock::now();
    if (!status.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", status.error.c_str());
      return kExitError;
    }
    const std::uint64_t fence = gpu.submit(cl);
    gpu.wait(fence);
    const auto t2 = std::chrono::steady_clock::now();
    encoders = rhi::metal::encodersOpenedForTest(gpu) - before;
    record.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    wall.push_back(std::chrono::duration<double, std::milli>(t2 - t1).count());
    gpuMs.push_back(rhi::metal::lastGpuMsForTest(gpu));
  }
  std::printf("%u frames: GPU median %.3f ms (min %.3f), record CPU median %.3f ms, submit to wait median %.3f ms; %llu passes (command encoders) a frame; %u live descriptor heap entries\n", iterations,
              medianOf(gpuMs), minOf(gpuMs), medianOf(record), medianOf(wall), static_cast<unsigned long long>(encoders), rhi::metal::heapEntriesInUseForTest(gpu));
  return 0;
}

}  // namespace kamata::tool
