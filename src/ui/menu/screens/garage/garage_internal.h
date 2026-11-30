#pragma once
// What the garage keeps (its pool: the game's globals of the screen) and its drawing `0x27C6F0`, shared by `garage.cpp` (the dispatcher's case 0x17, `0x27B138`) and `garage_draw.cpp`. Private to the screen's files.
// docs/behaviour/menus/garage.md.
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/kit/ext/car_table.h"
#include "ui/menu/kit/ext/turntable.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/screens/garage/garage.h"

namespace kamata::ui::menu::garage {

inline constexpr std::size_t kCarRows = 27;      // the record's car table `car_state` (0x1E2D1C8): 27 bytes, a car is owned when its byte is above 1
inline constexpr std::size_t kAwardRows = 8;     // the trophies' and the medals' flag bytes (0x1E2F328, 0x1E2F330)

// The garage's states (the block's state word 0x1E30804). The demo (0x14 to 0x1B): Start in the car view turns the car on the turntable `0x27F8F8` (0x14 its model's load, 0x15 the intro, 0x16 back to the
// view), Start in the engine view shows the engine (0x18 the music's wait, 0x19 its load, 0x1A the leaving half, 0x1B back).
enum State : std::uint32_t {
  kCategory = 0,             // SELECT CATEGORY: cars, engines, trophies, medals, exit
  kCarClass = 1,             // the car class page (`0x280CC8`, `0x280920`); the class's decision makes it 2
  kEngineLoads = 2,          // the engines' files, then the resource entry 0x2E9
  kTrophyLoads = 3,          // the trophies' models, then 0x2EC
  kMedalLoads = 4,           // the medals' models, then 0x2EC
  kCarSceneLoad = 5,         // `0x28BED8`: the scene's resource entries 0x2E8 and 0x2F4
  kCarLoads = 6,             // the class's cars, one model a call of `0x274240`
  kViewEngine = 0x10,
  kViewCar = 0x11,
  kViewTrophy = 0x12,
  kViewMedal = 0x13,
  kDemoCarLoad = 0x14,       // the demo: the car's model (the turntable's counter -2)
  kDemoCarTurning = 0x15,    // the car turning in (the turntable's flag 1); the garage's drawing is not called
  kDemoCarBack = 0x16,       // back to the car view
  kDemoEngineWait = 0x18,    // the music's start (0x2A1340)
  kDemoEngineLoad = 0x19,    // the engine's model (the turntable's counter -1)
  kDemoEngineLeaving = 0x1A, // the engine (the turntable's flag 2); the garage's drawing is not called
  kDemoEngineBack = 0x1B,    // back to the engine view
};

// The block's word 0x1E30860: the views' tick count (cleared by the categories' first fade step, from -0x78 after the demo; the views' music starts at 1).
inline constexpr std::size_t kViewTicks = blockIndex(0x1E30860);

// The game's car table (0x304A48, 12 bytes a car): halfword 0 the car's model, halfword 1 its engine (the engine's file is 0x21E plus it).
inline std::uint32_t carModel(const MenuKit& kit, std::uint32_t row) { return kit::ext::car_table::modelOf(kit, row); }
inline std::uint32_t carEngine(const MenuKit& kit, std::uint32_t row) { return kit::ext::car_table::engineOf(kit, row); }

// The model numbers of the trophies (`0x27B138`'s stack immediates for state 3: 0xE, 0xA, 0xB, 0xC, 0xD, 0xF, 8, 9) and of the medals (0 to 7), by the award's flag byte: the entry is 0x280 plus twice the number. The lists
// hold flag indices; the loads and the views' model requests both name the model (playtest 4: the views named the index, so the first trophy drew medal 0).
inline constexpr std::array<std::uint32_t, kAwardRows> kTrophyModels = {0xE, 0xA, 0xB, 0xC, 0xD, 0xF, 8, 9};
inline constexpr std::array<std::uint32_t, kAwardRows> kMedalModels = {0, 1, 2, 3, 4, 5, 6, 7};
inline std::uint32_t awardModel(bool trophy, std::uint32_t flag) { return (trophy ? kTrophyModels : kMedalModels)[flag % kAwardRows]; }

// The lists the dispatcher builds at the start of every tick from the record (0x27B138's prologue, onto its stack).
struct Lists {
  std::array<std::uint32_t, kCarRows> cars{};      // the owned cars of the record's class (`0x1E2D14C`: 0 the rows 0, 3, .. 15; 1 the rows 1, 4, .. 16; 2 the rows 18 to 26)
  std::uint32_t carCount = 0;
  std::array<std::uint32_t, kCarRows> engines{};   // every owned car, in row order (the engines)
  std::uint32_t engineCount = 0;
  std::uint32_t classes = 0;                       // how many of the three classes own a car
  std::array<std::uint32_t, kAwardRows> trophies{};
  std::uint32_t trophyCount = 0;
  std::array<std::uint32_t, kAwardRows> medals{};
  std::uint32_t medalCount = 0;
};

// The screen's pool: the game's globals the dispatcher keeps between ticks. Padding free.
struct Local {
  std::uint32_t loadIndex = 0;    // 0x334100: the entry the load states are at
  std::uint32_t loadCount = 0;    // 0x334104: how many the last load made (the view's list count)
  std::uint32_t loadStep = 0;     // 0x334108: the load states' step
  std::uint32_t loadOwned = 0;    // 0x33410C: cleared when a view leaves (no reader in the garage)
  std::uint32_t easedX = 0;       // 0x334BD4 (float bits): the camera's x easing toward the selection
  std::uint32_t sceneStep = 0;    // gp - 0x63BC (0x3342B4): the step of `0x28BED8`
  kit::ext::turntable::Steps turntable;   // 0x334138 and gp - 0x6534: the demo's turntable loads
};
// The pool's words are the game's words `kPoolAddresses` names, in that order (garage.h): the test module seeds and compares them by index.
static_assert(sizeof(Local) == kDemoPoolAddresses.size() * sizeof(std::uint32_t) && offsetof(Local, sceneStep) == kSceneStep * sizeof(std::uint32_t) && offsetof(Local, easedX) == kEasedX * sizeof(std::uint32_t) &&
              offsetof(Local, turntable) == kModelStep * sizeof(std::uint32_t));

// The drawing `0x27C6F0(count)`, called at the end of every tick but in states 0x15 and 0x1A. `count` is the last load's count (0x334104).
void drawGarage(MenuKit& kit, Local& local, const Lists& lists, int count);

}  // namespace kamata::ui::menu::garage
