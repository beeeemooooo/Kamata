#include "assets/geometry/texture_key_text.h"

#include <cstdio>

namespace kamata::assets::geometry {

std::string textureKeyText(const TextureKey& k) {
  char text[96];
  std::snprintf(text, sizeof text, "b%04X.w%u.f%u.%ux%u.p%04X.pf%u.pl%u.po%u", k.base, k.bufferWidth, static_cast<unsigned>(k.format), 1u << k.widthLog2, 1u << k.heightLog2, k.paletteBase,
                static_cast<unsigned>(k.paletteFormat), k.paletteLinear ? 1u : 0u, k.paletteOffset);
  return text;
}

}  // namespace kamata::assets::geometry
