#pragma once
// The HUD driver of the race frame, without its drawing (K3 R5, docs/behaviour/hud.md): `0x218060` as far as it decides numbers. Per player it says what the HUD
// shows (the shown speed, the revs, the gear, the place and the time slots, as the calls the original makes to put them in its two records of RAM), says which
// sign the frame draws and moves the state that sign keeps: the sign's own timer is the race's (`Race::signTimers`, first decremented here), and the ticks the
// time-limit sign has been up (`Race::hudHold`) gate that decrement, so both are State and this runs in the race's tick (`stepRaceAfterTree`). The calls are
// appended to `Events::hud` in the original's order; the view layer keeps the records they fill.
//
// The signs' voice starts (`0x2963F0`, `0x2A0440`, K4 Q6, docs/behaviour/start-countdown-sound.md 3.1) are the callee's: the driver says where a sign's voice starts and with which pan
// (`HudCallees::startSignVoice`); the sound state is the binding's.
//
// Not here: the pad's rumble the driver also feeds (`0x2573E0`, `0x257320`, the pad record's counter at +0x8E), which is output for the host (K4/K5), and the
// drawing of the two-player race's timer panel (mode 6, `0x217E78`, K6 M4: it writes no state, so the driver only makes the calls for both players). Slot 0 of a record (the best lap, which the rules write: `0x214D30`) is not a call of this driver: it is
// `Race::bestLap` at all times (docs/behaviour/hud.md 2).
#include <algorithm>
#include <concepts>
#include <cstdint>
#include <vector>

#include "core/convert.h"
#include "core/race_mode.h"
#include "sim/bound_support.h"
#include "sim/events.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/rules_view.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"

