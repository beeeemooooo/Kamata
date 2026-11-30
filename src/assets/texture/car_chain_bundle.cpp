#include "assets/texture/car_chain_bundle.h"

#include <string>

#include "assets/texture/car_section_stream.h"

namespace kamata::assets {

core::Outcome<std::vector<std::uint8_t>> carBundleChain(std::span<const std::uint8_t> entry, std::size_t expected, std::size_t index) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  const auto word = [&](std::size_t at) { return std::size_t{entry[at]} | std::size_t{entry[at + 1]} << 8 | std::size_t{entry[at + 2]} << 16 | std::size_t{entry[at + 3]} << 24; };
  if (entry.size() < 4 || word(0) != expected) return Result::failure("a bundle of " + std::to_string(entry.size() < 4 ? 0 : word(0)) + " chains, not " + std::to_string(expected));
  if (index >= expected) return Result::failure("chain " + std::to_string(index) + " of a bundle of " + std::to_string(expected));
  const std::size_t table = 4 + 4 * expected;
  if (entry.size() < table) return Result::failure("a bundle whose table runs past the end of the entry");
  const std::size_t at = word(4 + 4 * index);
  if (at < table || at >= entry.size()) return Result::failure("chain " + std::to_string(index) + " of a bundle starts at " + std::to_string(at) + ", outside the entry");
  auto stream = carChainStream(entry, at, 0, nullptr);
  if (!stream.ok()) return Result::failure("chain " + std::to_string(index) + " of a bundle: " + stream.error);
  return stream;
}

}  // namespace kamata::assets
