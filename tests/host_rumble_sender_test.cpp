// The controller's motors off the tick (src/host/rumble_sender.h; K10 deck pacing): only a change of the pair is sent, the newest pair wins over one that was replaced before it was sent, the
// motors are stopped by a zero pair that is sent (a pause, the race's end, the loss of the focus, the end of the program), and a new controller gets the pair again. A fake device stands for the
// platform: no SDL.
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <vector>

#include "check.h"
#include "host/rumble_sender.h"
#include "host/tick_observers.h"

using namespace kamata::host;

int g_failures = 0;

namespace {

// Records every call; `hold` makes the next calls wait until `release`, to post while one is in flight.
class FakeDevice final : public RumbleDevice {
 public:
  void send(const RumbleLevels& levels) override {
    std::unique_lock<std::mutex> lock(mutex_);
    ++entered_;
    changed_.notify_all();
    changed_.wait(lock, [&] { return !held_; });
    calls_.push_back(levels);
  }
  void hold() {
    const std::lock_guard<std::mutex> lock(mutex_);
    held_ = true;
  }
  void release() {
    {
      const std::lock_guard<std::mutex> lock(mutex_);
      held_ = false;
    }
    changed_.notify_all();
  }
  void waitUntilEntered(int count) {   // the thread is inside `send`
    std::unique_lock<std::mutex> lock(mutex_);
    changed_.wait(lock, [&] { return entered_ >= count; });
  }
  std::vector<RumbleLevels> calls() {
    const std::lock_guard<std::mutex> lock(mutex_);
    return calls_;
  }

