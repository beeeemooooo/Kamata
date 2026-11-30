#include "host/rumble_sender.h"

namespace kamata::host {

RumbleSender::RumbleSender(RumbleDevice& device) : device_(device), thread_([this] { run(); }) {}

RumbleSender::~RumbleSender() { stop(); }

void RumbleSender::post(const RumbleLevels& levels) {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_ || levels == wanted_) return;
    wanted_ = levels;
  }
  wake_.notify_one();
}

void RumbleSender::forget() {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    sent_ = {};
    ++epoch_;
  }
  wake_.notify_one();
}

void RumbleSender::settle() {
  std::unique_lock<std::mutex> lock(mutex_);
  settled_.wait(lock, [&] { return !sending_ && wanted_ == sent_; });
}

void RumbleSender::stop() {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_) return;
    stopping_ = true;
    wanted_ = {};   // the thread sends this when the motors are not at rest, and ends
  }
  wake_.notify_one();
  if (thread_.joinable()) thread_.join();
}

void RumbleSender::run() {
  std::unique_lock<std::mutex> lock(mutex_);
  for (;;) {
    wake_.wait(lock, [&] { return stopping_ || wanted_ != sent_; });
    if (wanted_ == sent_) return;   // stopping, and at rest
    const RumbleLevels next = wanted_;
    const std::uint64_t epoch = epoch_;
    sending_ = true;
    lock.unlock();
    device_.send(next);   // the platform's call, with the lock free: `post` never waits for it
    lock.lock();
    sending_ = false;
    if (epoch == epoch_) sent_ = next;
    settled_.notify_all();
  }
}

}  // namespace kamata::host
