#pragma once
// The "Now Loading" screen's constants from the words the loader read of the executable (docs/behaviour/loading-screen.md 3): the one place that knows both the assets
// layer's words and the ui layer's constants, so neither includes the other.
#include "assets/loading_art.h"
#include "ui/loading/loading_constants.h"

namespace kamata::host {

// The game's ticks before the flow's first (the boot's: records 1 to 27; the logo's first tick is the record 28 [measured, `host_attract_timeline`]): the game's tick number of a call is the flow's tick plus these.
inline constexpr std::uint32_t kGameTicksBeforeFlow = 28;

// The ticks of the wait before the cinematic (the title's Attract turn, state 2 of `0x24EBB8`): the animation's counters 1 to 19 [measured: the oracle's records 12742 to 12760, frames `sd-title-cine`, loading-screen.md 1.5].
inline constexpr std::uint32_t kCinematicWaitTicks = 19;

// The ticks of the wait for the player's race (ours, D1045): the animation's counters 1 to this, then the black tick; a load that is not done by then holds the black tick. About what the race's load takes on this machine at 60 ticks a second.
inline constexpr std::uint32_t kPlayerWaitTicks = 180;

inline ui::LoadingConstants loadingConstantsOf(const assets::LoadingWords& words) {
  ui::LoadingConstants constants;
  static_assert(assets::kLoadingPieces == ui::kLoadingPieceCount && assets::kLoadingCurveRows == ui::kLoadingCurveRows);
  for (std::size_t i = 0; i < constants.pieces.size(); ++i) {
    const assets::LoadingPieceWords& piece = words.pieces[i];
    constants.pieces[i] = {piece.u, piece.v, piece.width, piece.height, piece.anchorX, piece.anchorY, piece.centreX, piece.centreY, piece.threshold};
  }
  constants.curve = words.curve;
  constants.scaleStep = words.scaleStep;
  constants.scaleBase = words.scaleBase;
  constants.growStep = words.growStep;
  return constants;
}

}  // namespace kamata::host
