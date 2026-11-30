#pragma once
// One load on another thread that can be dropped with no wait, and everything it leaves freed off the drawing thread (docs/status/k8/memory.md P3, P4; the review of 2026-11-23, B1): the shared part of the
// stages that load scenes at run time (`RaceSwap`: the demos and the player's races; `live::CinematicStage`: the cinematic's city).
//
// - `launch` starts the work on a thread of its own. The work is handed a "dropped" flag, set by `abandon`, which it reads between its steps so that a dropped load stops before it makes more (before staging
//   its scene on the GPU) and frees what it made on its own thread.
// - `ready` and `take` hand over the result on the drawing thread (`take` waits for a work that is not done).
// - `abandon` drops the work with no wait: its future goes to a freeing task, which waits for it and destroys its result there, whatever the work returned (a load that had finished and was never taken: a race
//   and its staged scene are 2.6 GB, which must not stay until the stage's next use). `freeLater` frees any other value the same way.
// - The freeing tasks are kept in a list, erased when done (never joined one by one on the drawing thread), and joined in the destructor, so that nothing outlives what they free with.
// A value destroyed on a freeing task must allow it: the staged scenes give their GPU objects to the device's retire queue (`render::StagedScene`), whose release is the submit thread's.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <utility>
#include <vector>

#include "core/outcome.h"

namespace kamata::host {

template <class T>
class BackgroundLoad {
 public:
  using Work = std::function<core::Outcome<T>(const std::atomic<bool>& dropped)>;

  BackgroundLoad() = default;
  ~BackgroundLoad() {
    abandon();
    for (auto& task : freeing_) task.wait();
  }
  BackgroundLoad(const BackgroundLoad&) = delete;
  BackgroundLoad& operator=(const BackgroundLoad&) = delete;

  // Starts `work` (a work still running is dropped first, with no wait).
  void launch(Work work) {
    abandon();
    dropped_ = std::make_shared<std::atomic<bool>>(false);
    pending_ = std::async(std::launch::async, [work = std::move(work), dropped = dropped_]() -> core::Outcome<T> { return work(*dropped); });
  }
  // A work is running or done and not taken.
  bool pending() const { return pending_.valid(); }
  // The work is done (no wait); false when there is none.
  bool ready() {
    reap();
    return pending_.valid() && pending_.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
  }
  // The work's result (waits for it when it is not done). Precondition: `pending`.
  core::Outcome<T> take() {
    core::Outcome<T> result = pending_.get();
    pending_ = {};
    return result;
  }
  // Drops the work with no wait: it is told (`dropped`) and its result is destroyed on a freeing task whenever it ends.
  void abandon() {
    if (dropped_) dropped_->store(true);
    if (pending_.valid()) {
      freeing_.push_back(std::async(std::launch::async, [load = std::move(pending_)]() mutable {
        load.wait();
        auto gone = load.get();   // (destroyed here, on this task)
      }));
      pending_ = {};
    }
    reap();
  }
  // Destroys `value` on a freeing task.
  template <class U>
  void freeLater(U value) {
    freeing_.push_back(std::async(std::launch::async, [v = std::move(value)]() mutable { auto gone = std::move(v); }));
    reap();
  }
  // The freeing tasks not done yet (the tests' view).
  std::size_t freeing() {
    reap();
    return freeing_.size();
  }

 private:
  void reap() {
    freeing_.erase(std::remove_if(freeing_.begin(), freeing_.end(), [](std::future<void>& task) { return task.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }), freeing_.end());
  }

  std::future<core::Outcome<T>> pending_;
  std::shared_ptr<std::atomic<bool>> dropped_;   // the running work's flag
  std::vector<std::future<void>> freeing_;
};

}  // namespace kamata::host
