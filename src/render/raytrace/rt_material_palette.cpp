#include "render/raytrace/rt_material_palette.h"

#include <cstdio>
#include <string_view>

namespace kamata::render {

namespace {

// The Classes view's colours (Kamata's, for reading the view only): one per class, then the two that are not a class. RGB, 0xRRGGBB.
constexpr std::uint32_t kClassColours[kMaterialClasses] = {
    0x50505A,  // asphalt
    0xF5F5F5,  // road_paint
    0xAAAAAA,  // concrete
    0xDC2828,  // metal_painted
    0x78C8E6,  // metal_bare
    0x3C78FF,  // glass
    0x28A03C,  // foliage
    0x8C5F32,  // rock_soil
    0x96DC3C,  // grass
    0x00C8C8,  // water
    0xFF9614,  // signage
    0xC850C8,  // cloth
    0xFFF03C,  // emissive
    0xB4AAFF,  // sky
    0xFF82AA,  // mixed
};
constexpr std::uint32_t kUnclassifiedColour = 0xFF00FF;   // a texture no signal and no label reached (the fallback values apply)
constexpr std::uint32_t kNoDataColour = 0x808000;         // olive: the view has no palette for this scene, or a material is outside it (not a class, not a result)
constexpr std::uint32_t kNoHitColour = 0x05050F;          // the shader's miss colour
constexpr std::uint32_t kUntexturedColour = 0x3C1E1E;     // a material with no texture (the vertex colour alone)

std::uint32_t packRgb(std::uint32_t rgb) { return 0xFF000000u | ((rgb & 0xFFu) << 16) | (rgb & 0xFF00u) | ((rgb >> 16) & 0xFFu); }   // 0xRRGGBB to RGBA8 (R in the low byte)

}  // namespace

std::vector<std::uint32_t> rtMaterialPalette(const Scene& scene, const MaterialTable& table) {
  std::vector<std::uint32_t> palette(scene.materials.size());
  for (std::size_t m = 0; m < palette.size(); ++m) {
    if (scene.materials[m].texture == kNoTexture) {
      palette[m] = packRgb(kUntexturedColour);
      continue;
    }
    const TextureClass c = table.ofMaterial(scene, MaterialId{static_cast<std::uint32_t>(m)});
    palette[m] = packRgb(c.source == ClassSource::Fallback ? kUnclassifiedColour : kClassColours[static_cast<std::size_t>(c.classId)]);
  }
  return palette;
}

std::string rtMaterialLegend() {
  std::string text = "rt-debug materials legend:\n";
  const auto line = [&text](std::uint32_t rgb, std::string_view name) {
    char hex[16];
    std::snprintf(hex, sizeof hex, "#%06X ", rgb);
    text += std::string("  ") + hex + std::string(name) + "\n";
  };
  for (std::size_t k = 0; k < kMaterialClasses; ++k) line(kClassColours[k], className(static_cast<MaterialClass>(k)));
  line(kUnclassifiedColour, "unclassified (a texture with no signal and no label: the fallback values)");
  line(kUntexturedColour, "no texture (the vertex colour alone)");
  line(kNoDataColour, "no palette, or a material outside it (the view was not given this scene's palette)");
  line(kNoHitColour, "no hit");
  return text;
}

}  // namespace kamata::render
