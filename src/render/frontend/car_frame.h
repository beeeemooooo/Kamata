#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::render {

// Where a part of a car is placed: in the car's own frame, in the frame of one of its wheels (spun about the axle, or not: the pieces that sit beside a wheel), or at the hinge of one of the model's extra pieces
// (the lamps that come up, the steering wheel of an open cockpit: docs/behaviour/car-draw-passes.md 10).
enum class CarFrame : std::uint8_t { Car, SpinningWheel, FixedWheel, ExtraPiece };


// The hinge of an extra piece (`assets::CarExtraHinge`, docs/behaviour/car-draw-passes.md 10): a point of the car's frame the piece is turned at, by the car's lamp turn about x or by minus its steering about y
// (`view::ExtraPieceFacts`: `turn` says which of the two the piece reads), then by the fixed turn about the other of the two axes when it has one.
enum class CarHingeTurn : std::uint8_t { Lamp, Steering };
struct SceneCarHinge {
  bool present = false;
  CarHingeTurn turn = CarHingeTurn::Lamp;
  std::array<float, 3> hinge{};
  bool hasFixedTurn = false;
  float fixedTurn = 0.0f;
};
inline constexpr std::size_t kCarHinges = 2;   // the most a model has (the two lamps of the models 4 and 5)

}  // namespace kamata::render
