#include "sim/race_mode_rules.h"
#include "sim/start_signal.h"

#include <algorithm>

#include "core/double_math.h"
#include "core/race_mode.h"
#include "core/trig.h"
#include "sim/cars_by_ref.h"
#include "sim/race.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

namespace {

constexpr std::int32_t kRed = 0, kGreen = 1, kYellow = 2;
constexpr std::int32_t kFadeFull = 0x80, kFadeFloor = 0x10, kFadeRise = 10, kFadeFall = 2;
constexpr std::int32_t kTicksPerSecond = 60, kCountdownSeconds = 4, kBoardFirst = 7, kBlinkPeriod = 0x5A;
constexpr float kBlinkPi = 3.14159274101257f;   // the float at 0x332EEC (the executable's 0x40490FDB)

// A fade goes up by 10 a tick to full while its light is on and down by 2 to the floor otherwise.
std::int32_t fadeOf(std::int32_t fade, bool lit) {
  if (lit) return fade + kFadeRise > kFadeFull ? kFadeFull : fade + kFadeRise;
  return fade - kFadeFall < kFadeFloor ? kFadeFloor : fade - kFadeFall;
}

// The yellow lamp's blink (the original's float and double steps: the cosine is `0x2CB1E8`'s, the double operations are the soft-float library's, which the host operators of `double` equal).
std::int32_t yellowBlink(std::int32_t counter) {
  const float angle = static_cast<float>(counter % kBlinkPeriod) * kBlinkPi;
  const float level = core::gameCos((angle + angle) / 90.0f - kBlinkPi);
  const double scaled = core::widen((1.0f - level) * 128.0f) * 1.2 * 0.5;
  const auto steps = static_cast<std::int32_t>(scaled);
  const std::int32_t value = steps + 8 < kFadeFloor ? kFadeFloor : steps + 8;
  return value > kFadeFull ? kFadeFull : value;
}

// The part of the state the roadside logic owns: once the start's three seconds are over (the message id would be 10 or above), the board shows the first lap's sign or the last lap's, and the roadside sign
// is chosen by where the car is on the lap.
void roadside(StartSignal& s, const StartSignalInput& in) {
  std::int32_t distance = in.reverse ? in.node - in.startNode : in.startNode - in.node;   // how far past the start line (the original orders it by the direction word)
  if (distance < 0) distance += in.nodeCount;
  if (in.lap == 0) {
    s.message = 10;
    s.light = kGreen;
  } else if (s.light == kGreen && 10 < distance) {
    s.light = kYellow;
    s.message = -1;
  } else if (distance <= in.nodeCount - 0xF8 && in.nodeCount - 0xFA <= distance && in.finishedLaps == in.lapThreshold - 1) {
    s.message = 0xB;
  }
  std::int32_t sign = -1;
  if (in.nodeCount - 0x30 < distance || distance < in.nodeCount - 0x32) {
    if (distance <= in.nodeCount / 2 - 10 || in.nodeCount / 2 + 10 <= distance) return;   // the sign stays as it is
  } else {
    if (in.lap == 0) {
      s.sign = 0xC;
      s.lastSign = -1;
      return;
    }
    if (in.finishedLaps != in.lapThreshold - 1) {
      if (s.sign == -1 && in.raceMode == core::RaceMode::GrandPrix) {
        s.sign = 0xE;
        if (1 < in.rank) s.sign = in.rank < 6 ? 0x10 : 0x12;
        if (s.sign == s.lastSign) ++s.sign;
        s.lastSign = s.sign;
      }
      return;
    }
    sign = 0xD;
  }
  s.sign = sign;
}

}  // namespace

