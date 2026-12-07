#pragma once
// Primitives the kit's U0c part did not need and U1a's screens do, as free functions over `MenuKit&` (docs/status/k8/requests/u1a-draw-primitives.md). Each appends the call as the game makes it (the trace's ints, in
// order, `intCount` what the decompile says the function takes), none of them calls another logged primitive inside.
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu {

// 0x259920(x0, y0, x1, y1, colour0, colour1, tint): a gradient line quad (MenuPrimitive::GradientLine).
void gradientLine(MenuKit& kit, Site site, int x0, int y0, int x1, int y1, std::uint32_t colour0, std::uint32_t colour1, std::uint32_t tint);

// 0x259420(string, mode): text as 3D letters (MenuPrimitive::Letters3d). `mode` is the font in its high half and the layout in its low nibble. The letters' place is the 3D text cursor the game's caller sets before
// the call: the pose record `*0x335030` (= 0x368500), whose +0x10 (x), +0x14 (y) and +0x18 (scale) the caller writes first. The call's `extra` holds the pose as the call finds it, the bits of floats:
// extra[0] x, extra[1] y, extra[2] scale, extra[3] 1 when the caller adds the string's centring (`0x2596B8(string, 0)`: minus half the string's width at the scale, in the letters' own advance, font 0) to x
// before the call, so `x` here is the pose's x before that addition and the builder adds it from the font; 0 when `x` is the pose's final x. The routine itself moves x on by the advances as it draws.
// Proved by the harness from the pose record's block at the end of a tick (docs/formats/MENU_TRACE.md "The 3D letters' pose").
void letters3d(MenuKit& kit, Site site, std::uint32_t textRef, std::uint32_t mode, float x, float y, float scale, bool centred = false);

// 0x258CD8(model, glyph, mode): one letter at the 3D text cursor, as `letters3d` draws a one-character string without centring (the oracle does not log it: MenuPrimitive::LetterGlyph, never compared). `x` is the pose's final x.
void letterGlyph(MenuKit& kit, Site site, std::uint32_t textRef, std::uint32_t mode, float x, float y, float scale);

// 0x276920(milliseconds): the call that writes a time as minutes, seconds and the rest into the shared buffer (MenuPrimitive::Unnamed276920); the caller builds the text word with the same arguments.
void timeFormat(MenuKit& kit, Site site, std::int32_t milliseconds);

// 0x274810(x, y, size, direction, colour): a small arrow (MenuPrimitive::Unnamed274810).
void arrow(MenuKit& kit, Site site, int x, int y, int size, int direction, std::uint32_t colour);

// 0x2C09A8(set): the button-hint strip's set (MenuPrimitive::HintSet), also kept in the kit's state.
void hintSet(MenuKit& kit, Site site, int set);

// The sites of a colour entry's fade-in: `0x257EB0(slot, id)`, the gauge `0x2583F0(ticks, 0x12, 0x7F)` and `0x257F00(id, 127 - gauge)`.
struct FadeSites {
  Site save, gauge, fade;
};
// Saves the entry `id` in `slot` and lowers its alpha by what is left of an 0x12-tick fade at `ticks` (the gauge's integer part, `0x2D2C40`).
inline void fadeIn(MenuKit& kit, const FadeSites& s, int slot, int id, int ticks) {
  kit.colourSave(s.save, slot, id);
  kit.colourFade(s.fade, id, static_cast<int>(127.0f - kit.gauge(s.gauge, ticks, 0x12, 0x7F)));
}

// A label in font 2 at (0x1C0, 0x7D) in colour entry `colour`, then one character in 3D letters drawn twice, behind (mode 0xB300 at (511, 218)) and in front (mode 0xB600 at the executable's float `frontX`, y 223),
// both at the executable's float `scale`. The caller gives its four sites and the three small-data addresses (the label text, `scale`, `frontX`); the letters' modes and places are the same for every caller.
struct LabelDigitSites {
  Site colour, text, back, front;
};
struct LabelDigitData {
  std::uint32_t label, scale, frontX;
};
void labelWithDigit(MenuKit& kit, const LabelDigitSites& sites, const LabelDigitData& data, int colour, char digit);

// The rectangle block the game builds its fills in (0x1D6ACC8), and a fill over it.
inline constexpr std::uint32_t kRectangleBlock = 0x1D6ACC8;
inline void fillRect(MenuKit& kit, Site site, int x, int y, int w, int h, std::uint32_t colour, std::uint32_t tint, int flag) { kit.fill(site, kRectangleBlock, x, y, w, h, colour, tint, flag); }

}  // namespace kamata::ui::menu
