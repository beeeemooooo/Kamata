#include "assets/hud/hud_message.h"

#include <string>
#include <utility>

#include "assets/r5_pack.h"
#include "core/byte_io.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kLongestText = 64;
constexpr char kFirstCharacter = 0x20, kLastCharacter = 0x7E;
constexpr std::uint32_t kTerminatorBack = 128;   // 32 words before the advance table: the word `0x2596B8` reads for the NUL that ends a string (the character 0 less the first, 0x20)

}  // namespace

core::Outcome<HudMeshFont> readHudMeshFont(std::span<const std::uint8_t> commonPack, const ExecutableImage& image, const HudRelease& release) {
  using Result = core::Outcome<HudMeshFont>;
  HudMeshFont font;
  const auto section = r5PackSection(commonPack, release.commonGlyphSection);
  if (!section.ok()) return Result::failure("the glyph meshes: " + section.error);
  core::ByteReader table(section.value);
  const std::uint32_t count = table.u32();
  if (!table.ok() || count != kMeshGlyphs) return Result::failure("the glyph pack holds " + std::to_string(count) + " meshes, not " + std::to_string(kMeshGlyphs));
  for (std::uint32_t i = 0; i < count; ++i) {
    const auto mesh = r5PackSection(section.value, i);
    if (!mesh.ok()) return Result::failure("glyph " + std::to_string(i) + ": " + mesh.error);
    auto read = readHudMesh(mesh.value);
    if (!read.ok()) return Result::failure("glyph " + std::to_string(i) + ": " + read.error);
    for (const HudMeshStrip& strip : read.value)
      for (const HudMeshVertex& vertex : strip.vertices)
        if (vertex.colourIndex != kGlyphColourIndex) return Result::failure("glyph " + std::to_string(i) + " has a vertex of colour index " + std::to_string(vertex.colourIndex) + ", not " + std::to_string(kGlyphColourIndex));
    font.glyphs.push_back(std::move(read.value));
  }
  ImageReader reader(image);
  for (std::uint32_t i = 0; i < font.advance.size(); ++i) font.advance[i] = reader.f32(release.meshAdvances + 4 * i);
  font.terminatorAdvance = reader.f32(release.meshAdvances - kTerminatorBack);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  return Result::success(std::move(font));
}

core::Outcome<HudMessage> readHudMessage(const ExecutableImage& image, const HudRelease& release) {
  using Result = core::Outcome<HudMessage>;
  HudMessage message;
  ImageReader reader(image);
  const auto readText = [&](std::uint32_t address, std::string& text) {   // a string of the mesh font's characters, ended within `kLongestText`
    for (std::uint32_t i = 0; i < kLongestText; ++i) {
      const char character = static_cast<char>(reader.u8(address + i));
      if (character == 0) return !text.empty();
      if (character < kFirstCharacter || character > kLastCharacter) return false;
      text.push_back(character);
    }
    return false;
  };
  const bool textRead = readText(release.messageText, message.text);
  const bool timeUpRead = readText(release.timeUpText, message.timeUp);
  for (std::uint32_t i = 0; i < kMessageScales; ++i) message.scales[i] = reader.f32(release.messageScales + 4 * i);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  if (!textRead) return Result::failure("the message string at " + std::to_string(release.messageText) + " is empty, has no end within " + std::to_string(kLongestText) + " bytes or holds a character the mesh font has no advance for");
  if (!timeUpRead) return Result::failure("the TIME UP string at " + std::to_string(release.timeUpText) + " is empty, has no end within " + std::to_string(kLongestText) + " bytes or holds a character the mesh font has no advance for");
  return Result::success(std::move(message));
}

core::Outcome<HudCountdown> readHudCountdown(const ExecutableImage& image, const HudRelease& release) {
  using Result = core::Outcome<HudCountdown>;
  HudCountdown countdown;
  ImageReader reader(image);
  bool textRead = false;
  for (std::uint32_t i = 0; i < kLongestText && !textRead; ++i) {   // the string ends at its NUL, within `kLongestText`
    const char character = static_cast<char>(reader.u8(release.goText + i));
    if (character == 0) {
      textRead = !countdown.goText.empty();
      break;
    }
    if (character < kFirstCharacter || character > kLastCharacter) break;
    countdown.goText.push_back(character);
  }
  float* const constants[kCountdownConstants] = {&countdown.ringDegree, &countdown.ringStep,    &countdown.ringHalfTurn, &countdown.ringSqueeze, &countdown.ringLength, &countdown.digitScale,
                                                  &countdown.digitDegree, &countdown.digitQuarter, &countdown.goX,         &countdown.goGrowth,    &countdown.goDegree};
  for (std::uint32_t i = 0; i < kCountdownConstants; ++i) *constants[i] = reader.f32(release.countdownConstants + 4 * i);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  if (!textRead) return Result::failure("the countdown's GO string at " + std::to_string(release.goText) + " is empty, has no end within " + std::to_string(kLongestText) + " bytes or holds a character the mesh font has no advance for");
  return Result::success(std::move(countdown));
}

}  // namespace kamata::assets
