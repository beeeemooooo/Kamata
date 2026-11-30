#pragma once
// The hinges of the cars' extra pieces (docs/behaviour/car-draw-passes.md 10; the car draw `0x227298`), read from the user's executable. An extra piece's vertices are about its hinge, a point of the car's frame, and
// the piece is turned there before the car's matrix carries it. A lamp's piece (the models 4, 5 and 8: the lamps that come up) turns about x by the amount of the car's status record and then about y by `fixedTurn`;
// a steering piece (the models 16 and 17: the wheel in the open cockpit) turns about y by minus the car's steering angle and then about x by `fixedTurn`.
#include <array>
#include <cstddef>
#include <cstdint>

#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"

namespace kamata::assets {

enum class CarExtraTurn : std::uint8_t { Lamp, Steering };

struct CarExtraHinge {
  std::int32_t model = 0;
  std::uint8_t piece = 0;                 // the piece's number among the model's extra pieces
  CarExtraTurn turn = CarExtraTurn::Lamp;
  std::array<float, 3> hinge{};
  bool hasFixedTurn = false;              // model 8's one piece has none
  float fixedTurn = 0.0f;                 // radians
};

inline constexpr std::size_t kCarExtraHinges = 7;
inline constexpr std::size_t kCarExtraPiecesMost = 2;   // the most hinged pieces a model has (the two lamps of the models 4 and 5)
using CarExtraHinges = std::array<CarExtraHinge, kCarExtraHinges>;

// How many hinged extra pieces `model` has (0 for a model with none): the one list of which models have which pieces.
unsigned carExtraHingeCount(std::int32_t model);

// Reads the seven points and the four angles (`CarExtraRelease`). Which model and piece each point is, how it turns and which angle it takes are the cases of the car draw's switch on the car's class. Refuses a word
// that is not finite and, for the models 4 and 5, two hinges that are not mirror images across x with opposite turns (a release row that names something else).
core::Outcome<CarExtraHinges> readCarExtraHinges(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets
