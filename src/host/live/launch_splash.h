#pragma once
// The launch window: a small window with Kamata's icon, its name and a progress bar, shown from the start of a run played by hand until the game's window is shown (owner playtest 8: the
// exe showed nothing for the seconds the first race, the demo and the device take). It lives on a thread of its own with its own message loop, so it keeps answering the system while the
// run's thread loads; the bar follows what the run says is done (`setProgress`), eased, and creeps on slowly inside a long step. On a system with no such window (not Windows) it is nothing.
#include <memory>

namespace kamata::host::live {

class LaunchSplash {
 public:
  // Opens the window and returns once it is on the screen; null when it could not be made (the run goes on without it).
  static std::unique_ptr<LaunchSplash> open();
  ~LaunchSplash();   // closes the window and joins its thread

  // The part of the launch done, 0 to 1, from any thread; a smaller value than the last is ignored (the bar never goes back).
  void setProgress(float done);

  LaunchSplash(const LaunchSplash&) = delete;
  LaunchSplash& operator=(const LaunchSplash&) = delete;

 private:
  LaunchSplash() = default;
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::host::live
