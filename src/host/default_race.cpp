#include "host/default_race.h"

#include <algorithm>
#include <array>
#include <cstdint>

#include "core/race_mode.h"
#include "sim/record_defaults.h"

namespace kamata::host {

RaceStart defaultRaceStart() {
  RaceStart start;
  load::RaceSelection& s = start.selection;
  s.mode = core::RaceMode::GrandPrix;
  s.difficulty = 1;
  s.group = 2;
  s.carCount = 14;
  s.playerCount = 1;
  s.computerCars = 13;
  // The player's car takes its own paint (a negative colour entry): the body, the stripe, the two darks. Ours, designed: a red car with a white stripe.
  s.players[0].colour = -1;
  s.players[0].number = 7;
  s.players[0].ownColours = {{{200, 32, 40}, {235, 235, 235}, {24, 24, 28}, {24, 24, 28}}};

  sim::RaceConfig& c = start.config;
  c.mode = core::RaceMode::GrandPrix;
  c.difficulty = 1;
  c.surfaceWord = 2;
  c.lapThreshold = 3;
  c.carCount = 14;
  // The record the race starts from: the executable's default for this class and round (class 0) or course group (the other classes; no memory card yet, K8), which the first lap at or under it replaces (sim/record_defaults.h).
  c.bestLap = sim::defaultBestLap(c.mode, c.surfaceWord, s.menuClass, s.menuRound).value_or(0);
  c.libraryRandom = 1;
  start.seed = 1;
  return start;
}

RaceStart twoPlayerRaceStart() {
  RaceStart start = defaultRaceStart();
  load::RaceSelection& s = start.selection;
  s.mode = core::RaceMode::TwoPlayers;
  s.classWord = 0;        // two cars and no computer car (class word 1 and up: six)
  s.carCount = 2;
  s.playerCount = 2;
  s.computerCars = 0;
  // The second player's car: the first's, with a designed blue paint and its own number (the game's menu chooses it; the oracle's recording had zero words).
  s.players[1] = s.players[0];
  s.players[1].number = 8;
  s.players[1].ownColours = {{{40, 90, 210}, {235, 235, 235}, {24, 24, 28}, {24, 24, 28}}};
  sim::RaceConfig& config = start.config;
  config.mode = core::RaceMode::TwoPlayers;
  config.classWord = 0;
  config.carCount = 2;
  config.bestLap = sim::defaultBestLap(config.mode, config.surfaceWord, s.menuClass, s.menuRound).value_or(0);   // no stored record for mode 6 yet (the game's save, K8)
  return start;
}

void useWheelButtons(sim::PadSetup& setup) {
  // The record's scheme 3 reads its gears from the d-pad's down and up (inputs 5 and 3) and its look back from L1 and R1 (9 and 10): a wheel's gear
  // paddles, bound to L1 and R1 as on the DualShock (window.cpp), looked back and the keyboard's up and down shifted. Ours: the DualShock's buttons.
  constexpr std::array<std::uint8_t, 5> kDualShockButtons = {10, 9, 11, 7, 8};   // R1 up, L1 down, Triangle the view, L2 and R2 the look back
  std::copy(kDualShockButtons.begin(), kDualShockButtons.end(), setup.schemes[kWheelScheme].begin() + 3);
}

sim::PadSetups defaultPadSetups(Vibration vibration) {
  // The game's own setup record, as the owner's recorded races hold it for both players (the replay's controls block; the game's menu copies this record at 0x01DBFAF0, 0x2BE838). Each scheme is
  // the row of a controller type: byte 0 what steers (6 the d-pad's left and right, 17 the left stick's x), bytes 1 and 2 the throttle and the brake (13 and 14 the buttons Cross and Square,
  // 34 and 35 their pressures), bytes 3 to 7 the buttons (10 and 9 R1 and L1 are the gears, 11 Triangle the view, 7 and 8 L2 and R2 the look-back): `sim/pad_input.h` numbers them.
  sim::PadSetup setup{};
  setup.schemes = {{{6, 13, 14, 10, 9, 11, 7, 8}, {17, 13, 14, 10, 9, 11, 7, 8}, {17, 34, 35, 10, 9, 11, 7, 8}, {19, 20, 21, 5, 3, 11, 9, 10}, {23, 10, 9, 5, 3, 11, 7, 8}}};
  useWheelButtons(setup);
  setup.vibrationOff = vibration == Vibration::On ? 0 : 1;
  setup.steeringMode = 1;
  setup.throttleRow = setup.brakeRow = 1;
  setup.centre = 0x80;
  // Scheme 3 is the analyzer's wheel scheme: an absolute steering byte 0..255 around the centre and pedals 0..255.
  // The ranges are the game's `rescaleAxis` cutoffs: distance 0 is centre and distance 127 is the full lock, so the
  // whole byte range maps to the game's -127..127 steering value. (The DualShock's schemes 1 and 2 keep their own
  // stick dead zones and pressure rows.)
  setup.steerLower = setup.throttleLower = setup.brakeLower = 0;
  setup.steerUpper = 127;
  setup.throttleUpper = setup.brakeUpper = 255;
  setup.wheelUpperRow = setup.wheelLowerRow = 1;
  return {setup, setup};
}

}  // namespace kamata::host
