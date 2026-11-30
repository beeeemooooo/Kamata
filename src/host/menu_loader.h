#pragma once
// The game's menus built on a worker that starts when the flow's menu entry begins (`begin`; the game's loader `0x24C838` runs behind the entry's animation: owner 2026-11-24, "load when the original game does
// it", which reverses fast boot C's start at the run's start, docs/status/k8/fast-boot.md) and handed to the entry when it asks (`MenuArrival`). The worker makes the menus' setup (`makeMenuSetup`: pictures,
// tables, career); the first `poll` that finds it done, or `finish`, takes it, lets the run make the menus' GPU parts (`GpuParts`: the window's recorder and scene painter, made on the tick's thread) and
// builds the parts the screens are lent. A failure (the setup's, an exception on the worker, or the GPU parts') is kept and returned again on every later ask. A caller that never calls `begin` has the worker
// started by its first `poll` or `finish`.
//
// Two times are kept for the run's log: the worker's own load (`loadSeconds`, inside the worker, whenever it began) and how long the entry waited for it (`entryWaitSeconds`, from the first ask to its arrival).
//
// `stop` asks the worker to end early (the art's build looks between batches); the destructor stops and joins it, so a run that ends during the entry does not wait for the whole build.
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>

#include "core/outcome.h"
#include "host/menu_arrival.h"
#include "host/menu_setup.h"
#include "host/options.h"

namespace kamata::host {

class MenuCarGate;
class MenuSound;

class MenuLoader final : public MenuArrival {
 public:
  // Makes the menus' GPU parts over the setup and returns the garage's car gate (null: none), or why it cannot.
  using GpuParts = std::function<core::Outcome<const MenuCarGate*>(MenuSetup&)>;

  // Holds what the worker needs, and starts nothing: the setup of `options` from `disc`, the career store at `storePath` (empty: none). `sound` is the menus' sound, made at the start (`makeMenuSound`), lent to the parts.
  MenuLoader(const RaceOptions& options, std::string disc, std::string storePath, MenuSound* sound, GpuParts gpuParts);
  ~MenuLoader() override;
  MenuLoader(const MenuLoader&) = delete;
  MenuLoader& operator=(const MenuLoader&) = delete;

  void begin() override;
  core::Outcome<const MenuParts*> poll() override;
  core::Outcome<const MenuParts*> finish() override;
  void stop() { stop_.request_stop(); }
  // Whether the worker has been started (by `begin`, or the first `poll` or `finish`): never by the constructor (the tests').
  bool started() const { return started_; }

  // The setup, once arrived (null before): what the run prints of it.
  const MenuSetup* setup() const { return setup_.get(); }
  // Seconds the worker took to make the setup (measured inside the worker, once arrived).
  double loadSeconds() const { return loadSeconds_; }
  // Seconds from the first ask (`poll` or `finish`) to the arrival, once arrived: how long the entry waited for the menus (0 when they were there at the first ask).
  double entryWaitSeconds() const { return entryWaitSeconds_; }

 private:
  // What the worker returns: the setup (or why not) and the seconds it took.
  struct Worked {
    core::Outcome<std::unique_ptr<MenuSetup>> setup;
    double seconds = 0.0;
  };
  core::Outcome<const MenuParts*> arrive();
  void ask();   // the first `poll` or `finish`: starts the worker if `begin` has not, and notes the time

  const RaceOptions options_;
  std::string disc_;
  std::string storePath_;
  MenuSound* sound_;
  GpuParts gpuParts_;
  std::stop_source stop_;
  bool started_ = false;
  std::future<Worked> result_;
  std::optional<std::chrono::steady_clock::time_point> asked_;
  double loadSeconds_ = 0.0;
  double entryWaitSeconds_ = 0.0;
  std::unique_ptr<MenuSetup> setup_;
  std::optional<MenuParts> parts_;
  std::string failure_;   // kept: asked again, the same cause
};

}  // namespace kamata::host
