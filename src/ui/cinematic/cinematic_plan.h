#pragma once
// What the cinematic's machine is given (the way `ui::TitleConstants` is): the script, the shots' rules, their camera rows, the per-view depth-of-field and grade records, and the few constants of the game's code, as
// plain data owned by this layer. The caller converts them once at load from what `assets` read (docs/formats/CINEMATIC.md); no byte of the game is in this program.
#include <array>
#include <cstdint>
#include <vector>

#include "core/status.h"
#include "ui/cinematic/car_rig.h"
#include "ui/cinematic/cinematic_cards.h"
#include "ui/cinematic/character_shot.h"

namespace kamata::ui {

inline constexpr std::uint32_t kCinematicShotSlots = 40;
inline constexpr std::uint32_t kCinematicViews = 4;

enum class CinematicOp : std::uint8_t { SendChain, SendChainAlt, SelectScene, SetFlags, Shot, Wait, End };

struct CinematicStep {
  CinematicOp op = CinematicOp::End;
  std::uint16_t arg = 0;
};

enum class CinematicShotKind : std::uint8_t { None, Camera, Card };

struct CinematicCameraRow {
  std::array<float, 3> eye{};
  float lens = 0.0f;
  std::array<float, 3> target{};
  std::array<float, 3> reference{};
};

// A shot number's rule and its camera rows (`0x234300`'s case).
struct CinematicShotPlan {
  CinematicShotKind kind = CinematicShotKind::None;
  std::uint8_t card = 0;     // a card's number
  std::uint8_t preroll = 0;  // ticks before the first row
  std::uint8_t cars = 0;     // bit 0 the first car, bit 1 the second
  std::uint8_t flashDecay = 0;   // the camera flash's first step (`0x334F24`) when the shot starts one at the level 127 (`0x334F54`): 6, 10 or 12; 0 for none
  std::vector<CinematicCameraRow> rows;
};

// One shot's records in one view (`0x235F70`): `present` for a 3D shot.
struct CinematicShotView {
  bool present = false;
  std::array<float, 4> rectangle{};
  std::uint8_t roundTrips = 0;
  std::array<float, 3> gain{};
  float blend = 0.0f;
  float curveA = 0.0f, curveB = 0.0f;
};

// The numbers the pose and the depth of field need (docs/behaviour/cinematic.md 3.2, 3.3): the cinematic's own projection scales (words of the executable, 0.8 and 0.368: not the race's 1.0 and 0.46), its near plane (1.0: the
// projection block's word, observed in the oracle, and the literal `0x240CA0` gives the depth of field) and the far plane, which is the race's (`sim::CameraConstants::farDistance`, 65,535: observed equal).
// The particle system's words (`0x2A2EF0`, `0x2A3920`: six consecutive words of the executable) and the scales of the projection its clip matrix is made with: the projection block holds the race's scales (1.0 and 0.46) when the
// particles run, not the cinematic's 0.8 and 0.368 [measured: the clip matrix at `0x2A2E98`'s first call, docs/behaviour/cinematic.md 4.4].
struct CinematicParticleWords {
  float lodFocal = 0.0f;         // 530: the size class takes the lens over this
  float fallFloor = 0.0f;        // -1.3: a new particle's vertical velocity is held at or above it
  float gravity = 0.0f;          // 0.09: added to each particle's vertical velocity each tick
  float spreadXZ = 0.0f;         // 65,535: a random 15-bit value over this less a quarter spreads a velocity's x and z
  float spreadY = 0.0f;          // 131,070: ... and over this less `spreadYBase` its y
  float spreadYBase = 0.0f;      // 0.3
  float projectionXScale = 0.0f;
  float projectionYScale = 0.0f;
};

// Shot 2's flare (`0x23C078`): the light's direction, the colour of each of the 13 pictures and the picture of each of the 14 (words of the executable and literals of the code: `assets::CinematicWords`).
struct CinematicFlarePlan {
  std::array<float, 3> light{};
  std::array<std::array<std::uint16_t, 3>, 13> colours{};
  std::array<std::uint16_t, 14> pictures{};   // the picture of each of the 13 and of the 14th, at the light (`view::kCinematicNoPicture` for none)
};

struct CinematicConstants {
  float projectionXScale = 0.0f;
  float projectionYScale = 0.0f;
  float nearDistance = 0.0f;
  float farDistance = 0.0f;
  float ringAngleScale = 0.0f;   // shot 37's rings: the words of `0x245AF8` and `0x245F10` (the angle seed's scale, the y offset of a random vector, the flash's angle step)
  float ringOffsetY = 0.0f;
  float ringFlashStep = 0.0f;
  float ringProjectionY = 0.0f;   // the y scale `0x245AF8` gives its projection (0.46)
  CinematicParticleWords particles;
};

struct CinematicPlan {
  std::vector<CinematicStep> steps;
  std::array<CinematicShotPlan, kCinematicShotSlots> shots;
  std::array<std::uint16_t, kCinematicCards> cardTicks{};
  std::array<std::array<CinematicShotView, kCinematicShotSlots>, kCinematicViews> views{};
  CinematicConstants constants;
  std::array<CharacterShotPlan, kCinematicShotSlots> characters;   // the character's tables of each shot (docs/formats/CINEMATIC.md 5.3)
  CinematicFlarePlan flare;
  std::uint16_t ringPicture = view::kCinematicNoPicture;   // shot 37's ring picture (section 0x8D)
  CinematicCardsPlan cards;   // the five cards' words (docs/behaviour/cinematic.md 4.6)
  CarRigPlan carRig;   // the car rigs (shots 13 and 36's particles start at a bone of the first car)
};

// Whether the plan can be run: the script ends in End and its steps name what exists (shots of a kind, scene chunks 0 to 9, a Shot followed by its Wait), a camera shot has rows and a record in every view, a card has its
// ticks. The machine assumes it.
core::Status checkCinematicPlan(const CinematicPlan& plan);

}  // namespace kamata::ui
