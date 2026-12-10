#pragma once
// The torque on its own thread (RRV-arcade/FFB-IMPLEMENTATION-PLAN.md Phase 2): the race posts the newest car
// snapshot at tick rate, this thread runs the model at about 1 kHz, filters it, and makes the platform call. The
// pattern is `RumbleSender`'s (host/rumble_sender.h): a latest-value hand-off, no queue to grow, and the tick never
// waits for the device.
//
// Safety is part of the interface: a snapshot that is not `active`, a pause, a window without focus (the window's
// sink clears the state) and a snapshot that stops arriving for 100 ms all decay to zero. The output is clamped to
// `FfbTuning::maxTorqueNm` (Nm at the rim), soft-started over half a second, and the constant force lightly
// low-passed and rate-limited, so a 60 Hz tick cannot make a direct-drive wheel step. The constant and the
// two periodic cues share one Nm budget: the constant keeps 85% and the texture/engine take only what is left, so a
// vibration never clips the torque.
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

#include "host/wheel_ffb.h"

namespace kamata::host {

class FfbObserver;   // host/wheel_ffb_log.h

// How the sender waits its millisecond: a high-resolution wait from the window (`SDL_DelayPrecise`), or null for the
// standard library's condition variable (tests, and a platform with no precise wait). The wait's coarse 15 ms would
// make a "1 kHz" loop a 64 Hz one, which a direct-drive wheel can feel as steps.
using FfbWait = void (*)(std::uint32_t microseconds);

// The platform's side: one call that sets the effect. Called from the sender's thread only. A device that cannot
// take it is the window's to ignore; the race plays on.
class FfbDevice {
 public:
  virtual ~FfbDevice() = default;
  virtual void apply(const FfbOutput& output) = 0;
};

class WheelFfbSender {
 public:
  // Starts the thread; `device` outlives the sender. `tuning` may be changed while it runs. `wait`: the precise wait
  // (null: the condition variable's, for a test).
  WheelFfbSender(FfbDevice& device, const FfbTuning& tuning, FfbWait wait = nullptr);
  ~WheelFfbSender();
  WheelFfbSender(const WheelFfbSender&) = delete;
  WheelFfbSender& operator=(const WheelFfbSender&) = delete;

  // The newest snapshot. Cheap and never waits for the device. Ignored after `stop`.
  void post(const FfbState& state);
  // The constants from now on (the settings page's, or the environment's at the start).
  void setTuning(const FfbTuning& tuning);
  // Who sees every loop from now on (the diagnostic log), or null for none. `observer` outlives the sender, or is
  // replaced by null before it goes.
  void setObserver(FfbObserver* observer);
  // Waits until the newest snapshot has been applied once and no call is in flight (for tests).
  void settle();
  // Applies zero, ends the thread. Called by the destructor; calls after it do nothing.
  void stop();

 private:
  void run();

  FfbDevice& device_;
  FfbWait wait_ = nullptr;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::condition_variable settled_;
  FfbState wanted_;
  FfbTuning tuning_;
  std::uint64_t posted_ = 0;   // counts `post`
  std::uint64_t applied_ = 0;  // the newest count the thread has applied
  bool have_ = false;
  bool applying_ = false;
  bool stopping_ = false;
  std::atomic<FfbObserver*> observer_{nullptr};
  bool debug_ = false;   // KAMATA_FFB_DEBUG: a line on the components every half second (presentation only)
  std::thread thread_;   // last: it starts when the rest is made
};

}  // namespace kamata::host
