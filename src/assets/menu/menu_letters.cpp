#include "assets/menu/menu_letters.h"

#include <string>
#include <utility>

#include "assets/hud/hud_mesh.h"
#include "assets/r5_pack.h"
#include "assets/release.h"

namespace kamata::assets {
namespace {

constexpr char kFirstGlyphCharacter = 0x21, kLastCharacter = 0x7E, kSpace = 0x20;

MenuLetterCorner cornerOf(const HudMeshVertex& v) { return {v.x, v.y, v.z, v.colourIndex}; }

}  // namespace

core::Outcome<std::vector<MenuLetterGlyph>> readMenuMeshPack(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<std::vector<MenuLetterGlyph>>;
  const auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure("the mesh pack: " + count.error);
  std::vector<MenuLetterGlyph> glyphs;
  glyphs.reserve(count.value);
  for (std::uint32_t i = 0; i < count.value; ++i) {
    const auto section = r5PackSection(pack, i);
    if (!section.ok()) return Result::failure("mesh " + std::to_string(i) + ": " + section.error);
    const auto mesh = readHudMesh(section.value);
    if (!mesh.ok()) return Result::failure("mesh " + std::to_string(i) + ": " + mesh.error);
    MenuLetterGlyph glyph;
    glyph.strips = static_cast<std::uint32_t>(mesh.value.size());
    for (const HudMeshStrip& strip : mesh.value) {
      const std::vector<HudMeshVertex>& v = strip.vertices;
      for (std::size_t k = 0; k + 2 < v.size(); ++k) glyph.triangles.push_back({{cornerOf(v[k]), cornerOf(v[k + 1]), cornerOf(v[k + 2])}});
    }
    glyphs.push_back(std::move(glyph));
  }
  return Result::success(std::move(glyphs));
}

core::Outcome<std::vector<MenuLetterGlyph>> readMenuLetterGlyphs(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<std::vector<MenuLetterGlyph>>;
  auto glyphs = readMenuMeshPack(pack);
  if (!glyphs.ok()) return Result::failure("the letter pack: " + glyphs.error);
  if (glyphs.value.size() != kLetterGlyphs) return Result::failure("the letter pack holds " + std::to_string(glyphs.value.size()) + " meshes, not " + std::to_string(kLetterGlyphs));
  return glyphs;
}

core::Outcome<MenuLetters> readMenuLetters(GameFiles& game, const ExecutableImage& image) {
  using Result = core::Outcome<MenuLetters>;
  const ReleaseInfo& release = game.release();
  const MenuRelease& menu = release.menu;
  if (menu.letterEntryCount != kLetterMeshSlots.size()) return Result::failure("the release names " + std::to_string(menu.letterEntryCount) + " letter entries, the loader stores " + std::to_string(kLetterMeshSlots.size()));
  MenuLetters letters;
  ImageReader reader(image);
  for (std::int32_t f = 0; f < kLetterFontSlots; ++f) {
    MenuLetterFont& font = letters.fonts[static_cast<std::size_t>(f)];
    const std::uint32_t table = release.hud.meshAdvances + kLetterAdvanceStride * static_cast<std::uint32_t>(f);
    for (std::uint32_t i = 0; i < kLetterAdvances; ++i) font.advance[i] = reader.f32(table + 4 * i);
    font.terminatorAdvance = reader.f32(table - kLetterTerminatorBack);
  }
  letters.verticalSqueeze = reader.f32(release.loader.globalPointer - kLetterSqueezeBelowGlobalPointer);
  if (!reader.status().ok()) return Result::failure("the letters' tables: " + reader.status().error);
  for (std::size_t i = 0; i < kLetterMeshSlots.size(); ++i) {
    const std::uint32_t entry = menu.letterFirstEntry + static_cast<std::uint32_t>(i);
    const auto bytes = game.archive().readUnpacked(entry);
    if (!bytes.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + bytes.error);
    auto glyphs = readMenuLetterGlyphs(bytes.value);
    if (!glyphs.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + glyphs.error);
    MenuLetterFont& font = letters.fonts[static_cast<std::size_t>(kLetterMeshSlots[i])];
    font.entry = entry;
    font.glyphs = std::move(glyphs.value);
  }
  return Result::success(std::move(letters));
}

core::Outcome<const MenuLetterGlyph*> menuLetterGlyph(const MenuLetters& letters, std::int32_t font, char character) {
  using Result = core::Outcome<const MenuLetterGlyph*>;
  if (font < 0 || font >= kLetterFontSlots) return Result::failure("font " + std::to_string(font) + " is not one of the " + std::to_string(kLetterFontSlots));
  if (character < kSpace || character > kLastCharacter) return Result::failure("the character " + std::to_string(static_cast<int>(character)) + " has no glyph or advance in the letter tables");
  if (character == kSpace) return Result::success(nullptr);
  const MenuLetterFont& f = letters.fonts[static_cast<std::size_t>(font)];
  if (f.glyphs.size() != kLetterGlyphs) return Result::failure("font " + std::to_string(font) + " has no meshes (the menus' loader fills the fonts 0, 2 and 3)");
  return Result::success(&f.glyphs[static_cast<std::size_t>(character - kFirstGlyphCharacter)]);
}

}  // namespace kamata::assets
