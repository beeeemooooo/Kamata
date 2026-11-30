#pragma once
// One picture out of an archive entry that is one plain chain of image transfers and fills (the menus' platform glow, the menus' environment maps: docs/formats/MENU_REFLECTION.md): the chain played into an
// image memory of its own (all zero first) and the picture read back through a texture register, as the game's draw reads it. The memory is dropped with the call.
#include <cstdint>
#include <string_view>

#include "assets/game_files.h"
#include "assets/texture/cpu_texture.h"
#include "core/outcome.h"

namespace kamata::assets {

// Reads entry `entry`, plays its chain (high or low priority direct codes) and reads `tex0`'s picture. Fails with `what` and the entry named for an entry the archive refuses, a chain that is more than
// plain transfers and fills, or a register the readback refuses.
core::Outcome<CpuTexture> loadChainFilePicture(GameFiles& game, std::uint32_t entry, std::uint64_t tex0, std::string_view what);

}  // namespace kamata::assets
