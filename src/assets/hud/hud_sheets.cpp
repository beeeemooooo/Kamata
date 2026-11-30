#include "assets/hud/hud_sheets.h"

#include <initializer_list>
#include <span>
#include <string>

#include "assets/r5_pack.h"
#include "assets/texture/chain_interpreter.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/register_texture.h"

namespace kamata::assets {
namespace {


core::Status playHudFile(R5Archive& archive, std::uint32_t entry, gs::ChainInterpreter& interpreter) {
  const auto bytes = archive.readUnpacked(entry);
  if (!bytes.ok()) return core::failed("HUD file " + std::to_string(entry) + ": " + bytes.error);
  const auto stream = extractChainGifStream(bytes.value, DirectCodes::Either);
  if (!stream.ok()) return core::failed("HUD file " + std::to_string(entry) + ": " + stream.error);
  const core::Status played = interpreter.play(stream.value);
  if (!played.ok()) return core::failed("HUD file " + std::to_string(entry) + ": " + played.error);
  return core::done();
}


}  // namespace

core::Status composeHudCommonSection(R5Archive& archive, const HudRelease& release, std::uint32_t section, gs::ImageMemory& memory) {
  const std::string name = "HUD common file " + std::to_string(release.commonEntry);
  const auto pack = archive.readUnpacked(release.commonEntry);
  if (!pack.ok()) return core::failed(name + ": " + pack.error);
  const core::Status played = playHudPackSection(pack.value, section, memory);
  return played.ok() ? played : core::failed(name + ": " + played.error);
}

core::Status composeHudCommonSheet(R5Archive& archive, const HudRelease& release, gs::ImageMemory& common) { return composeHudCommonSection(archive, release, release.commonRaceSheetSection, common); }

core::Status composeHudMapSheet(R5Archive& archive, const HudRelease& release, std::uint32_t course, gs::ImageMemory& map) {
  if (course >= release.courseMapCount) return core::failed("HUD course map: course " + std::to_string(course) + " is not one of the " + std::to_string(release.courseMapCount) + " that have a map");
  const std::uint32_t entry = release.courseMapFirstEntry + course;
  const std::string name = "HUD course map file " + std::to_string(entry);
  const auto pack = archive.readUnpacked(entry);
  if (!pack.ok()) return core::failed(name + ": " + pack.error);
  const core::Status played = playHudPackSection(pack.value, release.courseMapSection, map);
  return played.ok() ? played : core::failed(name + ": " + played.error);
}

core::Status playHudPackSection(std::span<const std::uint8_t> pack, std::uint32_t section, gs::ImageMemory& memory) {
  const auto bytes = r5PackSection(pack, section);
  if (!bytes.ok()) return core::failed("section " + std::to_string(section) + ": " + bytes.error);
  const auto stream = extractChainGifStream(bytes.value, DirectCodes::Either);
  if (!stream.ok()) return core::failed("section " + std::to_string(section) + ": " + stream.error);
  gs::ChainInterpreter interpreter(memory);
  const core::Status played = interpreter.play(stream.value);
  return played.ok() ? played : core::failed("section " + std::to_string(section) + ": " + played.error);
}

core::Status composeHudSheets(R5Archive& archive, const HudFiles& files, HudSheets& sheets, HudLight light) {
  if (files.first == FirstFile::Tachometer) {
    gs::ChainInterpreter tachometer(sheets.tachometer);
    if (const core::Status played = playHudFile(archive, files.firstEntry, tachometer); !played.ok()) return played;
  }
  // The panel files in the order the game sends them to draw (`0x2524E0`: the file the loader keeps at +0x18, only for a lit car, then the one at +0x14: `panelEntries[1]`, then
  // `panelEntries[0]`), so that where both write the same place, the palettes at 0x1ED0 among it, the first file's are what the HUD draws with.
  gs::ChainInterpreter panels(sheets.panels);
  // Unlit: the memory a sprite is drawn from is what the last frame left: each frame ends with the second panel file (only in the dark) and then the first (the layout's `Upload` calls), so the
  // first file's palettes win (verified by the picture of an unlit frame: the other order gives a teal face where Fukami's is white). Lit: the other order, which gives Fukami's teal (a model that
  // fits the picture, hud.md 9.3: the first-file-last reading of the uploads would give white, so the original's mechanism is not known).
  const std::uint32_t order[2] = {light == HudLight::Lit ? files.panelEntries[0] : files.panelEntries[1], light == HudLight::Lit ? files.panelEntries[1] : files.panelEntries[0]};
  for (const std::uint32_t entry : order) {
    if (const core::Status played = playHudFile(archive, entry, panels); !played.ok()) return played;
  }
  return core::done();
}

core::Outcome<CpuTexture> readHudTexture(const gs::ImageMemory& memory, std::uint64_t texture) { return readRegisterTexture(memory, parseTextureRegister(texture), std::nullopt); }

}  // namespace kamata::assets