StartSignalInput startSignalInputOf(const SimState& state, const SimData& data) {
  const Race& race = state.race;
  const std::uint32_t ref = race.playerList[0];
  if (ref == 0 || poolIndexOfRef(ref) >= state.cars.size()) throw SimFault("start signal: the race's first view follows no car of the pool");
  const Car& car = state.cars[poolIndexOfRef(ref)];
  StartSignalInput in;
  in.raceMode = raceModeOf(race);
  in.gameMode = race.gameMode;
  in.clock = race.frameCounter;
  in.reverse = race.reverse != 0;
  in.startNode = race.startNode;
  in.lapThreshold = race.lapThreshold;
  in.nodeCount = data.course.count();
  in.lap = static_cast<std::int32_t>(car.lap);
  in.finishedLaps = static_cast<std::int32_t>(car.finishedLaps);
  in.node = static_cast<std::int32_t>(car.node);
  in.rank = static_cast<std::int32_t>(car.rank);
  if (in.raceMode == core::RaceMode::TwoPlayers) {   // 0x2210C8 reads both players' cars (the two players' cars, `playerList`): the larger lap, and the node and laps done of the one further along the course (the second only when strictly further)
    const std::uint32_t secondRef = race.playerList[1];
    if (secondRef == 0 || poolIndexOfRef(secondRef) >= state.cars.size()) throw SimFault("start signal: the two-player race's second player has no car of the pool");
    const Car& second = state.cars[poolIndexOfRef(secondRef)];
    const Car& ahead = car.segmentKey < second.segmentKey ? second : car;
    in.lap = static_cast<std::int32_t>(std::max(car.lap, second.lap));
    in.finishedLaps = static_cast<std::int32_t>(ahead.finishedLaps);
    in.node = static_cast<std::int32_t>(ahead.node);
  }
  return in;
}

namespace {

// The modes the start sign's logic runs in (0x2210C8 skips the mode word below 0, 3 and from 7 on: the two-player race runs it, over both players' cars).
bool signRunsIn(core::RaceMode mode) {
  switch (mode) {
    case core::RaceMode::GrandPrix:
    case core::RaceMode::Duel:
    case core::RaceMode::TimeAttack:
    case core::RaceMode::NinetyNineTrial:
    case core::RaceMode::PacMan:
    case core::RaceMode::TwoPlayers: return true;
    case core::RaceMode::FreeRun:
    case core::RaceMode::Demo: return false;
  }
  return false;
}

}  // namespace

void stepStartSignal(StartSignal& s, const StartSignalInput& in) {
  const bool runs = signRunsIn(in.raceMode);
  std::int32_t message = s.message;
  if (!runs) {
    s.light = kYellow;
    s.sign = -1;
    s.greenFade = 0;
    s.redFade = 0;
    message = -1;
  } else {
    std::int32_t seconds = 0;   // the countdown's second, 0 to 2, 3 and above once it is over; below 0 before it
    if (in.gameMode == 0) {
      seconds = -1;
      s.redFade = kFadeFull;
      s.light = kRed;
      s.blink = 0;
      s.greenFade = 0;
      s.message = -1;
      s.sign = -1;
    } else if (in.gameMode == 2) {
      s.greenFade = kFadeFull;
      s.light = kGreen;
      seconds = 3;
      s.sign = -1;
      s.redFade = 0;
      s.blink = 0;
    } else {
      if (s.light == kRed && 2 < (in.clock + 13) / kTicksPerSecond - kCountdownSeconds) s.light = kGreen;
      seconds = in.clock / kTicksPerSecond - kCountdownSeconds;
    }
    if (seconds < 0) {
      s.light = kRed;
      s.sign = -1;
      s.message = -1;
      message = -1;
    } else {
      message = seconds + kBoardFirst;
      if (2 < seconds) {
        roadside(s, in);
        message = s.message;   // the roadside logic owns the board's id from the countdown's end
      }
    }
  }
  s.message = message;
  s.redFade = fadeOf(s.redFade, s.light == kRed);
  s.greenFade = fadeOf(s.greenFade, s.light == kGreen);
  if (s.light == kYellow) {
    ++s.blink;
    s.yellowFade = yellowBlink(s.blink);
  } else {
    s.yellowFade = 0;
  }
  ++s.counter;   // 0x221528 adds one after the call (the draw of the tick, 0x221898, follows and reads the sum)
}

}  // namespace kamata::sim
