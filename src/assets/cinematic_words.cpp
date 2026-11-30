#include "assets/cinematic_words.h"

#include <cmath>

namespace kamata::assets {
namespace {

// What `0x23C078` builds on its stack from the executable's tables and its own literals: the 45 colour halfwords are 64 bytes of the table, an immediate of 8 bytes, 18 more bytes of the table; the 13 texture registers are 12 of the table and
// an immediate.
constexpr std::uint64_t kFlareColourLiteral = 0x007F008F00EF00EFull;
constexpr std::uint64_t kFlareLastTexture = 0x20036A0599311AC0ull;
constexpr std::uint64_t kRingTexture = 0x2000000510005A80ull;   // the register `0x245F10` writes to TEX0_2: block 0x1A80, 16 by 16, 32-bit
constexpr std::uint64_t kFlareLightTexture = 0x2003690599311B00ull;   // the fourteenth picture, drawn at the light itself (an immediate of `0x23C078`)

}  // namespace

core::Outcome<CinematicWords> readCinematicWords(const ExecutableImage& image, const ReleaseInfo& release) {
  ImageReader reader(image);
  CinematicWords out;
  out.projectionXScale = reader.f32(release.cinematic.projectionXScale);
  out.projectionYScale = reader.f32(release.cinematic.projectionYScale);
  out.ringAngleScale = reader.f32(release.cinematic.ringAngleScale);
  out.ringOffsetY = reader.f32(release.cinematic.ringOffsetY);
  out.ringFlashStep = reader.f32(release.cinematic.ringFlashStep);
  out.ringProjectionY = reader.f32(release.cinematic.ringProjectionY);
  for (std::uint32_t i = 0; i < 3; ++i) out.fogColour[i] = static_cast<std::int32_t>(reader.u32(release.cinematic.fogColour + 4 * i));
  for (std::uint32_t i = 0; i < out.flareLight.size(); ++i) out.flareLight[i] = reader.f32(release.cinematic.flareLight + 4 * i);
  std::array<std::uint16_t, 45> colours{};
  for (std::uint32_t i = 0; i < 32; ++i) colours[i] = reader.u16(release.cinematic.flareColours + 2 * i);
  for (std::uint32_t i = 0; i < 4; ++i) colours[32 + i] = static_cast<std::uint16_t>(kFlareColourLiteral >> (16 * i));
  for (std::uint32_t i = 0; i < 9; ++i) colours[36 + i] = reader.u16(release.cinematic.flareColoursTail + 2 * i);
  for (std::uint32_t i = 0; i < 13; ++i) out.flareColours[i] = {colours[3 * i], colours[3 * i + 1], colours[3 * i + 2]};
  for (std::uint32_t i = 0; i < 12; ++i) out.flareTextures[i] = std::uint64_t{reader.u32(release.cinematic.flareTextures + 8 * i)} | (std::uint64_t{reader.u32(release.cinematic.flareTextures + 8 * i + 4)} << 32);
  out.flareTextures[12] = kFlareLastTexture;
  out.flareTextures[13] = kFlareLightTexture;
  out.flarePictures.fill(kCinematicNoPicture);
  for (std::uint32_t i = 0; i < out.particleWords.size(); ++i) out.particleWords[i] = reader.f32(release.cinematic.particleWords + 4 * i);
  if (!reader.status().ok()) return core::Outcome<CinematicWords>::failure("the cinematic's projection words: " + reader.status().error);
  for (const float f : {out.projectionXScale, out.projectionYScale, out.ringAngleScale, out.ringFlashStep, out.ringProjectionY}) {
    if (!(f > 0.0f) || !std::isfinite(f)) return core::Outcome<CinematicWords>::failure("a cinematic projection scale is not positive");
  }
  for (const float f : out.particleWords) {
    if (!std::isfinite(f)) return core::Outcome<CinematicWords>::failure("a cinematic particle word is not finite");
  }
  auto cards = readCinematicCards(image, release);
  if (!cards.ok()) return core::Outcome<CinematicWords>::failure(cards.error);
  out.cards = std::move(cards.value);
  return core::Outcome<CinematicWords>::success(std::move(out));
}

core::Status resolveCinematicWords(CinematicWords& words, CinematicTextureResolver& resolver) {
  for (std::uint32_t card = 0; card < kCinematicCards; ++card) {
    CinematicCardTable& t = words.cards.tables[card];
    const auto resolve = [&](CinematicCardPicture& p) -> core::Status {
      const auto index = resolver.card(card, p.texture);
      if (!index.ok()) return core::failed(index.error);
      p.picture = index.value;
      return core::done();
    };
    for (CinematicCardPicture& p : t.coming) {
      if (const core::Status s = resolve(p); !s.ok()) return s;
    }
    if (const core::Status s = resolve(t.grid); !s.ok()) return s;
    for (CinematicCardPicture& p : t.flying) {
      if (const core::Status s = resolve(p); !s.ok()) return s;
    }
    for (CinematicCardPicture& p : t.settled) {
      if (const core::Status s = resolve(p); !s.ok()) return s;
    }
  }
  for (std::size_t i = 0; i < words.flareTextures.size(); ++i) {
    const auto index = resolver.flare(words.flareTextures[i]);
    if (!index.ok()) return core::failed(index.error);
    words.flarePictures[i] = index.value;
  }
  const auto ring = resolver.rings(kRingTexture);
  if (!ring.ok()) return core::failed(ring.error);
  words.ringPicture = ring.value;
  return core::done();
}

}  // namespace kamata::assets
