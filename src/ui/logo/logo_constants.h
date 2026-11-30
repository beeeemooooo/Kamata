#pragma once
// The numbers of the logo screen that are words of the executable's data section (the game's logo code reads them from there; docs/behaviour/logo-screen.md 2). The caller reads them once at load
// from the user's executable (`assets::readLogoWords`, a release row) and hands them in; the screen keeps no copy of the game's data in the program. The immediates of the game's code (the anchor's x,
// the fade lengths, the picture's place) are constants of the screen's code.
#include <array>
#include <cstdint>

namespace kamata::ui {

struct LogoConstants {
  float anchorY = 0.0f;           // the scaling anchor's y in the chip's units (the data word at 0x333A54 in the US release: 32736.0); its x is 32768.0, an immediate of 0x2B7CC8
  float expansion = 0.0f;         // how far the second point of a dot's streak goes out: the scale of the streak's far end at the top of its swing (1.4)
  float partStartAngle = 0.0f;    // the angle a part waits at before it comes in (-pi/4)
  float partSweepAngle = 0.0f;    // the angle the part turns through while it comes in, from this value to 0 (-pi/2)
  std::array<std::int16_t, 5> letterX{};   // the left edge of the letters' sprites, screen pixels (the table at 0x3147E0)
  std::int16_t letterY = 0;                // their top: the same for the five (201)
};

}  // namespace kamata::ui
