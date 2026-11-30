#include "render/menu/menu_figure.h"

#include <algorithm>

namespace kamata::render::menu {
namespace {

constexpr float kAlphaPerFade = 3.0f / 256.0f;   // measured, open (D1266: until `0x23D038` and `0x23D918` are read; menu_figure.h `figureAlpha`)
constexpr std::int32_t kFadeTop = 48;

}  // namespace

float figureAlpha(std::int32_t fade) { return static_cast<float>(std::clamp(fade, 0, kFadeTop)) * kAlphaPerFade; }

}  // namespace kamata::render::menu
