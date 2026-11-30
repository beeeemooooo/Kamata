#pragma once
// A texture the renderer holds, by a logical id assigned when the assets are prepared (never a descriptor slot, which the executor's retire queue
// reuses by GPU timing, K3 plan 3.4). The ids below `kFirstHudTexture` are the renderer's own (course, cars, sky), numbered in the order of the
// scene's tables; the ids from it up are the 2D layer's, made and numbered by whoever owns the HUD's textures (R5), in the order it chooses and
// deterministically (the command stream's hash contains them; render-layer2d.md 4).
#include <cstdint>

namespace kamata::render {

enum class TextureId : std::uint32_t {};
constexpr TextureId kNoTexture{0xFFFFFFFFu};  // no texture: a flat colour
constexpr TextureId kFirstHudTexture{0x80000000u};
// Layer2d version 5 (K8 U6): two pictures a pass draws and hands to the HUD pass for one frame (the menus' course card's two trail buffers), not sheets of the HUD. Just below `kNoTexture`; the race's frame
// builder refuses them, and the HUD pass refuses a layer that names one it was not given.
constexpr TextureId kBoundPicture0{0xFFFFFFFDu};
constexpr TextureId kBoundPicture1{0xFFFFFFFEu};
constexpr std::uint32_t kBoundPictures = 2;
constexpr bool isBoundPicture(TextureId id) { return id == kBoundPicture0 || id == kBoundPicture1; }
constexpr std::uint32_t boundPictureIndex(TextureId id) { return static_cast<std::uint32_t>(id) - static_cast<std::uint32_t>(kBoundPicture0); }
constexpr bool isHudTexture(TextureId id) { return static_cast<std::uint32_t>(id) >= static_cast<std::uint32_t>(kFirstHudTexture) && id != kNoTexture && !isBoundPicture(id); }

}  // namespace kamata::render
