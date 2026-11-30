#include "assets/texture/car_lod_rule.h"

namespace kamata::assets {
namespace {

using geometry::CarLodRow;

// The variant bundle's layout (car_chain_bundle.h): the first row's texels are chain `A`, its second texel chain `4 + A`; the second row's texels are `8 + B`
// with the palette section `4 + B`; the underbody's own call plays `10 + B`.
constexpr std::uint8_t kSecondTexelOffset = 4;
constexpr std::uint8_t kSecondRowTexels = 8;
constexpr std::uint8_t kSecondRowSections = 4;
constexpr std::uint8_t kUnderbodyTexels = 10;
constexpr std::uint8_t kSharedHubFace = 4;  // the part-set chain levels 1 and 2 play as well

constexpr unsigned kLevelsWithHubFaceChain = 4;  // levels below this play a hub face's chain

}  // namespace

std::vector<CarChainRef> carLodChains(const geometry::CarLodTables& tables, unsigned level) {
  std::vector<CarChainRef> refs;
  const auto row = [&](CarLodRow which) { return static_cast<std::uint8_t>(tables.id(which, level)); };
  const std::uint8_t first = row(CarLodRow::ChainSelectA), second = row(CarLodRow::ChainSelectB);
  const auto add = [&](CarChainSource source, unsigned index) { refs.push_back({source, static_cast<std::uint8_t>(index)}); };
  if (level < kCarLevelsWithSecondRow) {
    add(CarChainSource::Variant, kSecondRowTexels + second);
    add(CarChainSource::Painted, kSecondRowSections + second);
  }
  add(CarChainSource::Variant, first);
  add(CarChainSource::Painted, first);
  add(CarChainSource::Variant, kSecondTexelOffset + first);
  if (level < kLevelsWithHubFaceChain) add(CarChainSource::PartSet, level);
  if (level == 1 || level == 2) add(CarChainSource::PartSet, kSharedHubFace);
  if (level < kCarLevelsWithSecondRow) add(CarChainSource::Variant, kUnderbodyTexels + second);
  return refs;
}

}  // namespace kamata::assets
