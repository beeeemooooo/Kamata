#include "host/wheel_ffb_log.h"

#include <cmath>
#include <ctime>

namespace kamata::host {

namespace {

constexpr double kTracePeriod = 0.05;        // 20 Hz
constexpr double kSlowCallMicros = 2000.0;   // an effect update this slow holds the 1 kHz loop up
constexpr std::uint64_t kSlowLoopsPerSecond = 500;
constexpr std::uint64_t kRefusalsWritten = 5;

// The direction check: the hand wheel past `kLockPosition` with the car at a crawl, and the force asking at least
// `kInwardShare` of the base back toward the centre, for `kPinnedSeconds`. A wheel whose motor turns the wrong way
// ends there by itself (its spring drives it to the stop); a player holding full lock while stopped is rare.
constexpr float kLockPosition = 0.9f;
constexpr float kCrawlSpeed = 3.0f;
constexpr float kInwardShare = 0.2f;
constexpr double kPinnedSeconds = 2.0;

// The axis check: the car driving and the steering position not changing at all for this long.
constexpr float kDrivingSpeed = 10.0f;
constexpr double kStillSeconds = 30.0;

}  // namespace

WheelFfbLog::WheelFfbLog(std::FILE* out, bool owns) : out_(out), owns_(owns) {
  if (out_ == nullptr) return;
  const std::time_t now = std::time(nullptr);
  char stamp[64] = "unknown time";
  std::tm local{};
#ifdef _WIN32
  const bool haveLocal = localtime_s(&local, &now) == 0;
#else
  const bool haveLocal = localtime_r(&now, &local) != nullptr;
#endif
  if (haveLocal) std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &local);
  std::fprintf(out_, "# Kamata force feedback log, %s\n", stamp);
  std::fprintf(out_, "# Attach this file to a force feedback report. Trace columns:\n");
  std::fprintf(out_, "# trace,t,active,speed,wheel_pos,lateral,sat_nm,damping_nm,friction_nm,spring_nm,total_nm,constant,texture,texture_hz,engine,engine_hz,soft_start,edge,contact,impact,wheels_down\n");
  std::fflush(out_);
}

WheelFfbLog::~WheelFfbLog() {
  if (out_ == nullptr) return;
  std::fprintf(out_, "# end\n");
  std::fflush(out_);
  if (owns_) std::fclose(out_);
}

std::unique_ptr<WheelFfbLog> WheelFfbLog::open(const std::string& path) {
  std::FILE* file = nullptr;
#ifdef _WIN32
  if (fopen_s(&file, path.c_str(), "w") != 0) file = nullptr;
#else
  file = std::fopen(path.c_str(), "w");
#endif
  if (file == nullptr) {
    std::printf("ffb: the force feedback log %s could not be opened: no log this run\n", path.c_str());
    return nullptr;
  }
  std::printf("ffb: logging the force feedback to %s\n", path.c_str());
  return std::make_unique<WheelFfbLog>(file, true);
}

void WheelFfbLog::writeV(const char* prefix, const char* format, std::va_list args) {
  if (out_ == nullptr) return;
  std::fputs(prefix, out_);
  std::vfprintf(out_, format, args);
  std::fputc('\n', out_);
}

void WheelFfbLog::line(const char* format, ...) {
  const std::lock_guard<std::mutex> lock(mutex_);
  std::va_list args;
  va_start(args, format);
  writeV("", format, args);
  va_end(args);
  if (out_ != nullptr) std::fflush(out_);   // the device lines are few and must survive a crash
}

// Called with the mutex held.
void WheelFfbLog::warn(const char* format, ...) {
  ++warnings_;
  std::va_list args;
  va_start(args, format);
  writeV("WARN ", format, args);
  va_end(args);
  if (out_ != nullptr) std::fflush(out_);
}

void WheelFfbLog::deviceCall(const char* what, bool ok, const char* error, double micros) {
  const std::lock_guard<std::mutex> lock(mutex_);
  ++updates_;
  totalMicros_ += micros;
  if (micros > slowestMicros_) slowestMicros_ = micros;
  if (!ok) {
    ++refused_;
    if (refusedSaid_ < kRefusalsWritten) {
      ++refusedSaid_;
      warn("the driver refused a %s update: %s%s", what, error != nullptr && *error != '\0' ? error : "(no message)",
           refusedSaid_ == kRefusalsWritten ? " (later refusals are only counted)" : "");
    }
  }
  if (micros > kSlowCallMicros && !slowCallSaid_) {
    slowCallSaid_ = true;
    warn("a %s update took %.1f ms: the driver is slow to take effect changes, so the force lags", what, micros / 1000.0);
  }
}

void WheelFfbLog::effectStopped(const char* what, bool restarted, const char* error) {
  const std::lock_guard<std::mutex> lock(mutex_);
  ++stopped_;
  if (stoppedSaid_ >= kRefusalsWritten) return;
  ++stoppedSaid_;
  const char* later = stoppedSaid_ == kRefusalsWritten ? " (later stops are only counted)" : "";
  if (restarted) {
    warn("the %s effect had stopped on the device (a reset, a wake from sleep, or the driver's own software taking over); started again%s", what, later);
  } else {
    warn("the %s effect had stopped on the device and would not start again: %s%s", what, error != nullptr && *error != '\0' ? error : "(no message)", later);
  }
}

