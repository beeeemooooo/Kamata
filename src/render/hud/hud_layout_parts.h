#pragma once
// The pieces of the race HUD's first-stage layout that the one-player layout (`hud_layout.cpp`) and the two-player layout (`hud_two_player.cpp`) share: the colour words and sprites both name, and the
// three routines that make the calls of `0x252CC0` for a sprite, of `0x2524E0` for a tachometer and of `0x2538F0` for the place and the car count. Internal to `render/hud`.
#include <cstdint>

#include "render/hud/hud_draw.h"
#include "render/hud/hud_layout.h"

namespace kamata::render::hud::detail {

constexpr ColourRef immediate(std::uint32_t word) { return {false, word}; }
constexpr ColourRef kWhite = immediate(0x80808080u);
constexpr ColourRef kShadow = immediate(0x60101010u);
constexpr ColourRef kDimmed = immediate(0x4C808080u);
constexpr ColourRef kTextColour = table(0xEB), kLabelColour = table(0xE8), kHighlightColour = table(0xEA), kMapColour = table(0xE2);

// Sprites the player's HUD names (the original's indices into its sprite table).
constexpr std::int32_t kPanelFrame = 0xED, kTimeGlyphs = 0xF1, kPositionLabel = 0xF2;

// A sprite call.
void sprite(DrawList& out, std::int32_t index, std::int32_t x, std::int32_t y, std::int32_t column, std::int32_t row, ColourRef colour);
// `0x2524E0` for the kinds that draw plain digits (and the two-player kind's rev readout): the face, the AT or MT mark, the gear, the speed digits, the lit panel packets.
void tachometer(DrawList& out, const view::HudFacts& hud, const LayoutArt& art);
// The place and the car count (or, in the section race, the lap and a 3), each drawn twice, the second pass the shadow; `xBase` moves both (the two-player race's are at the left).
void placeAndCount(DrawList& out, const view::HudFacts& hud, std::int32_t carCount, std::int32_t xBase = 0);

}  // namespace kamata::render::hud::detail