 private:
  std::mutex mutex_;
  std::condition_variable changed_;
  std::vector<RumbleLevels> calls_;
  int entered_ = 0;
  bool held_ = false;
};

using Calls = std::vector<RumbleLevels>;
constexpr RumbleLevels kLow{0, 40}, kMid{1, 100}, kHigh{1, 255};

// Many ticks, few calls: a pair that does not change is never said again (no re-send, no expiry), and a change is.
void onlyAChangeIsSent() {
  FakeDevice device;
  RumbleSender sender(device);
  for (int tick = 0; tick < 500; ++tick) sender.post(kMid);   // the same pair every tick of a held level
  sender.settle();
  CHECK(device.calls() == Calls{kMid});
  sender.post(kMid);
  sender.post(kLow);
  sender.settle();
  CHECK(device.calls() == (Calls{kMid, kLow}));
  sender.post(kLow);
  sender.settle();
  CHECK(device.calls().size() == 2);
  sender.post({});   // a zero pair stops the motors: sent once
  sender.settle();
  CHECK(device.calls() == (Calls{kMid, kLow, {}}));
  sender.post({});
  sender.settle();
  CHECK(device.calls().size() == 3);
}

// `post` never waits for the platform, and what was posted while a call was in flight is not queued: the newest pair is the next call.
void theNewestPairWins() {
  FakeDevice device;
  RumbleSender sender(device);
  device.hold();
  sender.post(kLow);
  device.waitUntilEntered(1);   // the call for kLow is in flight and blocked
  sender.post(kMid);            // returns at once, though the platform is busy
  sender.post(kHigh);
  sender.post({1, 7});
  device.release();
  sender.settle();
  CHECK(device.calls() == (Calls{kLow, {1, 7}}));   // kMid and kHigh were replaced before they were looked at
  CHECK(device.calls().size() == 2);
}

// A pair wanted again while another is in flight is sent after it: what was sent is what the controller has, not what was wanted before.
void aPairThatComesBackWhileAnotherIsInFlightIsSent() {
  FakeDevice device;
  RumbleSender sender(device);
  sender.post(kLow);
  sender.settle();
  device.hold();
  sender.post(kMid);
  device.waitUntilEntered(2);
  sender.post(kLow);   // wanted again while kMid is in flight: kMid goes, then kLow again (the controller has kMid by then)
  device.release();
  sender.settle();
  CHECK(device.calls() == (Calls{kLow, kMid, kLow}));
}

// The motors stop by a zero pair that is sent: the pause and the loss of the focus post it, the end of the program (`stop`, the destructor) sends it when they are not at rest.
void theMotorsStopByAZeroThatIsSent() {
  FakeDevice device;
  {
    RumbleSender sender(device);
    sender.post(kHigh);
    sender.settle();
    sender.post({});   // a paused tick, the race's end, the window without the focus
    sender.settle();
    CHECK(device.calls() == (Calls{kHigh, {}}));
    sender.post(kMid);
    sender.settle();
  }   // the destructor: the motors are not at rest
  CHECK(device.calls() == (Calls{kHigh, {}, kMid, {}}));

  FakeDevice quiet;
  {
    RumbleSender sender(quiet);
    sender.post(kMid);
    sender.post({});
  }   // at rest at the end (whether the pair ever went out or not): no further call is needed
  CHECK(quiet.calls().empty() || quiet.calls().back() == RumbleLevels{});

  FakeDevice stopped;
  RumbleSender sender(stopped);
  sender.post(kMid);
  sender.stop();
  sender.post(kHigh);   // after the stop: ignored
  sender.stop();
  sender.settle();
  const Calls ended = stopped.calls();   // kMid may or may not have gone out before the stop; the motors end at zero, and kHigh never goes
  CHECK(ended.size() <= 2 && (ended.empty() || ended.back() == RumbleLevels{}));
  CHECK(ended.empty() || ended.front() != kHigh);
}

// Another controller in the first place (the first was pulled out): it is at rest, so what the race wants goes to it again; nothing goes when the race wants zero.
void aNewControllerGetsThePairAgain() {
  FakeDevice device;
  RumbleSender sender(device);
  sender.post(kMid);
  sender.settle();
  sender.forget();
  sender.settle();
  CHECK(device.calls() == (Calls{kMid, kMid}));
  sender.post({});
  sender.settle();
  sender.forget();
  sender.settle();
  CHECK(device.calls() == (Calls{kMid, kMid, {}}));   // a controller starts at zero: nothing to say
}

// What a call in flight across a change of controller said is not said to the new one.
void aCallAcrossAChangeOfControllerIsNotCounted() {
  FakeDevice device;
  RumbleSender sender(device);
  device.hold();
  sender.post(kMid);
  device.waitUntilEntered(1);   // the pair is going to the old controller
  sender.forget();              // the new one is bound
  device.release();
  sender.settle();
  CHECK(device.calls() == (Calls{kMid, kMid}));
}

// The race's side: a stepped tick hands its levels on, and the end of the race a zero pair (`RumbleObserver`); with the sender behind it the controller is told the changes and the stop.
void theRacesTicksAndEndReachTheDevice() {
  class ToSender final : public RumbleSink {
   public:
    explicit ToSender(RumbleSender& sender) : sender_(sender) {}
    void set(const RumbleLevels& levels) override { sender_.post(levels); }

   private:
    RumbleSender& sender_;
  };
  FakeDevice device;
  RumbleSender sender(device);
  ToSender sink(sender);
  RumbleObserver observer(sink);
  TickResult tick;
  tick.rumble = kMid;
  for (int i = 0; i < 100; ++i) observer.afterRaceTick(tick);
  tick.rumble = kHigh;
  observer.afterRaceTick(tick);
  sender.settle();
  CHECK(device.calls().size() <= 2 && device.calls().back() == kHigh);
  observer.stopped();
  sender.settle();
  CHECK(device.calls().back() == RumbleLevels{});
}

}  // namespace

int main() {
  onlyAChangeIsSent();
  theNewestPairWins();
  aPairThatComesBackWhileAnotherIsInFlightIsSent();
  theMotorsStopByAZeroThatIsSent();
  aNewControllerGetsThePairAgain();
  aCallAcrossAChangeOfControllerIsNotCounted();
  theRacesTicksAndEndReachTheDevice();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
