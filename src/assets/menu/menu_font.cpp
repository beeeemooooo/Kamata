#include "assets/menu/menu_font.h"

#include <string>

namespace kamata::assets {

core::Outcome<MenuFontName> menuFontName(std::int32_t number) {
  using Result = core::Outcome<MenuFontName>;
  const bool fixed = number >= kFirstFixedPointFont;
  const std::int32_t descriptor = fixed ? number - kFixedPointOffset : number;
  if (number < 0 || descriptor >= kMenuFontDescriptors) return Result::failure("font " + std::to_string(number) + " names no descriptor of the " + std::to_string(kMenuFontDescriptors) + " the executable holds");
  return Result::success({descriptor, fixed});
}

}  // namespace kamata::assets
