#pragma once
// What the game's menus are made of in the flow (`MenuFlowScreen`, `GameResults`, `GamePause`, `GameReplayOverlay`): the menus' data and career the run read, lent to the screens. Everything outlives the flow.
#include <cstdint>
#include <string>
#include <vector>

#include "career/record.h"
#include "career/save_store.h"
#include "host/sound_assets.h"
#include "load/entry_reader.h"

namespace kamata::host {

class MenuCarGate;
class MenuLayers;
class MenuSound;
class MenuTables;
class MenuTextBank;
struct TurntableFrames;

// The game's menus in the flow (K8 H0; the flow's own since fast boot C): what `MenuFlowScreen` is made of. With races it has the game's results (`GameResults`, K8 H4), the race's pause (`GamePause`, K8 H3)
// and the Replay's overlay, over the race-side layers (`pauseLayers`); the races it loads are the player's (`races`).
struct MenuParts {
  const MenuTables& tables;
  MenuLayers& layers;
  MenuLayers& pauseLayers;                   // K8 H3: the race-side screens' own conversion (the pause, the results, the replay's overlay)
  std::vector<std::uint32_t> colours;
  career::Record record{};
  bool recordLoaded = false;                 // K8 F1: `record` is `--save`'s career (`MenuFlowScreen::Parts::recordLoaded`)
  bool browse = false;
  std::string screen;
  career::SaveStore* store = nullptr;        // K8 H1: the player's saved careers, lent to the screens that save
  MenuSound* sound = nullptr;                // K8 A1: the menus' sound (null: the sound calls are counted and not played)
  const MenuTextBank* textBank = nullptr;    // K8 H1: the information line's texts
  bool logStates = false;                    // K8 H1: --menus-states
  // K8: reads an archive entry for the music a screen starts late (the ending's track); empty: none. Called on the tick thread only (`MenuFlowScreen::loadMusic`, from a screen's entry): it reads the menus' own
  // `MenuData::game`, which is not safe to share between threads and which no other thread reads once the menus are loaded (the scene painter opens a game of its own).
  load::EntryReader readEntry;
  const MenuCarGate* carGate = nullptr;      // K8 G2: the garage's car loads wait for the scene painter's set (null: they do not wait)
  const TurntableFrames* turntableFrames = nullptr;   // playtest 4: the turntable paths' frame counts (`MenuData::turntableFrames`)
};

}  // namespace kamata::host
