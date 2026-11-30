#include "assets/cinematic_textures.h"

#include <string>

#include "assets/cinematic_pictures.h"
#include "assets/hud/hud_sheets.h"
#include "assets/texture/cpu_texture.h"

namespace kamata::assets {
namespace {
constexpr std::size_t kMaxPictures = 0xFFFF;   // the plan's index is 16 bits and the last value means none
}  // namespace

core::Outcome<std::uint16_t> CinematicTextureResolver::card(std::uint32_t card, std::uint64_t texture) {
  if (card >= kFlareChain) return core::Outcome<std::uint16_t>::failure("card " + std::to_string(card) + " is past the five");
  return resolve(card, texture);
}

core::Outcome<std::uint16_t> CinematicTextureResolver::flare(std::uint64_t texture) { return resolve(kFlareChain, texture); }

core::Outcome<std::uint16_t> CinematicTextureResolver::rings(std::uint64_t texture) { return resolve(kRingsChain, texture); }

core::Outcome<std::uint16_t> CinematicTextureResolver::resolve(std::size_t chain, std::uint64_t texture) {
  using Result = core::Outcome<std::uint16_t>;
  const std::string what = chain == kRingsChain ? std::string("the rings") : chain == kFlareChain ? std::string("the flare") : "card " + std::to_string(chain);
  Chain& c = chains_[chain];
  if (const auto found = c.resolved.find(texture); found != c.resolved.end()) return Result::success(found->second);
  if (!c.memory) {
    c.memory.emplace();
    const core::Status played = chain == kRingsChain ? playCinematicRings(pack_, *c.memory) : chain == kFlareChain ? playCinematicFlare(pack_, *c.memory) : playCinematicCard(pack_, static_cast<std::uint32_t>(chain), *c.memory);
    if (!played.ok()) {
      c.memory.reset();
      return Result::failure(played.error);
    }
  }
  const auto read = readHudTexture(*c.memory, texture);
  if (!read.ok()) return Result::failure(what + ": the register " + std::to_string(texture) + ": " + read.error);
  if (set_.pictures.size() >= kMaxPictures) return Result::failure("too many cinematic pictures");
  const auto index = static_cast<std::uint16_t>(set_.pictures.size());
  set_.pictures.push_back({read.value.width, read.value.height, toRgba8(read.value)});
  c.resolved.emplace(texture, index);
  return Result::success(index);
}

CinematicTextures CinematicTextureResolver::take() { return std::move(set_); }

}  // namespace kamata::assets
