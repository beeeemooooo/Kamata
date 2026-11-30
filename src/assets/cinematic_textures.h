#pragma once
// The pictures the cinematic's 2D draws name, converted at load (docs/formats/CINEMATIC.md 6.5). The game's draws name a picture by a TEX0 register, which is a place in the chip's memory that a card's or the flare's chain
// filled; nothing of that memory is kept for play. Here each chain is played once, each register the tables and the code hold is read out of it as a whole texture (`readHudTexture`: the size the register says, the palette
// applied) and kept as RGBA8, and the register is replaced by the index of that texture. The tables, the plan and the frame carry the index only.
//
// The indices are in the order the registers were first resolved: `resolveCinematicWords` resolves the five cards in table order (coming, grid, flying, settled), then the flare's 14. A picture is sampled as the game's state
// sets it: bilinear and clamped both ways for the cards and the flare (docs/behaviour/cinematic.md 4.5, 4.6); that is a constant of the draw, not a property of the register.
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "assets/texture/gs_image_memory.h"
#include "core/outcome.h"
#include "core/status.h"

namespace kamata::assets {

struct CinematicTexture {
  std::uint32_t width = 0, height = 0;
  std::vector<std::uint8_t> rgba;   // width * height texels, red, green, blue, alpha, rows after rows (`toRgba8`: the game's alpha 0x80 is 255)
};

struct CinematicTextures {
  std::vector<CinematicTexture> pictures;
};

class CinematicTextureResolver {
 public:
  // `pack` is the character pack (the entry `ReleaseInfo::cinematic.characterEntry`); it must outlive the resolver.
  explicit CinematicTextureResolver(std::span<const std::uint8_t> pack) : pack_(pack) {}

  // The index of the texture the register `texture` names in card `card`'s chain (0 to 4) or in the flare's. The chain is played the first time it is asked, and a register asked twice gives the same index. Fails, saying
  // which, for a chain that does not play and a register `readHudTexture` refuses.
  core::Outcome<std::uint16_t> card(std::uint32_t card, std::uint64_t texture);
  core::Outcome<std::uint16_t> flare(std::uint64_t texture);
  core::Outcome<std::uint16_t> rings(std::uint64_t texture);   // shot 37's ring picture (section 0x8D)

  // The textures resolved so far, by index. The resolver is spent.
  CinematicTextures take();

 private:
  static constexpr std::size_t kFlareChain = 5;
  static constexpr std::size_t kRingsChain = 6;
  struct Chain {
    std::optional<gs::ImageMemory> memory;
    std::map<std::uint64_t, std::uint16_t> resolved;
  };
  core::Outcome<std::uint16_t> resolve(std::size_t chain, std::uint64_t texture);

  std::span<const std::uint8_t> pack_;
  std::array<Chain, kRingsChain + 1> chains_;
  CinematicTextures set_;
};

}  // namespace kamata::assets
