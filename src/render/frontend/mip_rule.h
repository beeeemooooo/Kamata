#pragma once
// Which level of a picture's levels a draw of the scene reads, chosen by the draw path that owns the scene (an input of `prepareScene`, not a global).
namespace kamata::render {

enum class MipRule {
  Lifted,       // the level the lifted material says (the screen's slope, between its levels): the race (D968)
  FirstLevel,   // the first level whatever the slope: the opening cinematic's city (D970, the owner's choice 2026-11-13; the oracle reads the first level, cinematic.md 6.8)
};

}  // namespace kamata::render
