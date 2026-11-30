#pragma once
// The results' award scenes a menus' jump draws with no race (host/results_jump.h), and which jump is which scene.
#include <cstdint>
#include <optional>

#include "host/menu_jump.h"

namespace kamata::host {

enum class ResultsScene : std::uint8_t { Standings, DuelWin, DuelFifthWin, DuelLost, EatItWin, TrialHundred };

// The results scene a jump draws, or nothing for a jump that is not a results scene.
constexpr std::optional<ResultsScene> resultsSceneOf(MenuJump jump) {
  switch (jump) {
    case MenuJump::Standings: return ResultsScene::Standings;
    case MenuJump::Duel: return ResultsScene::DuelWin;
    case MenuJump::DuelFifth: return ResultsScene::DuelFifthWin;
    case MenuJump::DuelLost: return ResultsScene::DuelLost;
    case MenuJump::EatIt: return ResultsScene::EatItWin;
    case MenuJump::Trial99: return ResultsScene::TrialHundred;
    case MenuJump::TurntableCar:
    case MenuJump::TurntableEngine: return std::nullopt;
  }
  return std::nullopt;
}

}  // namespace kamata::host
