#pragma once
// The behaviour table of the passes the game sets in code (docs/behaviour/course-draw-passes.md 1.2, 4.1; car-draw-passes.md 1.2): the blend equations and the alpha test its own functions write
// (`0x21B2B8` for the ALPHA word, the frame set-up `0x21DFD8` for the TEST word), as native values. The conversions of `material.h` merge them over what the lifted material states. Nothing
// here is a register word.
#include <array>
#include <cstddef>

#include "render/frontend/pass_state.h"

namespace kamata::render::behaviour {

// ALPHA 0x44: (Cs - Cd) As + Cd. The game's default blend, which the course's blended ranges, the sky's first two records and the cars' ordinary passes run under.
inline constexpr BlendState kSourceOver = {true, BlendTerm::Source, BlendTerm::Destination, BlendFactor::SourceAlpha, BlendTerm::Destination, 0};
// ALPHA 0x48: Cs As + Cd. The sky's third record, and the halos and the lamp glow's.
inline constexpr BlendState kAdditive = {true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::SourceAlpha, BlendTerm::Destination, 0};

// TEST 0x5140D, the race's: a pixel passes where its alpha is greater than 0x40 and writes everything; one that fails still writes its colour and alpha, not its depth (AFAIL "frame buffer
// only"). The cars' ordinary passes run under it too, as does the course. The course has no other state at the race start (course-draw-passes.md 4.2, D2003).
inline constexpr AlphaTestState kRaceTest = {true, Compare::Greater, 0x40, AlphaFail::ColourOnly};

// TEST 0x5164D, the blinking strips' own (program 0x60, docs/behaviour/course-lamps.md 4; ZMSK 0 in the capture): a pixel passes where its alpha is greater than 0x64 and writes colour, alpha and depth; one that
// fails writes its colour and alpha, not its depth. The course's other draws run under `kRaceTest`.
inline constexpr AlphaTestState kBlinkStripTest = {true, Compare::Greater, 0x64, AlphaFail::ColourOnly};

// TEST 0x5400D, the window glass's redraw (program 0xA0, docs/behaviour/course-draw-passes.md 6): a pixel passes where its alpha is greater than 0 (a failing one writes nothing), and only where the
// picture's alpha mark is clear (the destination alpha test with DATM 0: the base batch wrote an alpha below 0x80 there, the glass), at a depth equal to or nearer than the base's. It draws under ALPHA 0x44.
inline constexpr AlphaTestState kGlassTest = {true, Compare::Greater, 0x00, AlphaFail::Keep};

// The smoke's sprites (`0x209978`, docs/behaviour/render-smoke.md 2). The mask (ALPHA 0x48, TEST 0x71001) adds its colour and writes its alpha into the picture's alpha and nothing else: the alpha test never
// passes and a failing pixel still writes its colour and alpha, not its depth. The two layers (ALPHA 0x58, TEST 0x73001) add their colour through the alpha the mask wrote, `Cs Ad + Cd`, and write neither
// alpha nor depth. Both test the depth against the scene's (greater is nearer) and write none. (The layers read the picture's alpha only where the particle's own mask has just written it: the solid course
// items write an alpha of one where the game's leave it, `makeItemSteps`, and rely on that.)
inline constexpr BlendState kSmokeLayerBlend = {true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::DestinationAlpha, BlendTerm::Destination, 0};
inline constexpr AlphaTestState kSmokeMaskTest = {true, Compare::Never, 0, AlphaFail::ColourOnly};
inline constexpr AlphaTestState kSmokeLayerTest = {true, Compare::Never, 0, AlphaFail::RgbOnly};

// The light trails' ribbons (`0x226A98`, docs/behaviour/render-trails.md 1.4): ALPHA 0x48 (`kAdditive`) under TEST 0x51001, whose alpha test never passes and whose failing pixel writes its colour and alpha but not its depth (the
// same behaviour as the smoke mask's 0x71001, a different word), with the depth test greater-or-equal against the scene's and no depth write.
inline constexpr AlphaTestState kTrailTest = {true, Compare::Never, 0, AlphaFail::ColourOnly};

// The sparks' lines (`0x2A2EF0`, docs/behaviour/render-sparks.md 4): ALPHA 0x48 (`kAdditive`) under TEST 0x70000, whose alpha test is off, the depth test greater and no depth written.
inline constexpr AlphaTestState kSparkTest = {false, Compare::Always, 0, AlphaFail::Keep};

// The scenery objects' passes (docs/behaviour/scenery-objects.md 6; observed in the oracle's capture, field 4234): the base is under TEST 0x51003, whose alpha test always passes (and ALPHA 0x64 with the fixed 0x80 is the
// identity: no blend), the environment pass under TEST 0x51001 (the same behaviour as the light trails' test: the alpha test never passes and a failing pixel writes its colour and alpha, not its depth) and ALPHA 0x68,
// which adds (Cs 0x80 + Cd).
inline constexpr AlphaTestState kSceneryBaseTest = {false, Compare::Always, 0, AlphaFail::Keep};
inline constexpr AlphaTestState kSceneryEnvironmentTest = {true, Compare::Never, 0, AlphaFail::ColourOnly};

// The sky's records in the order the game sends them are index 1, 0, 2 of the lifted course's sky (1.1); the blend each is sent under (1.2).
inline constexpr std::size_t kSkyRecordCount = 3;
inline constexpr std::array<BlendState, kSkyRecordCount> kSkyRecordBlend = {kSourceOver, kSourceOver, kAdditive};

}  // namespace kamata::render::behaviour
