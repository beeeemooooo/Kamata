#include "host/tail_worker.h"

#include <utility>

namespace kamata::host {

TailWorker::~TailWorker() {
  {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_.wait(lock, [&] { return !pending_ && !running_; });
    stopping_ = true;
  }
  wake_.notify_one();
  if (thread_.joinable()) thread_.join();
}

void TailWorker::submit(std::function<void()> job) {
  wait();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!thread_.joinable()) thread_ = std::thread([this] { run(); });   // (before the job is pending: a thread that cannot be made throws here and leaves the worker idle, so `wait` and the destructor do not hang)
    job_ = std::move(job);
    pending_ = true;
  }
  wake_.notify_one();
}

TailWorker::Joined::~Joined() {
  try {
    worker_.wait();
  } catch (...) {
  }
}

bool TailWorker::idle() {
  std::lock_guard<std::mutex> lock(mutex_);
  return !pending_ && !running_;
}

void TailWorker::wait() {
  std::exception_ptr failed;
  {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_.wait(lock, [&] { return !pending_ && !running_; });
    failed = std::exchange(failure_, nullptr);
  }
  if (failed) std::rethrow_exception(failed);
}

void TailWorker::run() {
  std::unique_lock<std::mutex> lock(mutex_);
  for (;;) {
    wake_.wait(lock, [&] { return pending_ || stopping_; });
    if (!pending_) return;   // the stop, with nothing left to run
    std::function<void()> job = std::move(job_);
    pending_ = false;
    running_ = true;
    lock.unlock();
    std::exception_ptr failed;
    try {
      job();
    } catch (...) {
      failed = std::current_exception();
    }
    job = nullptr;   // what the job holds is released here, off the lock
    lock.lock();
    running_ = false;
    if (failed) failure_ = failed;
    idle_.notify_all();
  }
}

}  // namespace kamata::host
