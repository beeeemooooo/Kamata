// The real-machine cases (K10 H1) on a real device, no disc and no window: (1) the video memory refused (the RHI's test hook) in a race's load is a reported failure that the loading wait reads (`Outcome::outOfMemory`),
// with the swap still usable afterwards and no hang (a time limit on the wait, and the ctest's own); (2) the system memory running out in the loader (`std::bad_alloc`) says the same; (3) a refused allocation says
// what and how much; (4) a removed device (ID3D12Device5::RemoveDevice) fails the next call as a lost device, the RHI keeps the report of the loss (DRED), and the host's description of it offers the restart. The
// loading wait's side (back to the menus, the sink told once, the run not failed) is in host_loading_flow. Skipped (77) without an adapter.
#include <chrono>
#include <cstdio>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>

#include "check.h"
#include "core/clock.h"
#include "core/memory_failure.h"
#include "host/live/device_support.h"
#include "host/live/failure_report.h"
#include "host/race_command.h"
#include "host/live/recorder_scene_gpu.h"
#include "host/loading_constants.h"
#include "host/menu_car_set.h"
#include "host/race_swap.h"
#include "render/post/anti_aliasing.h"
#include "rhi/error.h"
#include "rhi/gpu.h"
#include "rhi/test_hooks.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr std::uint32_t kSize = 64;

core::Outcome<std::unique_ptr<host::PreparedRace>> emptyRace() {
  using Result = core::Outcome<std::unique_ptr<host::PreparedRace>>;
  render::Settings settings;
  settings.renderWidth = settings.renderHeight = kSize;
  auto made = host::makeEmptyMenuFrames(settings);
  if (!made.ok()) return Result::failure(made.error);
  auto race = std::make_unique<host::PreparedRace>();
  race->frames = std::move(made.value);
  return Result::success(std::move(race));
}

