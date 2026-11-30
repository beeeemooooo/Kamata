#pragma once
// The shapes and the blink of a lit course's lamps and glares (docs/behaviour/course-lamps.md 2.3, 3.2). The game builds both tables at load from float constants of its executable with its own sine
// and cosine (`0x21B740`, `0x21CE00`); here they are computed the same way from the same numbers (code constants: the words are not read at load, as the smoke's near limit is not), with
// `core::gameSin` and `core::gameCos`. Pure; plain float, the game's order of operations.
#include <array>
#include <cstdint>

namespace kamata::render {

// The ring the shapes are points of (`0x332D68`, `0x332D6C`): twelve points from the angle -pi in steps of 0.5235988, the y of a point in field lines (half the frame lines). The halo shader walks the same ring
// (`LAMP_RING_*` in execute_layout.h; executor.cpp asserts them equal).
inline constexpr int kLampRingPoints = 12;
inline constexpr float kLampRingStart = -3.1415927f, kLampRingStep = 0.5235988f, kLampRingYScale = 0.5f;

// One shape of the halo: the twelve points of a ring and the first again, as offsets from the lamp's centre in the game's picture units (x in columns of the 640-wide picture, y in field lines: half
// the frame lines), before the lamp's scale. `disc` is the disc's rim (the circle the halo samples), `star` the four-fan star (two long vertical spikes and shorter ones between), `wide` and `narrow` the two circles.
struct LampTables {
  std::array<std::array<float, 2>, 13> disc, star, wide, narrow;
};
LampTables makeLampTables();

// The scale of a lamp: `1 / w - kLampScaleBias`, w the view depth over the focal length (the float at `0x332DB0`); a lamp whose scale is not above zero is not drawn.
inline constexpr float kLampScaleBias = 0.2857143f;
// The radius of a lamp's disc before its scale, in columns (`0x332D70`; the shader reads the scaled radius from the lamp's vertices).
inline constexpr float kLampDiscRadius = 9.1f;

// The shapes of a lamp glow (`0x224C68`, the cars' and the scenery objects': docs/behaviour/car-lamp-glow.md 3): the same ring of twelve points as the course lamps', the cosine in x and the sine halved in y, in the game's
// picture units before the glow's scale. `disc` is the disc's rim (radius 1.3), `star` the soft star (1.3 at the even points, 5 at the odd ones, 18 at the two vertical streaks), `ring` the halo (radius 10). The float constants are `0x332F08` to `0x332F24` (the step, the start and 1.3, three times) and the immediates 18, 5 and 10.
struct GlowTables {
  std::array<std::array<float, 2>, 13> disc, star, ring;
};
GlowTables makeGlowTables();
// The radius of a car glow's disc before its scale, and the least scale (`0x224F68`: `max(1 / w, 1.5)`).
inline constexpr float kGlowDiscRadius = 1.3f, kGlowLeastScale = 1.5f;

// The fade in and the fade out of a blink, 15 steps each, in game alpha bytes (128 is one): `trunc(sin(i pi / 15 -/+ pi / 2) 64 + 64)`.
struct BlinkTables {
  std::array<std::uint8_t, 15> fadeIn, fadeOut;
};
BlinkTables makeBlinkTables();

// The alpha of a glare at this tick (0 to 128; 128 is one). The clock is the race's tick count modulo the period (`view::ViewFacts::raceTicks`): the game's three counters step once per update tree call and are never
// reset, and are 1 at the first call of every recording measured, so Kamata's tick k (the first is 0, `raceTicks` k + 1 after it) is at `(k + 1) mod period` (docs/behaviour/course-lamps.md 5; D426). A phase is 0 to 119 (the lift refuses others): `phase` and `selector` are the sprite's parameter pair. A selector below 0 is always on; 0 blinks on a 90-step cycle and above 0 on a 120-step one;
// the phase shifts the cycle. Within a cycle: the fade in over 15 steps, on until step 75, the fade out over 15, then off.
std::uint8_t glareAlpha(const BlinkTables& tables, std::int32_t phase, std::int32_t selector, std::uint32_t raceTicks);

// The alpha of a blinking strip at this tick (0 to 128; docs/behaviour/course-lamps.md 4): a cycle of 60 steps on the same clock as the glares' (`0x333B54`), the strip's phase added: the fade in over 15 steps,
// on until step 30, the fade out over 15, then off. A phase is 0 to 59 (the scene refuses others).
std::uint8_t stripAlpha(const BlinkTables& tables, std::int32_t phase, std::uint32_t raceTicks);

}  // namespace kamata::render
