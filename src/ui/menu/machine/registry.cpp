#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/screens/main_menu/main_menu.h"
#include "ui/menu/screens/options_menu/options_menu.h"
#include "ui/menu/screens/controller1_setup/controller1_setup.h"
#include "ui/menu/screens/controller2_setup/controller2_setup.h"
#include "ui/menu/screens/sound_setup/sound_setup.h"
#include "ui/menu/screens/screen_position/screen_position.h"
#include "ui/menu/screens/brightness/brightness.h"
#include "ui/menu/screens/music_player/music_player.h"
#include "ui/menu/screens/load_game/load_game.h"
#include "ui/menu/screens/vs_entry/vs_entry.h"
#include "ui/menu/screens/new_entry_load/new_entry_load.h"
#include "ui/menu/screens/new_entry_difficulty/new_entry_difficulty.h"
#include "ui/menu/screens/new_entry_names/new_entry_names.h"
#include "ui/menu/screens/status_report/status_report.h"
#include "ui/menu/screens/mode_carousel/mode_carousel.h"
#include "ui/menu/screens/factory/factory.h"
#include "ui/menu/screens/garage/garage.h"
#include "ui/menu/screens/records_report/records_report.h"
#include "ui/menu/screens/memory_card/memory_card.h"
#include "ui/menu/screens/race_mode_list/race_mode_list.h"
#include "ui/menu/screens/runner_grand_prix/runner_grand_prix.h"
#include "ui/menu/screens/runner_duel/runner_duel.h"
#include "ui/menu/screens/runner_time_attack/runner_time_attack.h"
#include "ui/menu/screens/mode_slot_empty/mode_slot_empty.h"
#include "ui/menu/screens/runner_free_run/runner_free_run.h"
#include "ui/menu/screens/runner_99_trial/runner_99_trial.h"
#include "ui/menu/screens/runner_eat_it/runner_eat_it.h"
#include "ui/menu/screens/vs_state_00/vs_state_00.h"
#include "ui/menu/screens/vs_state_01/vs_state_01.h"
#include "ui/menu/screens/vs_state_02/vs_state_02.h"
#include "ui/menu/screens/vs_state_03/vs_state_03.h"
#include "ui/menu/screens/vs_state_04/vs_state_04.h"
#include "ui/menu/screens/vs_state_05/vs_state_05.h"
#include "ui/menu/screens/vs_state_06/vs_state_06.h"
#include "ui/menu/screens/vs_state_07/vs_state_07.h"
#include "ui/menu/screens/vs_state_08/vs_state_08.h"
#include "ui/menu/screens/vs_state_09/vs_state_09.h"
#include "ui/menu/screens/vs_state_10/vs_state_10.h"
#include "ui/menu/screens/vs_state_11/vs_state_11.h"
#include "ui/menu/screens/vs_state_12/vs_state_12.h"
#include "ui/menu/screens/vs_state_13/vs_state_13.h"
#include "ui/menu/screens/select_car/select_car.h"
#include "ui/menu/screens/select_class_round/select_class_round.h"
#include "ui/menu/screens/select_course/select_course.h"
#include "ui/menu/screens/duel_pairing/duel_pairing.h"
#include "ui/menu/screens/trial99_champion/trial99_champion.h"
#include "ui/menu/screens/rankings/rankings.h"
#include "ui/menu/screens/pause_game/pause_game.h"
#include "ui/menu/screens/results_dispatch/results_dispatch.h"
#include "ui/menu/screens/results_gp_round/results_gp_round.h"
#include "ui/menu/screens/results_gp_standings/results_gp_standings.h"
#include "ui/menu/screens/results_duel/results_duel.h"
#include "ui/menu/screens/results_trial99/results_trial99.h"
#include "ui/menu/screens/results_eat_it/results_eat_it.h"
#include "ui/menu/screens/results_two_players/results_two_players.h"
#include "ui/menu/screens/replay_offer/replay_offer.h"
#include "ui/menu/screens/ending_setup/ending_setup.h"
#include "ui/menu/screens/ending_credits/ending_credits.h"
#include "ui/menu/screens/music_room/music_room.h"