// One load through the swap as the loading wait drives it (a run played by hand: `poll` holds until the load is ready), with a limit: a load that never comes back is a failure of the test, not a hang.
core::Outcome<std::unique_ptr<host::PreparedRace>> swapIn(host::RaceSwap& swap, host::RaceSwap::Loader loader) {
  swap.launch(std::move(loader));
  const auto start = std::chrono::steady_clock::now();
  while (!swap.poll(host::kPlayerWaitTicks)) {
    if (std::chrono::steady_clock::now() - start > std::chrono::seconds(30)) {
      CHECK(false);   // the wait never ended
      swap.abandon();
      return core::Outcome<std::unique_ptr<host::PreparedRace>>::failure("the load did not end in 30 s");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return swap.finish(kSize, kSize);
}

void theMemoryRunningOutInARaceLoad(rhi::Device& device) {
  const core::CounterClock clock;
  auto frames = host::makeEmptyMenuFrames([] {
    render::Settings settings;
    settings.renderWidth = settings.renderHeight = kSize;
    return settings;
  }());
  CHECK(frames.ok());
  if (!frames.ok()) return;
  render::FrameRecorder recorder(device, frames.value->scene(), frames.value->hudArt().sheets, kSize, kSize, clock, render::AntiAliasing::Taa);
  host::live::RecorderSceneGpu gpu(device, recorder, &frames.value->hudArt(), nullptr);   // (no texture compression)
  host::RaceSwap swap(gpu, /*holdLateLoad=*/true);

  // 1. The video memory is refused at the first allocation of the load's scene: the load fails, saying so in the words the loading wait reads.
  rhi::failAllocationsForTest(0);
  const auto refused = swapIn(swap, [] { return emptyRace(); });
  rhi::failAllocationsForTest(-1);
  CHECK(!refused.ok());
  if (!refused.ok()) {
    std::printf("  load refused: %s\n", refused.error.c_str());
    CHECK(refused.outOfMemory());
    CHECK(refused.error.find("allocating") != std::string::npos && refused.error.find("MiB") != std::string::npos);   // what, and how much
  }

  // 2. The game goes on: the same swap loads the next race when the memory is there (the hook fires once).
  const auto next = swapIn(swap, [] { return emptyRace(); });
  CHECK(next.ok() && next.value != nullptr);
  if (!next.ok()) std::printf("  the load after the refusal failed: %s\n", next.error.c_str());

  // 3. The system's memory running out in the loader is the same failure, with the load's cause.
  const auto bad = swapIn(swap, []() -> core::Outcome<std::unique_ptr<host::PreparedRace>> { throw std::bad_alloc(); });
  CHECK(!bad.ok() && bad.outOfMemory());

  // 4. A failure that is not the memory is not marked as one (it keeps ending the run).
  const auto other = swapIn(swap, []() -> core::Outcome<std::unique_ptr<host::PreparedRace>> { throw std::runtime_error("the disc is gone"); });
  CHECK(!other.ok() && !other.outOfMemory());
  device.flush();
}

void aRefusedAllocationSaysWhatAndHowMuch(rhi::Device& device) {
  rhi::failAllocationsForTest(1);   // the second allocation from now
  rhi::BufferDesc ok;
  ok.bytes = 4096;
  ok.name = "first";
  CHECK(device.createBuffer(ok) != nullptr);
  rhi::BufferDesc big;
  big.bytes = 3u << 20;
  big.name = "the test's buffer";
  try {
    device.createBuffer(big);
    CHECK(false);
  } catch (const rhi::Error& e) {
    CHECK(e.outOfMemory() && !e.deviceLost && e.code == rhi::kOutOfMemory && e.bytes == big.bytes);
    const std::string text = e.what();
    CHECK(text.find("out of memory allocating the test's buffer (3.0 MiB)") != std::string::npos);
    const host::live::FailureReport report = host::live::describeFailure(e);
    CHECK(report.kind == host::live::FailureKind::OutOfMemory);
    CHECK(host::live::describeFailure(std::bad_alloc()).kind == host::live::FailureKind::OutOfMemory);
    CHECK(host::live::describeFailure(core::OutOfMemoryError("no room")).kind == host::live::FailureKind::OutOfMemory);
    CHECK(host::live::describeFailure(std::runtime_error("other")).kind == host::live::FailureKind::Other);
    const auto dialog = host::live::failureDialog(report, "C:\\kamata.log", "1 MiB of memory is free.");
    CHECK(dialog && !dialog->offersRestart && dialog->body.find("ran out of memory") != std::string::npos && dialog->body.find("kamata.log") != std::string::npos);
  }
  CHECK(device.createBuffer(big) != nullptr);   // once: the next allocation is made
  rhi::failAllocationsForTest(-1);
}

// `--debug-report` (DeviceOptions::debugCollect): an invalid call the layer finds is kept and listed, not thrown at the submit (it would end the run), so that one run lists every message (scripts/debug_layer_flow.ps1).
void aCollectingDebugLayerListsItsErrors() {
  rhi::DeviceOptions options;
  options.debug = true;
  options.debugCollect = true;
  std::unique_ptr<rhi::Device> device = rhi::Device::create(rhi::builtBackend(), options);
  if (!device->debugLayerActive()) {
    std::printf("  no debug layer on this machine: the collect case is skipped\n");
    return;
  }
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = desc.h = 16;
  desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
  desc.name = "collect target";
  const std::shared_ptr<rhi::Texture> target = device->createTexture(desc);
  rhi::CommandList* list = device->begin();
  const float clear[4] = {0, 0, 0, 1};
  list->clearColor(target.get(), clear);   // no use(): the layer finds a state error when the list runs
  try {
    device->wait(device->submit(list));
  } catch (const rhi::Error& e) {
    std::printf("  the collecting layer threw: %s\n", e.what());
    CHECK(false);
  }
  bool listed = false;
  for (const rhi::DebugMessage& message : device->takeDebugMessages()) listed = listed || (message.error && message.text.find("ClearRenderTargetView") != std::string::npos);
  CHECK(listed);
  device->flush();
}

void aRemovedDeviceIsALostDevice() {
  rhi::DeviceOptions options;   // no debug layer: it has its own words for a removed device
  std::unique_ptr<rhi::Device> device = rhi::Device::create(rhi::builtBackend(), options);
  rhi::BufferDesc survivorDesc;
  survivorDesc.bytes = 4096;
  std::shared_ptr<rhi::Buffer> survivor = device->createBuffer(survivorDesc);   // (made before the loss: retired after it)
  rhi::removeDeviceForTest(*device);
  bool lost = false;
  try {
    rhi::BufferDesc desc;
    desc.bytes = 4096;
    device->createBuffer(desc);
  } catch (const rhi::Error& e) {
    lost = e.deviceLost;
    CHECK(e.lossReport && e.lossReport->find("the device was lost") != std::string::npos);   // the report travels on the Error
    const host::live::FailureReport report = host::live::describeFailure(e);
    CHECK(report.kind == host::live::FailureKind::DeviceLost);
    CHECK(report.deviceReport.find("the device was lost") != std::string::npos);
    std::printf("  device lost: %s\n%s", e.what(), report.deviceReport.c_str());
    const auto dialog = host::live::failureDialog(report, "C:\\kamata.log", {});
    CHECK(dialog && dialog->offersRestart && dialog->body.find("Start Kamata again?") != std::string::npos && dialog->title.find("graphics device was lost") != std::string::npos);
  }
  CHECK(lost);
  {   // the same loss as the loads above the RHI's boundary carry it (`RecorderSceneGpu` turns the Error into this)
    const host::live::FailureReport carried = host::live::describeFailure(core::DeviceLostError("lost", "the device was lost: removed"));
    CHECK(carried.kind == host::live::FailureKind::DeviceLost && carried.deviceReport == "the device was lost: removed");
  }
  bool waitThrew = false;
  try {   // a wait on the lost device returns (a removed device completes every fence) and says it was lost
    device->wait(device->mark() + 1);
  } catch (const rhi::Error& e) {
    waitThrew = true;
    CHECK(e.deviceLost);
  }
  CHECK(waitThrew);
  bool doneThrew = false;
  try {   // a fence the device had already completed does not hide the loss either (the early return of the wait comes after the check)
    device->wait(0);
  } catch (const rhi::Error& e) {
    doneThrew = true;
    CHECK(e.deviceLost);
  }
  CHECK(doneThrew);
  device->flushForTeardown();   // a destructor's wait on the lost device throws nothing
  CHECK(device->markForTeardown() != UINT64_MAX);   // a lost device still signals (its fences read as done); a failed signal on a live one would keep the object to the end
  device->retireForTeardown(std::move(survivor));   // and retiring at it throws nothing either
}

int throwsDeviceLost(const host::RaceOptions&) { throw core::DeviceLostError("the wait for the GPU failed", "the device was lost: removed"); }
int throwsLostRhiError(const host::RaceOptions&) { rhi::fail(static_cast<long>(0x887A0005), "a call", "test", 1, /*deviceLost=*/true); }
int throwsSomethingElse(const host::RaceOptions&) { throw std::runtime_error("a defect"); }

// `guarded` ends a run with the error code and leaves the classified failure in the slot it is given: the device lost either as the RHI's own error or as the loads' (`core::DeviceLostError`), anything else not as one.
void aRunEndsAsALostDeviceWhicheverWayItIsThrown() {
  const host::RaceOptions options;
  host::live::FailureSlot slot;
  CHECK(host::live::guarded(throwsDeviceLost, options, slot) == host::kRaceExitError);
  CHECK(slot.report && slot.report->kind == host::live::FailureKind::DeviceLost && slot.report->deviceReport == "the device was lost: removed");
  host::live::FailureSlot second;
  CHECK(host::live::guarded(throwsLostRhiError, options, second) == host::kRaceExitError && second.report && second.report->kind == host::live::FailureKind::DeviceLost);
  host::live::FailureSlot third;
  CHECK(host::live::guarded(throwsSomethingElse, options, third) == host::kRaceExitError && third.report && third.report->kind == host::live::FailureKind::Other);
}

// A race loaded on a device that is removed: the load is no failure text for the loading wait (RaceSwap) but the end of the run, the RHI's error turned into `core::DeviceLostError` at the boundary (`RecorderSceneGpu`).
void aRaceLoadOnALostDeviceEndsTheRun() {
  std::unique_ptr<rhi::Device> device = rhi::Device::create(rhi::builtBackend(), rhi::DeviceOptions{});
  const core::CounterClock clock;
  render::Settings settings;
  settings.renderWidth = settings.renderHeight = kSize;
  auto frames = host::makeEmptyMenuFrames(settings);
  CHECK(frames.ok());
  if (!frames.ok()) return;
  render::FrameRecorder recorder(*device, frames.value->scene(), frames.value->hudArt().sheets, kSize, kSize, clock, render::AntiAliasing::Taa);
  host::live::RecorderSceneGpu gpu(*device, recorder, &frames.value->hudArt(), nullptr);   // (no texture compression)
  host::RaceSwap swap(gpu, /*holdLateLoad=*/true);
  rhi::removeDeviceForTest(*device);
  bool ended = false;
  try {
    swapIn(swap, [] { return emptyRace(); });
  } catch (const core::DeviceLostError& e) {   // thrown on the loader's thread, carried in the load's future, thrown again by `poll`
    ended = true;
    CHECK(std::string(e.what()).find("lost") != std::string::npos || !e.lossReport.empty());
  }
  CHECK(ended);
  bool loaderEnded = false;
  try {   // a loader that says the device is lost itself
    swapIn(swap, []() -> core::Outcome<std::unique_ptr<host::PreparedRace>> { throw core::DeviceLostError("lost", "report"); });
  } catch (const core::DeviceLostError&) {
    loaderEnded = true;
  }
  CHECK(loaderEnded);
  swap.abandon();
  device->flushForTeardown();
}

}  // namespace

int main() {
  rhi::DeviceOptions options;
  options.debug = true;
  std::unique_ptr<rhi::Device> device;
  try {
    device = rhi::Device::create(rhi::builtBackend(), options);
  } catch (const rhi::Error& e) {
    std::printf("no device: %s\n", e.what());
    return e.code == rhi::kUnsupportedAdapter ? 77 : 1;
  }
  try {
    theMemoryRunningOutInARaceLoad(*device);
    aRefusedAllocationSaysWhatAndHowMuch(*device);
    aCollectingDebugLayerListsItsErrors();
    device->flush();
  } catch (const rhi::Error& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
  }
  const std::string adapter = device->adapterName();
  device.reset();
  try {
    aRemovedDeviceIsALostDevice();
    aRaceLoadOnALostDeviceEndsTheRun();
    aRunEndsAsALostDeviceWhicheverWayItIsThrown();
  } catch (const rhi::Error& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
  }
  std::printf("host_real_machine: %s on %s\n", g_failures == 0 ? "passed" : "FAILED", adapter.c_str());
  return g_failures == 0 ? 0 : 1;
}
