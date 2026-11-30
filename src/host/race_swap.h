#pragma once
// The background load of a race and its swap into place, shared by the stages that replace their race at run time (`DemoStage`: the attract's demos; `PlayerStage`: the player's races; D813, D1045). A load is a function that runs
// on another thread (`launch`, through `BackgroundLoad`) and its scene is staged for the GPU there (`SceneGpu::prepare`); the wait polls it (`poll`: the scene's copies are submitted in slices, and a late CPU load either holds the
// wait or is joined by `finish`, by the run's rule), and `finish` hands back the loaded race after committing its scene (a failure leaves the race in place whole) and giving its builder the picture's size. The old race,
// and a load dropped (`abandon`) or replaced by another `launch`, are freed on tasks of their own (`freeLater`). **The simulation's ticks never wait on the GPU.** Shutdown while a load runs waits for the loader. The clock
// the loader reads must be callable from another thread.
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

#include "core/outcome.h"
#include "core/status.h"
#include "host/background_load.h"
#include "host/prepared_race.h"
#include "host/scene_gpu.h"

namespace kamata::host {

class RaceSwap {
 public:
  // The ticks of a wait kept free of slices: the first poll comes a tick after the wait begins, the last slice is submitted a tick before it ends, and the division rounds.
  static constexpr std::uint32_t kSliceMargin = 16;

  // Loads a race on the loader's thread. `holdLateLoad`: `poll` says "not ready" while the CPU load is not done, so that the wait holds its black tick (a run played by hand); a run that must be reproducible passes false.
  using Loader = std::function<core::Outcome<std::unique_ptr<PreparedRace>>()>;
  // `refuseRayDowngrade`: a ray-tracing request the device cannot serve fails the load (a run nobody plays, `RaceOptions::refusesRayTracingDowngrade`) instead of being dropped with a line.
  RaceSwap(SceneGpu& gpu, bool holdLateLoad, bool refuseRayDowngrade = false) : gpu_(gpu), holdLateLoad_(holdLateLoad), refuseRayDowngrade_(refuseRayDowngrade) {}
  RaceSwap(const RaceSwap&) = delete;
  RaceSwap& operator=(const RaceSwap&) = delete;

  // Starts a load. An earlier one nobody finished is dropped with no wait (`abandon`'s rules): a dropped load that is still running stops before it stages its scene on the GPU, so two loads may share the CPU
  // for a while, never the GPU.
  void launch(Loader loader);
  // The race in place is the one wanted: nothing is loaded and `finish` returns none.
  void keepInPlace();
  // Drops the load asked for, with no wait (the attract has left the demo for a while, docs/status/k8/memory.md P3): a load still running stops before staging and frees what it made on its own thread; a
  // finished one, taken or not, is freed on a task (its staged scene first, then the race it reads). `finish` then returns none until the next `launch`.
  void abandon();
  // One tick of the wait: moves the load on and says whether it is ready: the CPU side, and (a run that holds the wait) every copy of its scene submitted. `waitTicks` is the wait's length, over which the scene's
  // copies are sliced; past it, a late load's copies go as fast as the copy ring takes them.
  bool poll(std::uint32_t waitTicks);
  // The wait ends. None when the race in place was kept; else the loaded race, its scene committed and its builder at `width` x `height`. Fails, saying why, for a load or a scene that failed.
  core::Outcome<std::unique_ptr<PreparedRace>> finish(std::uint32_t width, std::uint32_t height);
  // Frees `old` on a task of its own (never waited for on this thread).
  template <class T>
  void freeLater(std::unique_ptr<T> old) {
    load_.freeLater(std::move(old));
  }
  // The freeing tasks not done yet (the tests').
  std::size_t freeing() { return load_.freeing(); }

 private:
  struct Loaded {
    std::unique_ptr<PreparedRace> race;
    std::unique_ptr<PreparedScene> gpu;   // after the race: destroyed first (its copies read the race's texels)
  };
  void dropLoaded();   // the taken result, freed on a task

  SceneGpu& gpu_;
  bool holdLateLoad_;
  bool refuseRayDowngrade_;
  bool asked_ = false;
  std::optional<core::Outcome<Loaded>> loaded_;   // the load's result, taken by `poll` or `finish`
  std::uint32_t polls_ = 0;          // the wait's polls since the load was asked for (its slices)
  bool copiesSubmitted_ = false;     // every copy of the loaded scene is submitted
  BackgroundLoad<Loaded> load_;      // last: joined first, before the members its tasks could read
};

}  // namespace kamata::host
