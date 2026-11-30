#include "assets/cinematic_pictures.h"

#include <string>

#include "assets/cinematic_cameras.h"
#include "assets/cinematic_shots.h"
#include "assets/lha_decoder.h"
#include "assets/r5_pack.h"
#include "assets/texture/chain_interpreter.h"
#include "assets/texture/transfer_tag.h"
#include "core/byte_io.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kTagBytes = 16;
constexpr std::size_t kMaxCardBytes = 1u << 20;   // the cards unpack to 84 to 140 KB

core::Outcome<CinematicPictures> readChainSection(std::span<const std::uint8_t> chain, const std::string& what) {
  using Result = core::Outcome<CinematicPictures>;
  const auto packets = chainPackets(chain);
  if (!packets.ok()) return Result::failure(what + ": " + packets.error);
  return readPictureStream(packets.value, what);
}

core::Outcome<std::span<const std::uint8_t>> section(std::span<const std::uint8_t> pack, std::uint32_t index) {
  using Result = core::Outcome<std::span<const std::uint8_t>>;
  const auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure(count.error);
  if (count.value != kCharacterPackSections) return Result::failure("the character pack holds " + std::to_string(count.value) + " sections, not " + std::to_string(kCharacterPackSections));
  return r5PackSection(pack, index);
}

core::Status playChain(std::span<const std::uint8_t> chain, const std::string& what, gs::ImageMemory& memory) {
  const auto packets = chainPackets(chain);
  if (!packets.ok()) return core::failed(what + ": " + packets.error);
  gs::ChainInterpreter interpreter(memory);
  const core::Status played = interpreter.play(packets.value);
  return played.ok() ? played : core::failed(what + ": " + played.error);
}

}  // namespace

core::Outcome<std::vector<std::uint8_t>> chainPackets(std::span<const std::uint8_t> chain) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  std::vector<std::uint8_t> packets;
  std::size_t at = 0;
  while (at + kTagBytes <= chain.size()) {
    const TransferTag tag = decodeTransferTag(core::ByteReader(chain.subspan(at, 4)).u32());
    if (!tag.plain) return Result::failure("a tag at " + std::to_string(at) + " has flags");
    if (tag.kind == kTagReturn) {
      if (tag.quadwords != 0 || at + kTagBytes != chain.size()) return Result::failure("the return tag is not the last 16 bytes");
      return Result::success(std::move(packets));
    }
    if (tag.kind != kTagCount) return Result::failure("a tag at " + std::to_string(at) + " is of kind " + std::to_string(tag.kind));
    const std::size_t bytes = std::size_t{tag.quadwords} * 16;
    if (at + kTagBytes + bytes > chain.size()) return Result::failure("the data of the tag at " + std::to_string(at) + " passes the end");
    packets.insert(packets.end(), chain.begin() + static_cast<std::ptrdiff_t>(at + kTagBytes), chain.begin() + static_cast<std::ptrdiff_t>(at + kTagBytes + bytes));
    at += kTagBytes + bytes;
  }
  return Result::failure("the chain has no return tag");
}

core::Outcome<CinematicPictures> readCinematicCard(std::span<const std::uint8_t> pack, std::uint32_t card) {
  using Result = core::Outcome<CinematicPictures>;
  const std::string what = "card " + std::to_string(card);
  if (card >= kCinematicCards) return Result::failure(what + " is past the five");
  const auto packed = section(pack, kCardFirstSection + card);
  if (!packed.ok()) return Result::failure(what + ": " + packed.error);
  const auto chain = lhaDecode(packed.value, kMaxCardBytes);
  if (!chain.ok()) return Result::failure(what + ": " + chain.error);
  return readChainSection(chain.value, what);
}

core::Status playCinematicCard(std::span<const std::uint8_t> pack, std::uint32_t card, gs::ImageMemory& memory) {
  const std::string what = "card " + std::to_string(card);
  if (card >= kCinematicCards) return core::failed(what + " is past the five");
  const auto packed = section(pack, kCardFirstSection + card);
  if (!packed.ok()) return core::failed(what + ": " + packed.error);
  const auto chain = lhaDecode(packed.value, kMaxCardBytes);
  if (!chain.ok()) return core::failed(what + ": " + chain.error);
  return playChain(chain.value, what, memory);
}

core::Status playCinematicFlare(std::span<const std::uint8_t> pack, gs::ImageMemory& memory) {
  const auto data = section(pack, kFlareSection);
  if (!data.ok()) return core::failed("the flare: " + data.error);
  return playChain(data.value, "the flare", memory);
}

core::Status playCinematicRings(std::span<const std::uint8_t> pack, gs::ImageMemory& memory) {
  const auto data = section(pack, kRingsSection);
  if (!data.ok()) return core::failed("the rings: " + data.error);
  return playChain(data.value, "the rings", memory);
}

core::Outcome<CinematicPictures> readCinematicBanner(std::span<const std::uint8_t> pack) {
  const auto data = section(pack, kBannerSection);
  if (!data.ok()) return core::Outcome<CinematicPictures>::failure("the banner: " + data.error);
  return readChainSection(data.value, "the banner");
}

core::Outcome<CinematicPictures> readCinematicFlare(std::span<const std::uint8_t> pack) {
  const auto data = section(pack, kFlareSection);
  if (!data.ok()) return core::Outcome<CinematicPictures>::failure("the flare: " + data.error);
  return readChainSection(data.value, "the flare");
}

}  // namespace kamata::assets
