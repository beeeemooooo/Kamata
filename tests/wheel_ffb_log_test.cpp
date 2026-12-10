// The force feedback's diagnostic log without a device (src/host/wheel_ffb_log.h): the trace's rate, the summary,
// and the quirk warnings (a wheel pinned at lock against the force, a refused or slow driver call, a slow loop, a
// steering axis that never moves), each said once.
#include <cmath>
#include <cstdio>
#include <string>

#include "check.h"
#include "host/wheel_ffb_log.h"

int g_failures = 0;

using namespace kamata;

namespace {

// A scratch file that goes when it is closed.
std::FILE* openScratch() {
  std::FILE* file = nullptr;
#ifdef _WIN32
  if (tmpfile_s(&file) != 0) file = nullptr;
#else
  file = std::tmpfile();
#endif
  return file;
}

std::string contentsOf(std::FILE* file) {
  std::fflush(file);
  std::rewind(file);
  std::string text;
  char buffer[4096];
  std::size_t read = 0;
  while ((read = std::fread(buffer, 1, sizeof buffer, file)) > 0) text.append(buffer, read);
  return text;
}

std::size_t countOf(const std::string& text, const std::string& word) {
  std::size_t count = 0;
  for (std::size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + word.size())) ++count;
  return count;
}

host::FfbTrace driving(double seconds) {
  host::FfbTrace t;
  t.seconds = seconds;
  t.dt = 0.001f;
  t.softStart = 1.0f;
  t.state.active = true;
  t.state.speed = 30.0f;
  t.state.wheelPosition = static_cast<float>(0.1 * std::sin(seconds));   // a moving hand wheel
  return t;
}

// `seconds` of 1 kHz loops from `start`, each made by `make`.
template <typename Make>
void run(host::WheelFfbLog& log, double start, double seconds, Make make) {
  const int loops = static_cast<int>(seconds * 1000.0);
  for (int i = 0; i < loops; ++i) log.observe(make(start + i / 1000.0));
}

void aQuietDriveTracesAtTwentyHertzAndWarnsOfNothing() {
  std::FILE* file = openScratch();
  {
    host::WheelFfbLog log(file, false);
    log.line("device: %s", "Test Wheel");
    run(log, 0.0, 3.0, driving);
    CHECK(log.warnings() == 0);
  }
  const std::string text = contentsOf(file);
  std::fclose(file);
  CHECK(text.find("device: Test Wheel\n") != std::string::npos);
  const std::size_t traces = countOf(text, "\ntrace,");
  CHECK(traces >= 58 && traces <= 62);   // 3 s at 20 Hz
  CHECK(countOf(text, "\nsecond,") >= 2);
  CHECK(text.find("WARN") == std::string::npos);
}

void aWheelPinnedAtLockAgainstTheForceIsADirectionWarning() {
  std::FILE* file = openScratch();
  host::WheelFfbLog log(file, false);
  run(log, 0.0, 3.0, [](double s) {
    host::FfbTrace t = driving(s);
    t.state.speed = 0.0f;
    t.state.wheelPosition = 0.98f;   // at the stop
    t.output.constant = -0.4f;       // the spring asks for the centre
    return t;
  });
  CHECK(log.warnings() == 1);   // said once, not every loop
  CHECK(contentsOf(file).find("direction is the wrong way round") != std::string::npos);
  std::fclose(file);
}

void aPlayerTurningIntoLockAtSpeedIsNoWarning() {
  std::FILE* file = openScratch();
  host::WheelFfbLog log(file, false);
  run(log, 0.0, 3.0, [](double s) {
    host::FfbTrace t = driving(s);
    t.state.wheelPosition = 0.95f;
    t.output.constant = -0.4f;   // at speed: a hairpin, held by the player
    return t;
  });
  CHECK(log.warnings() == 0);
  std::fclose(file);
}

void aRefusedOrSlowUpdateIsWarnedAndCounted() {
  std::FILE* file = openScratch();
  host::WheelFfbLog log(file, false);
  for (int i = 0; i < 20; ++i) log.deviceCall("constant", false, "Effect not supported", 50.0);
  log.deviceCall("texture", true, nullptr, 3500.0);
  log.deviceCall("texture", true, nullptr, 4000.0);   // the slow call is said once
  CHECK(log.warnings() == 6);                          // five refusals written, then counted; one slow call
  run(log, 0.0, 1.1, driving);
  const std::string text = contentsOf(file);
  CHECK(text.find("Effect not supported") != std::string::npos && text.find("later refusals are only counted") != std::string::npos);
  CHECK(text.find("refused=20") != std::string::npos && text.find("took 3.5 ms") != std::string::npos);
  std::fclose(file);
}

void aStoppedEffectIsWarnedAndCounted() {
  std::FILE* file = openScratch();
  host::WheelFfbLog log(file, false);
  log.effectStopped("constant", true, nullptr);
  log.effectStopped("texture", false, "Haptic device lost");
  for (int i = 0; i < 10; ++i) log.effectStopped("engine", true, nullptr);
  CHECK(log.warnings() == 5);   // the first five written
  run(log, 0.0, 1.1, driving);
  const std::string text = contentsOf(file);
  CHECK(text.find("constant effect had stopped") != std::string::npos && text.find("started again") != std::string::npos);
  CHECK(text.find("would not start again: Haptic device lost") != std::string::npos && text.find("later stops are only counted") != std::string::npos);
  CHECK(text.find("stopped=12") != std::string::npos);
  std::fclose(file);
}

void aSlowLoopIsWarned() {
  std::FILE* file = openScratch();
  host::WheelFfbLog log(file, false);
  for (int i = 0; i <= 300; ++i) log.observe(driving(i / 100.0));   // 100 Hz for 3 s
  CHECK(log.warnings() == 1 && contentsOf(file).find("ran at 100 Hz") != std::string::npos);
  std::fclose(file);
}

void aSteeringAxisThatNeverMovesIsWarned() {
  std::FILE* file = openScratch();
  host::WheelFfbLog log(file, false);
  for (int i = 0; i <= 31 * 500; ++i) {   // 31 s at 500 Hz, exactly still
    host::FfbTrace t = driving(i / 500.0);
    t.state.wheelPosition = 0.0f;
    log.observe(t);
  }
  CHECK(contentsOf(file).find("steering axis may be the wrong one") != std::string::npos);
  std::fclose(file);
}

}  // namespace

int main() {
  aQuietDriveTracesAtTwentyHertzAndWarnsOfNothing();
  aWheelPinnedAtLockAgainstTheForceIsADirectionWarning();
  aPlayerTurningIntoLockAtSpeedIsNoWarning();
  aRefusedOrSlowUpdateIsWarnedAndCounted();
  aStoppedEffectIsWarnedAndCounted();
  aSlowLoopIsWarned();
  aSteeringAxisThatNeverMovesIsWarned();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("wheel_ffb_log_unit: all checks passed\n");
  return 0;
}
