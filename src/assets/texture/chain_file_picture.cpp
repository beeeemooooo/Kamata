#include "assets/texture/chain_file_picture.h"

#include <string>

#include "assets/texture/chain_interpreter.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/texture/register_texture.h"

namespace kamata::assets {

core::Outcome<CpuTexture> loadChainFilePicture(GameFiles& game, std::uint32_t entry, std::uint64_t tex0, std::string_view what) {
  using Picture = core::Outcome<CpuTexture>;
  const std::string name = std::string(what) + " (entry " + std::to_string(entry) + ")";
  const auto file = game.archive().readUnpacked(entry);
  if (!file.ok()) return Picture::failure(name + ": " + file.error);
  const auto chain = extractChainGifStream(file.value, DirectCodes::Either);
  if (!chain.ok()) return Picture::failure(name + ": " + chain.error);
  gs::ImageMemory memory;
  gs::ChainInterpreter interpreter(memory);
  if (const core::Status played = interpreter.play(chain.value); !played.ok()) return Picture::failure(name + ": " + played.error);
  auto texture = readRegisterTexture(memory, parseTextureRegister(tex0), std::nullopt);
  if (!texture.ok()) return Picture::failure(name + ": " + texture.error);
  return texture;
}

}  // namespace kamata::assets
