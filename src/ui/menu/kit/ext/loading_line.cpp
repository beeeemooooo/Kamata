#include "ui/menu/kit/ext/loading_line.h"

#include "ui/menu/kit/ext/u1b_primitives.h"

namespace kamata::ui::menu::kit::ext {

void loadingLine(MenuKit& kit, const LoadingLine& line, Site colour, Site text) {
  constexpr int kColourId = 0xFB, kFont = 0, kX = 0x1AC, kY = 0x13D;
  const int frame = static_cast<std::int32_t>(kit.word(word::kFrame));
  const int quarter = (frame + (frame < 0 ? 3 : 0)) >> 2;
  const int turn = quarter - (((quarter + (quarter < 0 ? 3 : 0)) >> 2) * 4);
  const auto character = static_cast<std::int32_t>(kit.exeByte(line.spinner + static_cast<std::uint32_t>(turn)));
  const std::uint32_t formatted = u1b::bufferText(kit.context().frame, line.format, {u1b::FormatArg::number(character)});
  kit.text(text, kFont, kX, kY, formatted, kit.colour(colour, kColourId));
}

}  // namespace kamata::ui::menu::kit::ext
