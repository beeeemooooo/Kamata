#include "host/race_swap.h"

#include <array>
#include <cstdio>
#include <exception>
#include <new>
#include <string>

#include "core/memory_failure.h"
#include "host/ray_tracing_load.h"
#include "host/view_adapter.h"
#include "sim/race_mode_rules.h"

namespace kamata::host {

namespace {

// Called in a catch block: a lost graphics device is not a failure of the load (a text for the loading wait to show) but the end of the run, so it goes on up as the `core::DeviceLostError` the RHI's boundary made
// of it, to `guarded`, which tells the player the device was lost (`describeFailure`). On the loader's thread it travels in the load's future and is thrown again by `take`.
void rethrowDeviceLoss(const std::exception& e) {
  if (dynamic_cast<const core::DeviceLostError*>(&e) != nullptr) throw;
}

// What a load's exception says. The system memory running out (the loader's `std::bad_alloc`) is a failure of kind `OutOfMemory`, which the loading wait reads; a refused video-memory allocation arrives as a
// `core::OutOfMemoryError` (`live::RecorderSceneGpu`, the RHI's boundary).
template <class T>
core::Outcome<T> failureOf(const std::exception& e) {
  if (dynamic_cast<const std::bad_alloc*>(&e) != nullptr) return core::Outcome<T>::failure("out of memory: the system memory ran out while the race was loaded", core::ErrorKind::OutOfMemory);
  if (dynamic_cast<const core::OutOfMemoryError*>(&e) != nullptr) return core::Outcome<T>::failure(e.what(), core::ErrorKind::OutOfMemory);
  return core::Outcome<T>::failure(e.what());
}

}  // namespace

void RaceSwap::dropLoaded() {
  if (!loaded_) return;
  load_.freeLater(std::move(*loaded_));   // (a race and its staged scene: not freed on the drawing thread)
  loaded_.reset();
}

void RaceSwap::abandon() {
  load_.abandon();
  dropLoaded();
  asked_ = false;
  polls_ = 0;
  copiesSubmitted_ = false;
}

void RaceSwap::launch(Loader loader) {
  dropLoaded();
  asked_ = true;
  polls_ = 0;
  copiesSubmitted_ = false;
  load_.launch([loader = std::move(loader), &gpu = gpu_, refuse = refuseRayDowngrade_](const std::atomic<bool>& dropped) -> core::Outcome<Loaded> {
    using Result = core::Outcome<Loaded>;
    try {
      auto made = loader();
      if (!made.ok()) return Result::failure(made.error, made.kind);
      if (dropped.load()) return Result::failure("dropped");   // dropped while it ran: no scene is staged, and the race is freed here
      Loaded loaded;
      loaded.race = std::move(made.value);
      // the race's one ray-tracing decision (K9): here, before either half is made, by the helper every path uses; the frames carry the record and the scene's GPU side builds the structures by it
      if (const auto decided = decideSceneLoadFor(*loaded.race->frames, gpu.rayQuery(), refuse, gpu.textureCompression()); !decided.ok()) return Result::failure(decided.error, decided.kind);
      loaded.gpu = gpu.prepare(*loaded.race->frames);   // (its copies read the race's texels slice by slice: released at the swap)
      if (dropped.load()) return Result::failure("dropped");   // (the staged scene submitted nothing: it goes to the retire queue, the race is freed here)
      return Result::success(std::move(loaded));
    } catch (const std::exception& e) {
      rethrowDeviceLoss(e);
      return failureOf<Loaded>(e);
    }
  });
}

void RaceSwap::keepInPlace() {
  load_.abandon();
  dropLoaded();
  asked_ = true;
}

bool RaceSwap::poll(std::uint32_t waitTicks) {
  if (!asked_ || (!load_.pending() && !loaded_)) return true;   // the race in place is the one wanted
  ++polls_;   // the wait's ticks so far (since the load was asked for)
  if (!loaded_) {
    if (!load_.ready()) return !holdLateLoad_;   // `finish` joins a load that is not done, when the wait does not hold
    loaded_ = load_.take();
  }
  if (!loaded_->ok()) return true;   // `finish` says why
  const std::uint32_t slices = waitTicks > kSliceMargin ? waitTicks - kSliceMargin : 1;
  try {
    // The next slice of the copies: the scene's bytes over the wait's ticks; once the wait's sliced ticks are past (a late load) as fast as the copy ring takes them; and once the wait's animation is over in a run
    // that holds its black tick (the picture is held: nothing moves on the screen), a couple of the ring's rounds a tick, waiting for its room on this thread (`SceneGpu::upload` with 0 slices; a race's copies in
    // some 5 ticks on the owner's PC, against the 75 to 100 ms of all at once), so that the race starts about as soon after its load as before and the ticks, and the sound, go on.
    const bool held = holdLateLoad_ && polls_ > waitTicks;
    copiesSubmitted_ = gpu_.upload(*loaded_->value.gpu, held ? 0 : polls_ <= slices ? slices : 1);
  } catch (const std::exception& e) {
    dropLoaded();
    rethrowDeviceLoss(e);
    loaded_ = failureOf<Loaded>(e);
    return true;
  }
  // A run that holds the wait also holds it until every copy is submitted (the ring takes them a few a tick: `StagedUpload`), so that the swap has nothing left to submit and never waits for the GPU on the
  // drawing thread; a reproducible run is ready now and `finish` submits what is left. The GPU's copies themselves are the picture's to wait for, not the simulation's.
  return !holdLateLoad_ || copiesSubmitted_;
}

core::Outcome<std::unique_ptr<PreparedRace>> RaceSwap::finish(std::uint32_t width, std::uint32_t height) {
  using Result = core::Outcome<std::unique_ptr<PreparedRace>>;
  if (!asked_) return Result::success(nullptr);
  asked_ = false;
  if (!load_.pending() && !loaded_) return Result::success(nullptr);   // the race in place was kept
  if (!loaded_) loaded_ = load_.take();   // not polled to the end (a caller that does not poll): the load is waited for
  core::Outcome<Loaded> loaded = std::move(*loaded_);
  loaded_.reset();
  if (!loaded.ok()) return Result::failure(loaded.error, loaded.kind);
  loaded.value.race->frames->setRenderSize(width, height);   // the window's size now, not the one at the load
  try {
    gpu_.commit(*loaded.value.gpu);   // the scene on the GPU first (its copies are submitted by now when the wait polled): a failure leaves the race in place whole
    std::array<render::PictureRect, view::kMaxViews> views{};   // a split race's pictures, made here in the wait, with their contexts (a one-view race: none)
    if (const std::size_t count = loaded.value.race->session ? splitViewRects(sim::raceModeOf(loaded.value.race->session->state().race), width, height, views) : 0; count != 0) gpu_.prepareViews(std::span<const render::PictureRect>(views.data(), count));
  } catch (const std::exception& e) {
    load_.freeLater(std::move(loaded.value));   // (not freed on the drawing thread)
    rethrowDeviceLoss(e);
    return failureOf<std::unique_ptr<PreparedRace>>(e);
  }
  loaded.value.race->frames->releaseTexels();   // every copy is submitted: the texels are not read any more (docs/status/k8/memory.md)
  load_.freeLater(std::move(loaded.value.gpu));   // what is left of the staged scene (its resources are the recorder's now)
  return Result::success(std::move(loaded.value.race));
}

}  // namespace kamata::host
