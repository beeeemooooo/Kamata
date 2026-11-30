#pragma once
// Which parts of a car the game's draws send, and at what state of the texture cache (docs/formats/CAR_PAINT.md 5, docs/formats/CAR_MODEL.md 4): the race's and the menus' car draw (`0x227298`, `carDrawnParts`) and the
// status report's turntable sweep (`0x2282D0`, `turntableSweepParts`). Pure arithmetic over the level tables: no geometry or chain bytes here. The chains a level plays are car_lod_rule.h's.
#include <cstdint>
#include <vector>

#include "assets/geometry/car_lod_tables.h"
#include "assets/texture/car_lod_rule.h"

namespace kamata::assets {

// What a part of a car is in the game's draw (`0x227298`), by the matrix the game passes with it: the four wheels' (spinning), the four hub faces that stand in for
// a wheel, the four pieces of the tables' fifth row that sit at the wheels without spinning, the environment-mapped piece (part 14), the shell, the extra pieces of a
// model class and the underbody.
enum class CarPartRole : std::uint8_t { SpinningWheel, HubFace, FixedPiece, EnvironmentPiece, Shell, ExtraPiece, Underbody };

// How a listing is drawn (docs/behaviour/car-draw-passes.md 2 and 3). The levels that play two hub-face chains (1 and 2) draw the wheels' group twice with the same
// texture registers: the earlier listing is the colour pass (alpha test greater than 0x60, frame alpha marked) and the later the alpha-only pass (colours masked, alpha
// test greater than 0) that writes the alpha the texture's second chain adds. Every other listing is an ordinary draw. [inferred: the two listings of the group
// share their texture registers in the capture and the second wheel draw's alpha test is the alpha-only one; the pairing rests on that]
enum class CarDrawPass : std::uint8_t { Ordinary, Colour, AlphaOnly };

// One part the game's draw can send for a car, with the state of the texture cache it samples (see `carDrawnParts`).
struct CarDrawnPart {
  CarPartSet set = CarPartSet::Body;
  unsigned part = 0;           // the index in the part set of the model
  CarPartRole role = CarPartRole::Shell;
  unsigned frameIndex = 0;     // which frame of its kind the part sits in: the wheel (0 to 3) for the wheel roles, the number of the extra piece among the model's (its hinge is `assets::CarExtraHinge` of that number) for `ExtraPiece`; 0 otherwise (D965)
  unsigned chainsPlayed = 0;   // how many leading chains of `carLodChains(tables, level)` have been played when it draws
  CarDrawPass pass = CarDrawPass::Ordinary;
  bool glassProper = false;    // the window glass: the underbody's later call (docs/behaviour/car-draw-passes.md 9.3)
};

// How each listing is drawn is `CarDrawnPart::pass` (`CarDrawPass`; the render frontend's converter reads it).
// Every part the game's car draw sends for a car of `model` at `level`, in the order of its calls (the parts of the draw's last pass, the picture: the car draws each group
// twice, the first time with an earlier state of the cache): below level 4 the four wheels, below level 3 the four hub faces (the draw sends a wheel's hub face instead of
// the wheel when it tests the wheel's facing: a decision the frame takes per picture (docs/formats/CAR_PAINT.md 6), so a hub face is listed after the wheels as the alternate of wheel `wheel`) and the four
// pieces of the fifth row (body set), below level 2 the environment piece of the models below 16 (the draw sends it for a draw whose record flag, the one that makes the car's reflection map, is set: the frame draws it for a car with a map), the shell,
// below level 4 the extra pieces of the model's class (the models 4 and 5, 8, 16 and 17), below level 3 the second extra piece of model 17 and the underbody again (the glass proper: the underbody is also the first thing of the list, at the second row's state). The two
// hub faces are each listed for two wheels. `model` is the model number, which is the class. [verified for the states: every (context, TEX0) pair of the oracle's stored table that names car chains is
// the state of one of these parts or an earlier one; the order and the conditions are the decompilation of `0x227298`]
std::vector<CarDrawnPart> carDrawnParts(const geometry::CarLodTables& tables, unsigned model, unsigned level);

// The body set's parts `0x2282D0` sends at the car's own matrix, by the code's immediates: part 0 before the model's switch (the shell) and part 1 after it (the underbody). They are level 0's ids of the level tables'
// `CarLodRow::Body` and `CarLodRow::Underbody` (the turntable car is drawn at level 0; `assets_car_lod_chains_unit` checks it).
inline constexpr unsigned kTurntableSweepShell = 0, kTurntableSweepUnderbody = 1;

// The parts the status report's turntable sweep replays for a car of `model` (`0x2282D0`, docs/behaviour/menus/status_report.md, "The turntable sweep"), in its order, each once: the wheel set's parts 0 to 3 at the four spinning
// wheels, the body set's 6 to 9 at the fixed pieces, the body's part 0 (the shell), the extra pieces the model's switch names (0xF and 0x10 for the models 4 and 5, 0xF for 8, 0xE for 16, 0xE and then 0xF with
// the same matrix for 17) and the body's part 1 (the underbody). The numbers are the code's own immediates, not the level tables' (they equal level 0's). `chainsPlayed` and `pass` are not used (0, ordinary): the
// sweep's picture is its own.
std::vector<CarDrawnPart> turntableSweepParts(unsigned model);

}  // namespace kamata::assets
