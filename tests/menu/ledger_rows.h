// GENERATED from docs/status/k8/ledger-screens.md on 2026-11-14 (K8 U0d): the rows of the ledger that are screens, with their key. The registry test compares the registry with this list; the ledger is not read at run time.
// A row added to the ledger is added here by hand, and a registry row with it. Rows the ledger marks "folded" (R3, R5, R6, R7, S-ENGINE: pages of other screens, K8 gate) have no registry row and are not listed.
#pragma once
#include <cstdint>

#include "ui/menu/machine/menu_screen.h"

namespace kamata::menutest {

struct LedgerRow {
  const char* id;
  const char* name;
  kamata::ui::menu::ScreenKind kind;
  std::uint8_t group;
  std::uint8_t screen;
  std::uint16_t sub;
};

inline constexpr LedgerRow kLedgerRows[] = {
    {"04", "main_menu", kamata::ui::menu::ScreenKind::Dispatcher, 2, 4, 0},
    {"05", "options_menu", kamata::ui::menu::ScreenKind::Dispatcher, 2, 5, 0},
    {"06", "controller1_setup", kamata::ui::menu::ScreenKind::Dispatcher, 2, 6, 0},
    {"07", "controller2_setup", kamata::ui::menu::ScreenKind::Dispatcher, 2, 7, 0},
    {"08", "sound_setup", kamata::ui::menu::ScreenKind::Dispatcher, 2, 8, 0},
    {"09", "screen_position", kamata::ui::menu::ScreenKind::Dispatcher, 2, 9, 0},
    {"0A", "brightness", kamata::ui::menu::ScreenKind::Dispatcher, 2, 10, 0},
    {"0B", "music_player", kamata::ui::menu::ScreenKind::Dispatcher, 2, 11, 0},
    {"0C", "load_game", kamata::ui::menu::ScreenKind::Dispatcher, 2, 12, 0},
    {"0D", "vs_entry", kamata::ui::menu::ScreenKind::Dispatcher, 2, 13, 0},
    {"11", "new_entry_load", kamata::ui::menu::ScreenKind::Dispatcher, 3, 17, 0},
    {"12", "new_entry_difficulty", kamata::ui::menu::ScreenKind::Dispatcher, 3, 18, 0},
    {"13", "new_entry_names", kamata::ui::menu::ScreenKind::Dispatcher, 3, 19, 0},
    {"14", "status_report", kamata::ui::menu::ScreenKind::Dispatcher, 3, 20, 0},
    {"15", "mode_carousel", kamata::ui::menu::ScreenKind::Dispatcher, 3, 21, 0},
    {"16", "factory", kamata::ui::menu::ScreenKind::Dispatcher, 3, 22, 0},
    {"17", "garage", kamata::ui::menu::ScreenKind::Dispatcher, 3, 23, 0},
    {"18", "records_report", kamata::ui::menu::ScreenKind::Dispatcher, 3, 24, 0},
    {"19", "memory_card", kamata::ui::menu::ScreenKind::Dispatcher, 3, 25, 0},
    {"1A", "race_mode_list", kamata::ui::menu::ScreenKind::Dispatcher, 4, 26, 0},
    {"1B", "runner_grand_prix", kamata::ui::menu::ScreenKind::Dispatcher, 5, 27, 0},
    {"1C", "runner_duel", kamata::ui::menu::ScreenKind::Dispatcher, 5, 28, 0},
    {"1D", "runner_time_attack", kamata::ui::menu::ScreenKind::Dispatcher, 5, 29, 0},
    {"1E", "mode_slot_empty", kamata::ui::menu::ScreenKind::Dispatcher, 5, 30, 0},
    {"1F", "runner_free_run", kamata::ui::menu::ScreenKind::Dispatcher, 5, 31, 0},
    {"20", "runner_99_trial", kamata::ui::menu::ScreenKind::Dispatcher, 5, 32, 0},
    {"21", "runner_eat_it", kamata::ui::menu::ScreenKind::Dispatcher, 5, 33, 0},
    {"VS00", "vs_state_00", kamata::ui::menu::ScreenKind::VsState, 2, 13, 0},
    {"VS01", "vs_state_01", kamata::ui::menu::ScreenKind::VsState, 2, 13, 1},
    {"VS02", "vs_state_02", kamata::ui::menu::ScreenKind::VsState, 2, 13, 2},
    {"VS03", "vs_state_03", kamata::ui::menu::ScreenKind::VsState, 2, 13, 3},
    {"VS04", "vs_state_04", kamata::ui::menu::ScreenKind::VsState, 2, 13, 4},
    {"VS05", "vs_state_05", kamata::ui::menu::ScreenKind::VsState, 2, 13, 5},
    {"VS06", "vs_state_06", kamata::ui::menu::ScreenKind::VsState, 2, 13, 6},
    {"VS07", "vs_state_07", kamata::ui::menu::ScreenKind::VsState, 2, 13, 7},
    {"VS08", "vs_state_08", kamata::ui::menu::ScreenKind::VsState, 2, 13, 8},
    {"VS09", "vs_state_09", kamata::ui::menu::ScreenKind::VsState, 2, 13, 9},
    {"VS10", "vs_state_10", kamata::ui::menu::ScreenKind::VsState, 2, 13, 10},
    {"VS11", "vs_state_11", kamata::ui::menu::ScreenKind::VsState, 2, 13, 11},
    {"VS12", "vs_state_12", kamata::ui::menu::ScreenKind::VsState, 2, 13, 12},
    {"VS13", "vs_state_13", kamata::ui::menu::ScreenKind::VsState, 2, 13, 13},
    {"S-CAR", "select_car", kamata::ui::menu::ScreenKind::SubScreen, 255, 255, 0},
    {"S-CLASS", "select_class_round", kamata::ui::menu::ScreenKind::SubScreen, 255, 255, 0},
    {"S-COURSE", "select_course", kamata::ui::menu::ScreenKind::SubScreen, 255, 255, 0},
    {"S-DUEL", "duel_pairing", kamata::ui::menu::ScreenKind::SubScreen, 255, 255, 0},
    {"S-99", "trial99_champion", kamata::ui::menu::ScreenKind::SubScreen, 255, 255, 0},
    {"S-RANK", "rankings", kamata::ui::menu::ScreenKind::SubScreen, 255, 255, 0},
    {"P0", "pause_game", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"R0", "results_dispatch", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"R1", "results_gp_round", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"R2", "results_gp_standings", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"R4", "results_duel", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"R8", "results_trial99", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"R9", "results_eat_it", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"R10", "results_two_players", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"RP", "replay_offer", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
    {"E0", "ending_setup", kamata::ui::menu::ScreenKind::Ending, 255, 255, 0},
    {"E1", "ending_credits", kamata::ui::menu::ScreenKind::Ending, 255, 255, 0},
    {"MP", "music_room", kamata::ui::menu::ScreenKind::RaceSide, 255, 255, 0},
};

// The ledger rows that are not screens: the mode handlers of list 5 (the loader, the menu tick = `stepMenu`, the title wait ported in ui/title) and what each is.
inline constexpr const char* kLedgerHandlers[] = {
    "H0",   // menu entry and resource load
    "H1",   // menu tick
    "H2",   // title and attract wait
};

}  // namespace kamata::menutest
