#pragma once
// The force feedback's diagnostic log ([ffb] log, or KAMATA_FFB_LOG for a run): a text file a player attaches to a
// report when a wheel misbehaves. It holds what is needed to see a vendor's quirk without the wheel at hand:
//
//   - the device as the platform reports it, and what the profile and the direction test chose (written by the SDL
//     side, live/window.cpp, through `line`);
//   - a trace of the model and the output at 20 Hz, as CSV lines starting `trace,`;
//   - a summary every second: the sender's loop rate, the effect updates the driver took, the ones it refused and how
//     long the slowest took;
//   - `WARN` lines for the patterns that point to a quirk: the wheel pinned at full lock at a crawl while the force
//     pushes back toward the centre (the direction is the wrong way round), an update the driver refused or took milliseconds over, a loop far slower
//     than its kilohertz, a steering axis that never changes while the car drives (the wrong axis).
//
// Presentation only, like the rest of the force feedback: the race never reads it. Thread-safe: the window's thread
// writes the device lines, the sender's thread the trace and the device calls.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>

#include "host/wheel_ffb.h"
#include "host/wheel_ffb_model.h"

namespace kamata::host {

// One loop of the sender, for an observer: the snapshot it used (after the watchdog), the model's torque, what the
// device was asked for, the soft start, and the loop's own time.
struct FfbTrace {
  double seconds = 0.0;   // since the sender started
  float dt = 0.0f;        // this loop's step
  float softStart = 0.0f;
  FfbState state;
  FfbTorque torque;
  FfbOutput output;
};

// What watches the sender's loops (the log). Called on the sender's thread after each `apply`; must not wait long.
class FfbObserver {
 public:
  virtual ~FfbObserver() = default;
  virtual void observe(const FfbTrace& trace) = 0;
};

class WheelFfbLog final : public FfbObserver {
 public:
  // Writes to `out`, which it closes when `owns` (a file it opened); a test passes its own.
  WheelFfbLog(std::FILE* out, bool owns);
  ~WheelFfbLog() override;
  WheelFfbLog(const WheelFfbLog&) = delete;
  WheelFfbLog& operator=(const WheelFfbLog&) = delete;

  // A new log at `path` (replacing the last run's), or null with the reason printed.
  static std::unique_ptr<WheelFfbLog> open(const std::string& path);

  // One free line (the device, the profile, the direction test, a bind or an unbind). A newline is added.
  void line(const char* format, ...);

  // One effect update the device made: `ok` false when the driver refused it (`error` its message), `micros` how long
  // the call took. `what` names the effect (constant, texture, engine).
  void deviceCall(const char* what, bool ok, const char* error, double micros);

  // A running effect the device said had stopped (a status check): `restarted` whether starting it again worked,
  // `error` the driver's message when it did not. The first few are written, all are counted in the summary.
  void effectStopped(const char* what, bool restarted, const char* error);

  void observe(const FfbTrace& trace) override;

  // The counts so far, for a test.
  std::uint64_t warnings() const;

 private:
  void warn(const char* format, ...);
  void second(double seconds);   // the summary line, and the slow-loop check
  void writeV(const char* prefix, const char* format, std::va_list args);

  mutable std::mutex mutex_;
  std::FILE* out_ = nullptr;
  bool owns_ = false;
  std::uint64_t warnings_ = 0;

  // The trace and the summary's clocks.
  double lastTrace_ = -1.0;
  double lastSecond_ = 0.0;
  double lastFlush_ = 0.0;

  // This second's counts.
  std::uint64_t loops_ = 0;
  std::uint64_t updates_ = 0;
  std::uint64_t refused_ = 0;
  std::uint64_t stopped_ = 0;
  double slowestMicros_ = 0.0;
  double totalMicros_ = 0.0;

  // The quirk checks' state; each warning is said once a run (the counts carry on in the summary).
  std::uint64_t refusedSaid_ = 0;    // a refusal's message is written for the first few
  std::uint64_t stoppedSaid_ = 0;    // and a stopped effect's
  bool slowCallSaid_ = false;
  bool slowLoopSaid_ = false;
  double pushingOutSince_ = -1.0;
  bool pushingOutSaid_ = false;
  float stillPosition_ = 0.0f;
  double stillSince_ = -1.0;
  bool stillSaid_ = false;
};

}  // namespace kamata::host
