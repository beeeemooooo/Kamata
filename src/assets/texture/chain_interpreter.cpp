#include "assets/texture/chain_interpreter.h"

#include <string>

#include "core/hash.h"

namespace kamata::assets::gs {

core::Status ChainInterpreter::writeRegister(std::uint32_t address, std::uint64_t value) {
  if (HostTransfer::ownsRegister(address)) return transfer_.writeRegister(address, value);
  if (SpriteFill::ownsRegister(address)) return fill_.writeRegister(address, value);
  return core::failed("chain: a write to register 0x" + core::toHexNumber(address) + ", which no chain has been seen to use");
}

core::Status ChainInterpreter::play(std::span<const std::uint8_t> chain) {
  core::Status walked = walkGifStream(chain, *this);
  if (!walked.ok()) return walked;
  if (transfer_.inProgress()) return core::failed("chain: it ends before its image transfer received all its data");
  return core::done();
}

}  // namespace kamata::assets::gs
