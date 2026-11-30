#pragma once
// The pause of the playable race (docs/behaviour/race-flow.md 1): how it begins at the end of an ordinary tick (0x212748 after 0x221528), and what a paused tick does with the menu's result.
// The menu itself (0x25CCC0: its drawing, its cursor, its options screen, its sounds) is the host's; what it returns to the handler is `PauseChoice`:
//   None    the menu is up (its result codes 6 to 9, 16 and 26: the handler clears the pads' channels and sets their vibration to the menu's level),
//   Resume  code 0: `modeWait` 30, the pause word 0, the ramps unmuted,
//   Retire  code 2: the exit word 0x20000, the end of the race (0x2144C0) and the leave (0x212C70) in this tick,
//   Quit    code 4: the end of the race once (the pause word 1 to 2), then the exit word 0x50001 and the leave.
// A paused tick runs nothing of the race (not the tree, the rules, the particles, the recording or the mode machine); the HUD driver, the countdown's routine and the end's checks run as
// in any tick (race_step.cpp). Not ported: the sound driver's `0x29A230`/`0x299F18` of
// the quit choice and the flag byte 0x1E37441 that 0x29F2A8 sets (nothing reads it). Roles are assumed from the arithmetic. The music of the sound page and of the resume that follows it (`SoundPage`, a resume that carries the music word) is `race_step_detail.h` `stepPauseMusic`.
#include <array>
#include <cstdint>
#include <span>

#include "core/race_mode.h"
#include "sim/pad_input.h"
#include "sim/pad_sample.h"
#include "sim/pause_choice.h"
#include "sim/pad_record.h"
#include "sim/race_end_stage.h"
#include "sim/race_flow_stage.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"
#include "sim/rules_view.h"
#include "sim/sound_record.h"

namespace kamata::sim {

inline constexpr std::int32_t kPauseCooldown = 0x1E;      // the wait word after a pause begins and after it ends: no new pause for 30 ticks
inline constexpr std::size_t kPauseMutedRamps = 3;        // 0x29F2A8 mutes the ramps 0 to 2 (a new sound on them starts muted)
inline constexpr std::int32_t kPausedTicksWrap = 0x7FFFFFF0;
inline constexpr std::uint8_t kPausedMenuStrength = 0xF;  // 0x20F770(p, 0, 0xF): the pads' vibration while the menu is up
// (`Race::padsHeld` is the pause word under the game's name: the pads' held-by-the-menu word.)
inline constexpr std::uint32_t kPauseMenuUp = 1, kPauseQuit = 2;  // the pause word: 0 racing, 1 the menu is up, 2 after the quit choice's 0x2144C0

// The pause menu's result the host gives while it has no menu of its own (K5-A; the game's pause, `GamePause`, adds retire and quit): a new press of Start by player 0 is "decide" on
// the menu's first item, which is Continue (that is how `k5-pause-a` resumed: pad +0x44 = pressed & 0x840). A press is Start down in this tick's sample and not in the pad record, which
// still holds the tick before's buttons. Derived from the pad sample alone, so a replay of the samples reproduces the pause.
// **This is the host's rule (ours), not the game's**, and it lives here because it reads two of the simulation's own records (`Race::padsHeld`, the pause word, and the pad record's buttons of the tick before) that `src/host` would
// otherwise have to reach into; it keeps no state, and `host::pauseChoiceOfTick` is its one caller. Moving it to the host would not change a hash.
inline PauseChoice pauseChoiceFromPads(const Race& race, const std::array<Pad, kPadCount>& pads, const PadSamples& samples) {
  if (!raceIsPaused(race)) return PauseChoice::None;
  const bool down = (samples[0].buttons & kPadStartButton) != 0, before = (pads[0].buttons & kPadStartButton) != 0;
  return samples[0].present && down && !before ? PauseChoice::Resume : PauseChoice::None;
}

// Who pressed Start in this tick, from the pads the pad step presented: player 0, and in the two-player race player 1 (who wins when both). -1: nobody.
inline std::int32_t pauseStarter(const Race& race, const std::array<Pad, kPadCount>& pads) {
  std::int32_t starter = (pads[0].pressedButtons & kPadStartButton) != 0 ? 0 : -1;
  if (raceModeOf(race) == core::RaceMode::TwoPlayers && (pads[1].pressedButtons & kPadStartButton) != 0) starter = 1;
  return starter;
}

// The end of an ordinary tick (0x212748): a pause begins when a player pressed Start, in the countdown, the start or the race (modes 1 to 3) and with the wait word below 1.
inline bool pauseBegins(const Race& race, std::int32_t starter) {
  const bool pausableMode = race.gameMode >= kModeCountdown && race.gameMode <= kModeRacing;  // 0x212748: `mode - 1 < 3`
  return starter >= 0 && pausableMode && race.modeWait < 1;
}

inline void setRampsMuted(std::span<SoundRamp> ramps, std::uint8_t muted) {
  for (std::size_t r = 0; r < kPauseMutedRamps && r < ramps.size(); ++r) ramps[r].mutes = muted;
}

// 0x29F2A8 and the entry's words.
inline void beginPause(Race& race, std::span<SoundRamp> ramps, std::int32_t player) {
  race.padsHeld = kPauseMenuUp;
  race.pauser = player;
  race.modeWait = kPauseCooldown;
  race.pausedTicks = 0;
  race.musicPause = 0;   // 0x1DC0B78: the pause's music word starts over with the pause (the handler's entry)
  setRampsMuted(ramps, 1);
}

// The menu is up and nothing is chosen: 0x20F538 clears the pads' channels, and each player's pad gets its output enabled with the menu's strength and kind 0 (0x20F770).
inline void holdMenuOpen(const Race& race, std::array<Pad, kPadCount>& pads) {
  for (Pad& pad : pads) clearPadChannel(pad);
  for (std::int32_t p = 0; p < race.playerCount && static_cast<std::size_t>(p) < pads.size(); ++p) {
    Pad& pad = pads[static_cast<std::size_t>(p)];
    pad.outputEnabled = 1;
    pad.outputStrength = kPausedMenuStrength;
    pad.outputKind = 0;
  }
}

// What a paused tick does with the menu's result. Retire and Quit end the race in this tick: the leave (0x212C70) is made here (`left`). Every choice counts the pause's ticks.
template <RulesCallees C>
void stepPausedMenu(Race& race, std::array<Pad, kPadCount>& pads, std::span<SoundRamp> ramps, PauseChoice choice, C& callees, std::uint32_t& left) {
  switch (choice) {
    case PauseChoice::None:
    case PauseChoice::SoundPage: holdMenuOpen(race, pads); break;   // (the sound page: case 16 falls through to the default, the pads' clear and output)
    case PauseChoice::Resume:
      race.modeWait = kPauseCooldown;
      race.padsHeld = 0;
      setRampsMuted(ramps, 0);
      break;
    case PauseChoice::Retire:
      callees.setExitCode(kExitRetire);
      stepFinish(race, callees);
      leaveRace(pads, left);
      break;
    case PauseChoice::Quit:
      if (race.padsHeld == kPauseMenuUp) {
        stepFinish(race, callees);
        race.padsHeld = kPauseQuit;
      }
      callees.setExitCode(kExitQuit);
      leaveRace(pads, left);
      break;
  }
  race.pausedTicks += 1;
  if (race.pausedTicks > kPausedTicksWrap) race.pausedTicks = 1;
}

}  // namespace kamata::sim
