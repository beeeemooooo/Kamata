// MenuKit::textFaded and MenuKit::tiledBackdrop: the status report's primitives, folded into the kit by K8 K4 (request docs/status/k8/requests/u1a-status-primitives.md). Each appends the call as the game makes it,
// with the original's inner calls and sites.
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu {

namespace {

// Inside 0x276A18 (the return addresses of its inner calls).
constexpr Site kSaveInFaded = 0x276A58, kFadeInFaded = 0x276A64, kColourInFaded = 0x276A74, kTextInFaded = 0x276A8C;
// Inside 0x290350.
constexpr Site kLineColourA = 0x290380, kLineColourB = 0x29038C, kLine = 0x2903B0, kFillColour = 0x2903E8, kFill = 0x290400, kTile = 0x29046C;
constexpr std::uint32_t kFillRect = 0x1D6AD00;
constexpr std::uint32_t kTileTint = 0x80808080;

std::uint32_t asWord(int value) { return static_cast<std::uint32_t>(value); }

}  // namespace

// The game's tables by address (the reader is the tables bag's `image`).
namespace {
const kit::ext::exe::ExeReader* imageOf(const MenuContext& context) { return context.tables.exe != nullptr ? context.tables.exe->image : nullptr; }
}  // namespace

std::uint32_t MenuKit::exeWord(std::uint32_t address) const {
  const auto* image = imageOf(context_);
  return image != nullptr ? image->word(address) : 0u;
}
std::uint32_t MenuKit::exeHalf(std::uint32_t address) const {
  const auto* image = imageOf(context_);
  return image != nullptr ? image->half(address) : 0u;
}
std::uint32_t MenuKit::exeByte(std::uint32_t address) const {
  const auto* image = imageOf(context_);
  return image != nullptr ? image->byte(address) : 0u;
}
float MenuKit::exeReal(std::uint32_t address) const {
  const auto* image = imageOf(context_);
  return image != nullptr ? image->real(address) : 0.0f;
}

void MenuKit::textFaded(Site site, int font, int x, int y, std::uint32_t text, int colourId, int alpha) {
  append(view::MenuPrimitive::TextFaded, site, {asWord(font), asWord(x), asWord(y), asWord(colourId), asWord(alpha)});
  colourSave(kSaveInFaded, 0, colourId);
  colourFade(kFadeInFaded, colourId, alpha);
  const std::uint32_t colour = this->colour(kColourInFaded, colourId);
  this->text(kTextInFaded, font, x, y, text, colour);
  colourRestore(site, 0, colourId);
}

void MenuKit::tiledBackdrop() {
  for (int y = 0; y < 0x1C0; y += 4) {
    const std::uint32_t a = colour(kLineColourA, 0x80);
    const std::uint32_t b = colour(kLineColourB, 0x80);
    gradientLine(*this, kLine, 0, y, 0x280, y, a, b, 0xFFFFFF);
  }
  const std::uint32_t wash = colour(kFillColour, 0x81);
  fill(kFill, kFillRect, 0, 0, 0x280, 0x1C0, wash, 0xFFFFFF, 1);
  const int half = static_cast<std::int32_t>(word(word::kFrame)) / 2;
  const int image = half % 4 + 0x74;   // the game's truncating remainder, as C's
  for (int column = 0; column < 10; ++column)
    for (int row = 0; row < 8; ++row) sprite(kTile, image, column << 6, row << 6, 0xFFFFFF, 1, kTileTint);
}

}  // namespace kamata::ui::menu
