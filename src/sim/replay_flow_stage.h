#pragma once
// The replay handler's own flow (0x2162A8, K6 M3a): a fade in, the playback, a fade out and the end, which hands the game back to the results. Its two words are the handler's, not the hub's
// (0x1DD253C the phase, 0x1DD2540 the fade's counter), so they are the replay's record beside the state (`ReplayPlayer` below, held by `ReplayRun`, replay_step.h), not `SimState`.
// The fade the handler draws (`replayFade`) and its calls on the sound (the fade-out's ramps, the end of the sound at the counter's 10: `replaySoundCalls`, replay_sound_stage.h) are K8 RP's.
#include <array>
#include <cstdint>

#include "sim/intro_fade.h"
#include "sim/rules_view.h"

namespace kamata::sim {

inline constexpr std::int32_t kReplayFadingIn = 0, kReplayPlaying = 1, kReplayFadingOut = 2, kReplayOver = 3;
inline constexpr std::int32_t kReplayFadeTicks = 0x78;           // the fade's length in ticks (0x1DD2540 is set to it)
inline constexpr std::int32_t kReplayEndingTicks = 0x79;         // the recording's last 120 ticks fade out before its limit (0x2162A8: `limit - position < 0x79`)

// The handler's two words.
struct ReplayPlayer {
  std::int32_t phase = kReplayFadingIn;   // 0x1DD253C
  std::int32_t fade = 0;                   // 0x1DD2540
  bool blackIn = false;                    // 0x1DD2548: the fade in is from black (the results' REPLAY outside a Grand Prix), else from white (`startReplay`)
};

// The colour `0x216408` fills the screen with (at 0x80) and `0x216620` fades in from: black for the results' REPLAY choice (0x1DD2544) outside a Grand Prix (the race mode 0x1DBFCE0), white otherwise
// (the analysis replay after a finish, and every replay of a Grand Prix).
inline std::array<std::uint8_t, 3> replayFadeColour(const ReplayPlayer& player) {
  return player.blackIn ? std::array<std::uint8_t, 3>{0, 0, 0} : std::array<std::uint8_t, 3>{255, 255, 255};
}

// `0x216620`'s fill, drawn from the handler's words before its phase step (0x2162A8): the fade in from the start's colour while the phase is 0, the fade out to black while it is 2, none otherwise.
inline IntroFade replayFade(const ReplayPlayer& player) {
  if (player.phase == kReplayFadingIn) return handlerFadeIn(replayFadeColour(player), player.fade);
  if (player.phase == kReplayFadingOut) return handlerFadeOut(player.fade);
  return {};
}

// What the step reads: the game's phase word (`gameMode`, 0x1DC0140: a replay that reaches the race's end, beyond the racing mode, fades out), the recording's limit and the playback's position
// (0x1DC0BE8, 0x1DC0BEC) and the player's Start press (`0x3683A0 & 0x800`).
struct ReplayFlowInputs {
  std::int32_t gameMode;
  std::int32_t recordingLimit;
  std::int32_t playbackFrame;
  bool startPressed;
};

// 0x2162A8: one tick of the handler's phase. Returns the phase after it.
inline std::int32_t stepReplayFlow(ReplayPlayer& player, const ReplayFlowInputs& in) {
  if (player.fade > 0) --player.fade;
  switch (player.phase) {
    case kReplayPlaying:
      if (in.gameMode > kModeRacing || in.startPressed || in.recordingLimit - in.playbackFrame < kReplayEndingTicks) {
        player.phase = kReplayFadingOut;
        player.fade = kReplayFadeTicks;
      }
      break;
    case kReplayFadingIn:
      if (player.fade < 1) {
        player.phase = kReplayPlaying;
        player.fade = 0;
      }
      break;
    case kReplayFadingOut:
      if (player.fade < 1) {
        player.fade = 0;
        player.phase = kReplayOver;
      }
      break;
    default: break;
  }
  return player.phase;
}

}  // namespace kamata::sim
