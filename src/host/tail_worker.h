#pragma once
// One persistent thread that runs one job at a time (K10 deck pacing, docs/status/k10/deck-pacing.md 2). Work that can run beside the owner's own is left to it: the race's tick leaves its tail (the hashes into the replay
// chain, the sound's block), the menus' sound mixes its block, and a menu picture builds its 2D layer beside the scene's frame. The owner submits a job and later waits for it; the two calls and every other touch of
// what the job uses are on the owner's thread, so the mutex's hand-over is the only ordering the job's data needs. The thread starts at the first job (an owner that never submits makes none).
#include <condition_variable>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

namespace kamata::host {

class TailWorker {
 public:
  TailWorker() = default;
  // Waits for the running job (a failure of it is dropped: a destructor cannot say it) and ends the thread.
  ~TailWorker();
  TailWorker(const TailWorker&) = delete;
  TailWorker& operator=(const TailWorker&) = delete;

  // Starts `job` on the thread. Waits first for the one before it, so at most one job exists, and so rethrows its failure (`wait`) before anything new starts.
  void submit(std::function<void()> job);
  // Blocks until no job is pending or running. A job that threw hands its exception here, once: the owner's thread rethrows it. Returns at once when idle.
  void wait();
  // Whether no job is pending or running (for a debug check that nothing else runs beside the owner's touch).
  bool idle();

  // Waits for the worker's job at the end of the scope, whatever way the scope ends (a return, an exception). A failure of the job, which the owner has received through `wait` or did not want, is dropped: a destructor cannot say it.
  class Joined {
   public:
    explicit Joined(TailWorker& worker) : worker_(worker) {}
    Joined(const Joined&) = delete;
    Joined& operator=(const Joined&) = delete;
    ~Joined();

   private:
    TailWorker& worker_;
  };

 private:
  void run();

  std::mutex mutex_;
  std::condition_variable wake_;   // the thread waits for a job, or for the stop
  std::condition_variable idle_;   // `wait` waits for the job to be done
  std::function<void()> job_;
  std::exception_ptr failure_;
  bool pending_ = false, running_ = false, stopping_ = false;
  std::thread thread_;
};

}  // namespace kamata::host
