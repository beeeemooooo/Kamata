#pragma once
// What the select car screen keeps (its pool: the game's globals of this screen) and the one drawing function `0x266F40` it shares between its steps. Private to the screen's files.
#include <cstdint>
#include <cstring>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::select_car {

inline constexpr std::size_t kMaxList = 27;

// The screen's pool: the game's globals of this screen (gp words and the loading block's words it reads), the list's camera and the hand-over. Padding free: the pool holds 128 words.
struct CarState {
  std::uint32_t entered = 0;
  std::uint32_t mode = 0;          // 0x1DBFCE0
  std::uint32_t course = 0;        // 0x1DBFCF8
  std::uint32_t reverse = 0;       // 0x1DBFCF0
  std::uint32_t courseStep = 0;    // gp - 0x6550: the step of `0x27DA68`
  std::uint32_t pending = 0;       // 0x333B78: files being read by the library's loader (`0x222258`)
  std::uint32_t pendingFile = 0;   // 0x334E1C: the file it reads
  std::uint32_t carStage = 0;      // 0x333B90: the step of `0x22C730` (a car's model load)
  std::uint32_t carSlot = 0;       // 0x334B74: how many cars `0x22C730` has finished
  std::uint32_t loopIndex = 0;     // 0x333F40: the car the machine's loops are at
  std::uint32_t files[3][8] = {};  // 0x1D68DC0, 0x1D68E40, 0x1D68EC0: the files each car's load reads (the three tables of `0x22C598`)
  // The drawing `0x266F40`'s globals.
  std::uint32_t cameraZ = 0;       // 0x1DE0E28 (float bits): the camera's z; the walk enters with -1800.0 (the value the trace holds at the entry)
  std::uint32_t smooth = 0;        // gp - 0x5AA0 (float bits): the eased place of the camera along the list
  std::uint32_t cameraYaw = 0;     // 0x1DE0E14 (float bits)
  std::uint32_t listSel = 0;       // 0x333F34: the list's selection as the step copied it
  std::uint32_t colourSel = 0;     // 0x333F3C: the colour choice (the second list's selection)
  std::int32_t pulse = 0;          // gp - 0x68D8: `0x259FB8`'s level
  std::uint32_t pulseFalling = 0;  // gp - 0x68D4
  std::int32_t gearPulse = 0;      // gp - 0x6780: the gearbox choice's flash counter
  std::uint32_t paint[28] = {};    // 0x1DBFDA0 to 0x1DBFE0C: what the choice hands to the car's builder: [0] class, [2] gearbox, [4] emblem, [5] variant, [6] flag, [12 + 4 * row + k] the colour row's bytes
};

// The shared drawing `0x266F40(param_1 .. param_5)`: mode 1 the list (`listA` is the list of the cars shown, the places of the neighbours' names), 2 the colour choice, 3 the gearbox choice.
void drawCarScreen(MenuKit& kit, CarState& s, const int* listA, int p1, int p2, int p3, int p4, int mode);

// The host's plan of the screen's 3D parts (additions, no call of the game's; K8 R1 D1460, playtest 2.3 and 2.4): the list's cars (`CarListSet`, up to six of `listA`), their paint (`CarPaint`) and the engines the
// screen's loads read (`CarEngineSet`, up to six of `engines`). Made every tick from the car loads (case 2) to the end of the list (case 7), as the game reads the cars and engines in cases 2 to 4: the host builds
// them while the screen loads and fades in, and the list's camera opens on them.
void planRequests(MenuKit& kit, const CarState& s, const int* listA, int countA, const int* engines, int engineCount);

// The engine page `0x268BD8(place, model, class, gearbox)`: the car's name, its engine and gearbox, the camera and the car as requests.
void drawEnginePage(MenuKit& kit, CarState& s, int place, int model, int cls, int gear);

}  // namespace kamata::ui::menu::select_car
