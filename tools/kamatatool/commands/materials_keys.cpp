#include "commands/materials_keys.h"

#include "assets/geometry/texture_key_text.h"

namespace kamata::tool {

std::string keyName(const assets::geometry::TextureKey& k) { return assets::geometry::textureKeyText(k); }

const char* alphaName(render::AlphaProfile a) {
  switch (a) {
    case render::AlphaProfile::Opaque: return "opaque";
    case render::AlphaProfile::CutOut: return "cutout";
    case render::AlphaProfile::Blended: return "blended";
    case render::AlphaProfile::Unknown: break;
  }
  return "unknown";
}

std::string evidenceText(const render::TextureEvidence& e) {
  std::string text = "uses=" + std::to_string(e.uses);
  for (std::size_t r = 1; r < render::kSignalRules; ++r)
    if (e.hits[r] != 0) text += ';' + std::string(render::ruleName(static_cast<render::SignalRule>(r))) + '=' + std::to_string(e.hits[r]);
  return text;
}

}  // namespace kamata::tool
