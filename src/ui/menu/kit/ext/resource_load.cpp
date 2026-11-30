#include "ui/menu/kit/ext/resource_load.h"

namespace kamata::ui::menu {

namespace {

using view::MenuPrimitive;

std::uint32_t asWord(int value) { return static_cast<std::uint32_t>(value); }

}  // namespace

int resourceLoad(MenuKit& kit, Site site, int firstEntry, int count, int heap) {
  kit.append(MenuPrimitive::ResourceLoad, site, {asWord(firstEntry), asWord(count), asWord(heap)});
  return kit.loader(site, LoaderFn::ResourceLoad, {firstEntry, count, heap});
}

void scratchText(MenuKit& kit, Site site, int font, int x, int y, std::uint32_t sourceText, int characters, std::uint32_t colour, int offset) {
  view::MenuCall& call = kit.append(MenuPrimitive::Text, site, {asWord(font), asWord(x), asWord(y), kFastBufferText + asWord(offset), colour});
  call.extra = {sourceText, asWord(characters), 0, 0};
}

int scratchTextWidth(MenuKit& kit, Site site, int font, std::uint32_t sourceText, int characters, int offset) {
  view::MenuCall& call = kit.append(MenuPrimitive::TextWidth, site, {asWord(font), kFastBufferText + asWord(offset)});
  call.extra = {sourceText, asWord(characters), 0, 0};
  return 0;
}

}  // namespace kamata::ui::menu