void WheelFfbLog::second(double seconds) {
  if (out_ == nullptr) return;
  const double span = seconds - lastSecond_;
  const double mean = updates_ > 0 ? totalMicros_ / static_cast<double>(updates_) : 0.0;
  std::fprintf(out_, "second,t=%.1f,loops=%llu,updates=%llu,refused=%llu,stopped=%llu,update_mean_us=%.0f,update_max_us=%.0f\n", seconds,
               static_cast<unsigned long long>(loops_), static_cast<unsigned long long>(updates_), static_cast<unsigned long long>(refused_),
               static_cast<unsigned long long>(stopped_), mean, slowestMicros_);
  const double rate = span > 0.0 ? static_cast<double>(loops_) / span : 0.0;
  if (rate < static_cast<double>(kSlowLoopsPerSecond) && !slowLoopSaid_ && lastSecond_ > 0.0) {
    slowLoopSaid_ = true;
    warn("the force loop ran at %.0f Hz, not about 1000: the system's timer or the driver's update calls are holding it up", rate);
  }
  lastSecond_ = seconds;
  loops_ = updates_ = refused_ = stopped_ = 0;
  slowestMicros_ = totalMicros_ = 0.0;
}

void WheelFfbLog::observe(const FfbTrace& t) {
  const std::lock_guard<std::mutex> lock(mutex_);
  if (out_ == nullptr) return;
  ++loops_;
  const FfbState& s = t.state;

  // The direction check (once).
  const bool pinned = s.active && std::fabs(s.speed) < kCrawlSpeed && std::fabs(s.wheelPosition) > kLockPosition && t.output.constant * s.wheelPosition < -kInwardShare;
  if (!pinned) {
    pushingOutSince_ = -1.0;
  } else if (pushingOutSince_ < 0.0) {
    pushingOutSince_ = t.seconds;
  } else if (!pushingOutSaid_ && t.seconds - pushingOutSince_ >= kPinnedSeconds) {
    pushingOutSaid_ = true;
    warn("the wheel stayed at full lock (%+.2f) for %.0f s at a crawl while the force pushed back toward the centre (%+.2f of the peak): "
         "if nobody was holding it, the direction is the wrong way round; set [ffb] direction to the other value",
         static_cast<double>(s.wheelPosition), kPinnedSeconds, static_cast<double>(t.output.constant));
  }

  // The axis check (once).
  const bool drivingNow = s.active && std::fabs(s.speed) >= kDrivingSpeed;
  if (!drivingNow || stillSince_ < 0.0 || s.wheelPosition != stillPosition_) {
    stillPosition_ = s.wheelPosition;
    stillSince_ = drivingNow ? t.seconds : -1.0;
  } else if (!stillSaid_ && t.seconds - stillSince_ >= kStillSeconds) {
    stillSaid_ = true;
    warn("the steering position stayed exactly %+.4f for %.0f s while the car drove: the steering axis may be the wrong one ([controls] wheel_axis)",
         static_cast<double>(s.wheelPosition), kStillSeconds);
  }

  if (lastTrace_ < 0.0 || t.seconds - lastTrace_ >= kTracePeriod) {
    lastTrace_ = t.seconds;
    const FfbTorque& q = t.torque;
    const FfbOutput& o = t.output;
    std::fprintf(out_, "trace,%.3f,%d,%.2f,%+.4f,%+.4f,%+.3f,%+.3f,%+.3f,%+.3f,%+.3f,%+.4f,%.4f,%.0f,%.4f,%.0f,%.2f,%d,%d,%.2f,%u\n", t.seconds, s.active ? 1 : 0,
                 static_cast<double>(s.speed), static_cast<double>(s.wheelPosition), static_cast<double>(s.lateral), static_cast<double>(q.sat), static_cast<double>(q.damping),
                 static_cast<double>(q.friction), static_cast<double>(q.spring), static_cast<double>(q.total), static_cast<double>(o.constant), static_cast<double>(o.texture),
                 static_cast<double>(o.textureHz), static_cast<double>(o.engine), static_cast<double>(o.engineHz), static_cast<double>(t.softStart), s.edge ? 1 : 0,
                 s.contact ? 1 : 0, static_cast<double>(s.impact), static_cast<unsigned>(s.wheelsDown));
  }
  if (t.seconds - lastSecond_ >= 1.0) second(t.seconds);
  if (t.seconds - lastFlush_ >= 1.0) {
    lastFlush_ = t.seconds;
    std::fflush(out_);
  }
}

std::uint64_t WheelFfbLog::warnings() const {
  const std::lock_guard<std::mutex> lock(mutex_);
  return warnings_;
}

}  // namespace kamata::host