namespace kamata::sim {

// The pan the signs' voices start with: the lap and gain signs' (0x2963F0's fourth argument), the section sign's, and the time sign's (0x2A0440 passes the middle).
inline constexpr std::int32_t kVoiceLapSign = 0x60, kVoiceSectionSign = 0x50, kVoiceTimeSign = 0x40;

// What the driver calls outside itself: the start of the voice a sign makes (group 6 of the sound bank; the callee knows the group, the level and the handle).
template <class C>
concept HudCallees = requires(C& callees, std::int32_t pan) { callees.startSignVoice(pan); };

// The most lap-time rows the HUD lists: the lap in progress and the four before it (docs/behaviour/hud.md 2). The view's `kHudLapRows` equals it (checked in `host/view_adapter.cpp`).
inline constexpr std::int32_t kHudMaxLapRows = 5;

// The number of lap rows the HUD shows for a race of `lapThreshold` laps (hub +0x30, made by 0x213C18: the laps, at most 5, never negative).
[[nodiscard]] std::int32_t hudLapRowCount(std::int32_t lapThreshold);

namespace hud_detail {

constexpr std::int32_t kTimeSignCap = 0xF0;      // the time sign's animation stops counting here
constexpr std::int32_t kTimeSignLimit = 0xE11;   // the time sign is shown while the limit word is under this
constexpr std::int32_t kLapRowsBefore = kHudMaxLapRows;   // rows listed before the lap in progress (the lap in progress is the last of them)
constexpr std::int32_t kCountdownExtra = 999;    // what a checkpoint race adds to the time left before it shows it

const Car& firstPlayer(const SimState& state);
void feedLapRows(const Race& race, const Car& car, std::int32_t player, std::vector<HudEvent>& out);

// What the sign of the Grand Prix and the 99 Trial asks for, and the counters it moves; returns whether a sign is up.
template <HudCallees C>
bool signOfRace(Race& race, const Car& first, std::size_t player, std::vector<HudEvent>& out, C& callees) {
  bool up = false;
  if (race.hudHold[player] == 0) {
    if (race.signTimers[kSignTarget] < 1) {
      if (race.signTimers[kSignHold] > 0) {
        out.push_back(hud_call::Banner{kBannerGain, -race.signTimers[kSignRaise], kSignTicks - race.signTimers[kSignHold]});
        if (race.signTimers[kSignHold] == kSignTicks) {
          callees.startSignVoice(kVoiceLapSign);
          --race.signTimers[kSignHold];
        }
        up = true;
      }
    } else {
      if (first.lap == 1 && first.standing == 0 && raceModeOf(race) == core::RaceMode::GrandPrix) {
        out.push_back(hud_call::Banner{kBannerFirstLap, 0, kSignTicks - race.signTimers[kSignTarget]});
      } else {
        out.push_back(hud_call::Banner{kBannerLap, race.signTimers[kSignShown], kSignTicks - race.signTimers[kSignTarget]});
      }
      if (race.signTimers[kSignTarget] == kSignTicks) {
        callees.startSignVoice(kVoiceLapSign);
        --race.signTimers[kSignTarget];
      }
      up = true;
    }
  }
  return up;
}

// The section sign (the time attack): the time of the section just done, with its own timer and voice. Returns whether it is up.
template <HudCallees C>
bool sectionSign(Race& race, const Car& first, std::vector<HudEvent>& out, C& callees) {
  if (race.signTimers[kSignTarget] <= 0) return false;
  const std::int32_t section = (static_cast<std::int32_t>(first.standing) + 2) % 3;
  out.push_back(hud_call::Banner{kBannerSection, race.sectionSpans[static_cast<std::size_t>(section)], kSignTicks - race.signTimers[kSignTarget]});
  if (race.signTimers[kSignTarget] == kSignTicks) {
    callees.startSignVoice(kVoiceSectionSign);
    --race.signTimers[kSignTarget];
  }
  return true;
}

// The time sign (the time left, `Race::timeShown`) with its animation counter: asks for it unless another sign is up; zeroes the counter when nothing is.
// Returns whether a sign is up. `counter` is the player's `hudHold`; the race of the menu stops the time sign in a checkpoint race, the other modes do not.
template <HudCallees C>
bool timeSign(const Race& race, std::int32_t& counter, bool signUp, bool checkpointStops, std::vector<HudEvent>& out, C& callees) {
  if (race.timeLimit < kTimeSignLimit && !(checkpointStops && race.checkpointRace != 0)) {
    if (signUp) return true;
    if (counter == 0) callees.startSignVoice(kVoiceTimeSign);
    const std::int32_t step = std::min(counter, kTimeSignCap);
    ++counter;
    out.push_back(hud_call::Banner{kBannerTime, race.timeLimit == 0 ? 0 : race.timeShown, step});
    return true;
  }
  if (!signUp) counter = 0;
  return signUp;
}

}  // namespace hud_detail

// The driver for the tick that ended: after the rules and the flow, as the frame handler 0x212748 calls it (`data` holds the car's body: the gearbox's manual word). Throws SimFault for what is refused (more
// players than the mode has HUDs for, a lap row beyond the lap table).
template <HudCallees C>
void stepHud(SimState& state, const SimData& data, Events& events, C& callees) {
  Race& race = state.race;
  if (race.gameMode <= 0) return;
  const std::int32_t players = raceModeOf(race) == core::RaceMode::TwoPlayers ? 2 : 1;   // only the two-player race has a second HUD (its timer panel `0x217E78(p)` is draw only: it writes no state, K6 M2)
  if (race.playerCount < 0 || race.playerCount > players) bound::fail("the HUD driver", "more players than the race's mode has HUDs for");
  if (race.gameMode >= kModeFinished && race.timeLimit == 0) events.hud.push_back(hud_call::Results{race.worldCount});

  bool signUp = false;
  for (std::size_t player = 0; player < static_cast<std::size_t>(race.playerCount); ++player) {
    const Car& car = bound::poolCar(state, race.playerList[player]);
    const std::int32_t number = static_cast<std::int32_t>(player);
    events.hud.push_back(hud_call::Dynamics{number, core::softFloatToInt32(car.outputRevs), core::softFloatToInt32(car.speedPerHour), static_cast<std::int32_t>(car.gear),
         static_cast<std::int32_t>(bound::poolBody(data, race.playerList[player]).manual)});
    events.hud.push_back(hud_call::Place{number, static_cast<std::int32_t>(car.rank) + 1});
    if (static_cast<std::int32_t>(car.lap) >= 0) {
      events.hud.push_back(hud_call::Slot{number, kSlotTotal, race.lapSums[player]});
      if (race.gameMode < kModeResults) hud_detail::feedLapRows(race, car, number, events.hud);
    }
    if (raceModeOf(race) != core::RaceMode::FreeRun && race.timeLimit > 0) events.hud.push_back(hud_call::Message{number});

    const Car& first = hud_detail::firstPlayer(state);
    switch (raceModeOf(race)) {
      case core::RaceMode::GrandPrix:
      case core::RaceMode::NinetyNineTrial:
        signUp = hud_detail::signOfRace(race, first, player, events.hud, callees);
        signUp = hud_detail::timeSign(race, race.hudHold[player], signUp, true, events.hud, callees);
        if (race.checkpointRace != 0) events.hud.push_back(hud_call::Slot{0, kSlotCountdown, race.timeShown + hud_detail::kCountdownExtra});
        break;
      case core::RaceMode::TimeAttack:
        if (hud_detail::sectionSign(race, first, events.hud, callees)) signUp = true;
        [[fallthrough]];
      case core::RaceMode::Duel:
      case core::RaceMode::PacMan:
        signUp = hud_detail::timeSign(race, race.hudHold[0], signUp, false, events.hud, callees);
        break;
      case core::RaceMode::FreeRun:
      case core::RaceMode::TwoPlayers:  // the timer panel `0x217E78(p)` shows the time limit and writes no state and no sign (D1096)
      case core::RaceMode::Demo: break;  // no signs
    }
    events.hud.push_back(hud_call::Player{number});
  }
}

}  // namespace kamata::sim
