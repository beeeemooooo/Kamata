#include "assets/menu/menu_lattice_art.h"

#include <bit>
#include <optional>
#include <string>

#include "assets/texture/chain_interpreter.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/register_texture.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kLui = 0x0F, kOri = 0x0D, kSpecial = 0x00, kDsllFunction = 0x38, kShift16 = 16;
constexpr std::int32_t kOvalWidth = 128, kOvalHeight = 154;   // the cells use s 0 to 0.5 of 256 and t 0 to 0.6 of 256

std::uint32_t opOf(std::uint32_t i) { return i >> 26; }
bool isDsll16(std::uint32_t i) { return opOf(i) == kSpecial && (i & 0x3F) == kDsllFunction && ((i >> 6) & 31) == kShift16; }

}  // namespace

core::Outcome<std::uint64_t> readLatticeTextureRegister(const ExecutableImage& image, const MenuRelease& release) {
  using Result = core::Outcome<std::uint64_t>;
  ImageReader reader(image);
  std::uint32_t w[6];
  for (std::uint32_t i = 0; i < 6; ++i) w[i] = reader.u32(release.latticeTextureCode + 4 * i);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  if (opOf(w[0]) != kLui || opOf(w[1]) != kOri || !isDsll16(w[2]) || opOf(w[3]) != kOri || !isDsll16(w[4]) || opOf(w[5]) != kOri) {
    return Result::failure("the lattice's texture register is not built by lui, ori, dsll, ori, dsll, ori at the release's address");
  }
  std::uint64_t value = w[0] & 0xFFFF;
  value = (value << 16) | (w[1] & 0xFFFF);
  value = (value << 16) | (w[3] & 0xFFFF);
  value = (value << 16) | (w[5] & 0xFFFF);
  return Result::success(value);
}

core::Outcome<LatticeArt> readLatticeArt(GameFiles& game, const ExecutableImage& image) {
  using Result = core::Outcome<LatticeArt>;
  const MenuRelease& release = game.release().menu;
  LatticeArt art;
  const auto reg = readLatticeTextureRegister(image, release);
  if (!reg.ok()) return Result::failure(reg.error);
  art.textureRegister = reg.value;
  ImageReader reader(image);
  art.textureStep = std::bit_cast<float>(reader.u32(release.latticeConstants));
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  // The picture upload that writes the register's block: of the menus' chains, the first whose cell of the oval has texels that are not index 0.
  const RegisterFields fields = parseTextureRegister(reg.value);
  for (const std::uint32_t entry : release.pictureEntries) {
    const auto bytes = game.archive().readUnpacked(entry);
    if (!bytes.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + bytes.error);
    const auto stream = extractChainGifStream(bytes.value, DirectCodes::Either);
    if (!stream.ok()) continue;
    gs::ImageMemory memory(0x00);
    gs::ChainInterpreter interpreter(memory);
    if (!interpreter.play(stream.value).ok()) continue;
    const auto texture = readRegisterTexture(memory, fields, std::nullopt);
    if (!texture.ok() || !texture.value.indexed) continue;
    const CpuTexture cell = cropTexture(texture.value, 0, 0, kOvalWidth, kOvalHeight);
    bool written = false;
    for (const std::uint8_t index : cell.indices) written = written || index != 0;
    if (!written) continue;
    art.oval = sheetOfTexture(cell);
    return Result::success(std::move(art));
  }
  return Result::failure("no picture upload of the menus writes the lattice's texture at block " + std::to_string(fields.texelBlock));
}

}  // namespace kamata::assets
