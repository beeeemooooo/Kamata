#include "ui/menu/kit/ext/draw_primitives.h"

#include <cstring>
#include <string>

#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace {

using view::MenuPrimitive;

std::uint32_t asWord(int value) { return static_cast<std::uint32_t>(value); }

std::uint32_t bitsOf(float value) {
  std::uint32_t bits;
  std::memcpy(&bits, &value, sizeof bits);
  return bits;
}

}  // namespace

void gradientLine(MenuKit& kit, Site site, int x0, int y0, int x1, int y1, std::uint32_t colour0, std::uint32_t colour1, std::uint32_t tint) {
  kit.append(MenuPrimitive::GradientLine, site, {asWord(x0), asWord(y0), asWord(x1), asWord(y1), colour0, colour1, tint});
}

void letters3d(MenuKit& kit, Site site, std::uint32_t textRef, std::uint32_t mode, float x, float y, float scale, bool centred) {
  view::MenuCall& call = kit.append(MenuPrimitive::Letters3d, site, {textRef, mode});
  call.extra = {bitsOf(x), bitsOf(y), bitsOf(scale), centred ? 1u : 0u};
}

void letterGlyph(MenuKit& kit, Site site, std::uint32_t textRef, std::uint32_t mode, float x, float y, float scale) {
  view::MenuCall& call = kit.append(MenuPrimitive::LetterGlyph, site, {textRef, mode});
  call.extra = {bitsOf(x), bitsOf(y), bitsOf(scale), 0u};
}

void arrow(MenuKit& kit, Site site, int x, int y, int size, int direction, std::uint32_t colour) {
  kit.append(MenuPrimitive::Unnamed274810, site, {asWord(x), asWord(y), asWord(size), asWord(direction), colour});
}

void timeFormat(MenuKit& kit, Site site, std::int32_t milliseconds) {
  kit.append(MenuPrimitive::Unnamed276920, site, {asWord(milliseconds)});
}

void hintSet(MenuKit& kit, Site site, int set) {
  kit.append(MenuPrimitive::HintSet, site, {asWord(set)});
  kit.state().kit.strip.wanted = asWord(set);
}

void labelWithDigit(MenuKit& kit, const LabelDigitSites& sites, const LabelDigitData& data, int colour, char digit) {
  constexpr std::uint32_t kBackMode = 0xB300, kFrontMode = 0xB600;
  constexpr float kBackX = 511.0f, kBackY = 218.0f, kFrontY = 223.0f;
  kit.text(sites.text, 2, 0x1C0, 0x7D, exeText(data.label), kit.colour(sites.colour, colour));
  const float scale = kit.exeReal(data.scale);
  const std::uint32_t text = runtimeText(kit.context().frame, std::string(1, digit));
  letters3d(kit, sites.back, text, kBackMode, kBackX, kBackY, scale);
  letters3d(kit, sites.front, text, kFrontMode, kit.exeReal(data.frontX), kFrontY, scale);
}

}  // namespace kamata::ui::menu
