#pragma once
// The controller's motors off the tick (K10 deck pacing, docs/status/k10/deck-pacing.md 1). A rumble call costs about 1.8 ms on the Steam Deck under Proton, and the race asked for one nearly
// every tick (the large motor's level changes while the car moves): it sat inside the tick and the picture's CPU time. The race hands each tick's levels to `post`, which only stores the
// newest pair; a thread of its own makes the platform call, and only when the pair differs from the one it last sent. The pair the race wants now is the only one that matters, so a pair
// posted and replaced before the thread looked at it is never sent (no queue to grow).
//
// The levels are held until they change, as the DualShock holds the original's actuator write: no duration to run out and no re-send of an unchanged pair (Fukami's note: re-sending the same
// level pulsed on the Steam Deck). The motors therefore stop only when a zero pair is sent: the callers post it at a pause, the race's end, the window's focus loss, the vibration switch and
// before the controller is closed, and `stop` sends it before the thread ends.
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

#include "host/rumble.h"

namespace kamata::host {

// The platform's side: one call that sets the motors. Called from the sender's thread only. A controller that cannot vibrate is the platform's to ignore: nothing is retried and the race plays on.
class RumbleDevice {
 public:
  virtual ~RumbleDevice() = default;
  virtual void send(const RumbleLevels& levels) = 0;
};

class RumbleSender {
 public:
  // Starts the thread. `device` outlives the sender.
  explicit RumbleSender(RumbleDevice& device);
  ~RumbleSender();
  RumbleSender(const RumbleSender&) = delete;
  RumbleSender& operator=(const RumbleSender&) = delete;

  // What the motors should do from now on: stored, and sent when it differs from what was last sent. Cheap and never waits for the platform. Ignored after `stop`.
  void post(const RumbleLevels& levels);
  // The controller is another one (or was away): nothing of what was sent holds for it, so the pair wanted is sent again when it is not zero (a controller starts at rest).
  void forget();
  // Waits until the pair wanted has been sent and no call is in flight (for tests: the run never waits for the platform).
  void settle();
  // Sends zero when the motors are not at zero, ends the thread. Called by the destructor; calls after it do nothing. One owner thread (the window's) calls it.
  void stop();

 private:
  void run();

  RumbleDevice& device_;
  std::mutex mutex_;
  std::condition_variable wake_;     // the thread waits for a pair to send, or for the stop
  std::condition_variable settled_;  // `settle` waits for the thread to catch up
  RumbleLevels wanted_, sent_;
  std::uint64_t epoch_ = 0;          // counts `forget`: a call that was in flight across one says nothing about the new controller
  bool sending_ = false, stopping_ = false;
  std::thread thread_;               // last: it starts when the rest is made
};

}  // namespace kamata::host
