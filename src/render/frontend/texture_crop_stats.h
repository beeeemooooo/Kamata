#pragma once
// What the texture crop did to a scene's textures (docs/status/k8/memory.md P1; texture_crop.h plans and applies it): small, so that the scene's preparation can return it with the scene
// (`prepareSceneAndCrops`) without its callers including the planner.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace kamata::render {

// What the plan is made for. `wholeRepeatAxes` (the player's texture filtering is on): a texture with a repeating axis is kept whole. The anisotropic read of such a texture takes up to 16 taps along its long axis at the level the
// gradient asks for, over a chain extended to one texel (`extendTextureMips`), and the rectangle's border is a few texels of the authored chain's last level: at the rectangle's edge the taps and the added coarse levels would clamp to the rectangle's edge
// where a repeating surface goes on with the texture's own next texels, a seam inside a tile. A clamped axis has no such seam (the clamp is the game's: the picture's edge), so only the repeating axes give up their crop (the other choice, cutting with the
// full chain's level count, aligns every rectangle to the whole texture: no crop at all, about a gigabyte more a race).
struct CropOptions {
  bool wholeRepeatAxes = false;
};

// Why a texture is kept whole.
enum class KeptWhole : std::uint8_t { Unsampled, OtherSampler, ShiftedCoordinates, RegionRepeat, RepeatPastEdge, NotPowerOfTwo, NoSmaller, FilteredRepeat, Count };
const char* keptWholeName(KeptWhole why);

inline constexpr std::size_t kKeptWholeReasons = static_cast<std::size_t>(KeptWhole::Count);

// How many textures were cut and how many kept whole (by why), and the RGBA8 bytes of their levels whole and as the scene holds them, the course's textures (expanded from the assets' indexed
// textures, in their rectangles) apart from the others (the cars', the scenery's, the effects' and the menus').
struct TextureCropStats {
  struct Bytes {
    std::uint64_t whole = 0, held = 0;
  };
  std::size_t cropped = 0;
  std::array<std::size_t, kKeptWholeReasons> keptWhole{};
  std::array<std::uint64_t, kKeptWholeReasons> keptWholeBytes{};
  Bytes course, other;
  std::size_t variantTextures = 0;        // the animated props' textures added after the crop (`addAnimatedVariants`): one per distinct picture a patch's chain makes of a rectangle
  std::uint64_t variantBytes = 0;         // their RGBA8 bytes (not in `course` or `other`)
  std::string summary() const;   // one line
};

}  // namespace kamata::render
