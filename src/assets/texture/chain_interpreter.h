#pragma once
// Plays chains into an image memory: the host-to-local transfers and flat sprite fills that a chain's packets contain
// (docs/formats/GS_IMAGE_MEMORY.md, 3 to 5). The register state lives in the interpreter and carries from one chain to the next,
// as the chip's does between the packets of one context. A register the chains were never seen to write is refused by address.
#include <cstdint>
#include <span>

#include "assets/texture/gif_stream.h"
#include "assets/texture/host_transfer.h"
#include "assets/texture/sprite_fill.h"
#include "core/status.h"

namespace kamata::assets::gs {

class ChainInterpreter final : private GifSink {
 public:
  explicit ChainInterpreter(ImageMemory& memory) : transfer_(memory), fill_(memory) {}

  // Plays one chain; fails (with the message of whatever refused it) on the first thing that is not a plain transfer or fill, or
  // when the chain ends inside a transfer.
  core::Status play(std::span<const std::uint8_t> chain);

 private:
  core::Status writeRegister(std::uint32_t address, std::uint64_t value) override;
  core::Status imageData(std::span<const std::uint8_t> bytes) override { return transfer_.imageData(bytes); }

  HostTransfer transfer_;
  SpriteFill fill_;
};

}  // namespace kamata::assets::gs