namespace kamata::ui::menu {

namespace {

// One row per screen of the ledger (docs/status/k8/ledger-screens.md), in a fixed order: the row is the screen's private pool in `MenuState`. Rows are added at the end, or removed when the ledger folds a row into its owner (the pool index shift is unobservable: a removed pool was unused, and `hashMenuState` is only compared relatively).
// {group, screen, step, kind, name, sub, entryPrelude}: a dispatcher screen is found by (group, screen); the others by name (see docs/status/k8/u0d.md).
constexpr ScreenEntry kRegistry[] = {
    {2, 4, stepMainMenu, ScreenKind::Dispatcher, "main_menu", 0},
    {2, 5, stepOptionsMenu, ScreenKind::Dispatcher, "options_menu", 0},
    {2, 6, stepController1Setup, ScreenKind::Dispatcher, "controller1_setup", 0},
    {2, 7, stepController2Setup, ScreenKind::Dispatcher, "controller2_setup", 0},
    {2, 8, stepSoundSetup, ScreenKind::Dispatcher, "sound_setup", 0},
    {2, 9, stepScreenPosition, ScreenKind::Dispatcher, "screen_position", 0},
    {2, 10, stepBrightness, ScreenKind::Dispatcher, "brightness", 0},
    {2, 11, stepMusicPlayer, ScreenKind::Dispatcher, "music_player", 0},
    {2, 12, stepLoadGame, ScreenKind::Dispatcher, "load_game", 0},
    {2, 13, stepVsEntry, ScreenKind::Dispatcher, "vs_entry", 0},
    {3, 17, stepNewEntryLoad, ScreenKind::Dispatcher, "new_entry_load", 0},
    {3, 18, stepNewEntryDifficulty, ScreenKind::Dispatcher, "new_entry_difficulty", 0},
    {3, 19, stepNewEntryNames, ScreenKind::Dispatcher, "new_entry_names", 0},
    {3, 20, stepStatusReport, ScreenKind::Dispatcher, "status_report", 0},
    // The carousel and the screens it enters run under the prelude 4 the status report (status_flow.cpp, case 9) or the memory card set before they enter the carousel; `MenuKit::enterScreen` leaves the word
    // alone and none of them sets its own on entry [observed: the profile strip and the information line in the oracle's W5e frames t-4900 to t-5150 (the factory's main page and number editor) and in the
    // W1 trace's race mode list (`kamatatool menu-draw --trace k8-w1-v7 --tick 1630`)]. The memory card's start uses the carousel's way in (the status report enters it under 2, and its own state 0 sets 2).
    {3, 21, stepModeCarousel, ScreenKind::Dispatcher, "mode_carousel", 0, kPreludeProfileAndHelp},
    {3, 22, stepFactory, ScreenKind::Dispatcher, "factory", 0, kPreludeProfileAndHelp},
    {3, 23, stepGarage, ScreenKind::Dispatcher, "garage", 0, kPreludeProfileAndHelp},
    {3, 24, stepRecordsReport, ScreenKind::Dispatcher, "records_report", 0, kPreludeProfileAndHelp},
    {3, 25, stepMemoryCard, ScreenKind::Dispatcher, "memory_card", 0, kPreludeProfileAndHelp},
    {4, 26, stepRaceModeList, ScreenKind::Dispatcher, "race_mode_list", 0, kPreludeProfileAndHelp},   // (from the carousel; a runner's cancel returns it under the runner's own)
    {5, 27, stepRunnerGrandPrix, ScreenKind::Dispatcher, "runner_grand_prix", 0},
    {5, 28, stepRunnerDuel, ScreenKind::Dispatcher, "runner_duel", 0},
    {5, 29, stepRunnerTimeAttack, ScreenKind::Dispatcher, "runner_time_attack", 0},
    {5, 30, stepModeSlotEmpty, ScreenKind::Dispatcher, "mode_slot_empty", 0},
    {5, 31, stepRunnerFreeRun, ScreenKind::Dispatcher, "runner_free_run", 0},
    {5, 32, stepRunner99Trial, ScreenKind::Dispatcher, "runner_99_trial", 0},
    {5, 33, stepRunnerEatIt, ScreenKind::Dispatcher, "runner_eat_it", 0},
    {2, 13, stepVsState00, ScreenKind::VsState, "vs_state_00", 0},
    {2, 13, stepVsState01, ScreenKind::VsState, "vs_state_01", 1},
    {2, 13, stepVsState02, ScreenKind::VsState, "vs_state_02", 2},
    {2, 13, stepVsState03, ScreenKind::VsState, "vs_state_03", 3},
    {2, 13, stepVsState04, ScreenKind::VsState, "vs_state_04", 4},
    {2, 13, stepVsState05, ScreenKind::VsState, "vs_state_05", 5},
    {2, 13, stepVsState06, ScreenKind::VsState, "vs_state_06", 6},
    {2, 13, stepVsState07, ScreenKind::VsState, "vs_state_07", 7},
    {2, 13, stepVsState08, ScreenKind::VsState, "vs_state_08", 8},
    {2, 13, stepVsState09, ScreenKind::VsState, "vs_state_09", 9},
    {2, 13, stepVsState10, ScreenKind::VsState, "vs_state_10", 10},
    {2, 13, stepVsState11, ScreenKind::VsState, "vs_state_11", 11},
    {2, 13, stepVsState12, ScreenKind::VsState, "vs_state_12", 12},
    {2, 13, stepVsState13, ScreenKind::VsState, "vs_state_13", 13},
    {255, 255, stepSelectCar, ScreenKind::SubScreen, "select_car", 0},
    {255, 255, stepSelectClassRound, ScreenKind::SubScreen, "select_class_round", 0},
    {255, 255, stepSelectCourse, ScreenKind::SubScreen, "select_course", 0},
    {255, 255, stepDuelPairing, ScreenKind::SubScreen, "duel_pairing", 0},
    {255, 255, stepTrial99Champion, ScreenKind::SubScreen, "trial99_champion", 0},
    {255, 255, stepRankings, ScreenKind::SubScreen, "rankings", 0},
    {255, 255, stepPauseGame, ScreenKind::RaceSide, "pause_game", 0},
    {255, 255, stepResultsDispatch, ScreenKind::RaceSide, "results_dispatch", 0},
    {255, 255, stepResultsGpRound, ScreenKind::RaceSide, "results_gp_round", 0},
    {255, 255, stepResultsGpStandings, ScreenKind::RaceSide, "results_gp_standings", 0},
    {255, 255, stepResultsDuel, ScreenKind::RaceSide, "results_duel", 0},
    {255, 255, stepResultsTrial99, ScreenKind::RaceSide, "results_trial99", 0},
    {255, 255, stepResultsEatIt, ScreenKind::RaceSide, "results_eat_it", 0},
    {255, 255, stepResultsTwoPlayers, ScreenKind::RaceSide, "results_two_players", 0},
    {255, 255, stepReplayOffer, ScreenKind::RaceSide, "replay_offer", 0},
    {255, 255, stepEndingSetup, ScreenKind::Ending, "ending_setup", 0},
    {255, 255, stepEndingCredits, ScreenKind::Ending, "ending_credits", 0},
    {255, 255, stepMusicRoomScreen, ScreenKind::RaceSide, "music_room", 0},
};

}  // namespace

std::span<const ScreenEntry> screenRegistry() { return kRegistry; }

int findScreen(std::uint32_t group, std::uint32_t screen) {
  for (std::size_t i = 0; i < std::size(kRegistry); ++i)
    if (kRegistry[i].kind == ScreenKind::Dispatcher && kRegistry[i].group == group && kRegistry[i].screen == screen) return static_cast<int>(i);
  return -1;
}

int findScreenByName(std::string_view name) {
  for (std::size_t i = 0; i < std::size(kRegistry); ++i)
    if (name == kRegistry[i].name) return static_cast<int>(i);
  return -1;
}

bool isEndingScreen(std::string_view name) {
  const int row = findScreenByName(name);
  return row >= 0 && kRegistry[static_cast<std::size_t>(row)].kind == ScreenKind::Ending;
}

}  // namespace kamata::ui::menu
