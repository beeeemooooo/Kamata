// The loader of tests/v1/sim_image.h over the oracle's snapshots (docs/formats/ORACLE_TREE.md): for the entry and the exit image of every call,
// the image is loaded into a `SimState`, stored into a copy of the image, and the copy must equal the image byte for byte (simstate.md 5.2:
// `toImage(fromImage(x)) == x` over every byte the maps cover; the bytes they do not cover are untouched, so the whole image is compared). The state
// loaded from the copy must be the same bytes as the first. Exit 0 all equal, 1 a difference or a loader error, 2 a read error, 77 no snapshot file.
//
//   v1_sim_image_check <tree.kotr> [--ticks N]
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/float_bits.h"
#include "oracle_import/oracle_tree.h"
#include "sim/car_build.h"
#include "sim/car_physics.h"
#include "sim_image.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::v1::ImageMemory;

constexpr int kExitSkip = 77;

struct Totals {
  unsigned images = 0;
  unsigned differing = 0;
  unsigned loader_errors = 0;
  std::size_t covered_bytes = 0;  // bytes of the image the maps cover (the same in every call)
  unsigned car_refs = 0;  // ref words of the aggregate that became pool indices
};

// Checks one image; returns false and prints the first differences when the round trip is not the identity.
bool checkImage(const char* what, unsigned call, std::span<const std::uint8_t> ram, std::span<const std::uint8_t> scratchpad, Totals& totals) {
  std::vector<std::uint8_t> ramCopy(ram.begin(), ram.end()), scratchCopy(scratchpad.begin(), scratchpad.end());
  kamata::v1::clearUnreadEnvelopeBits({ramCopy, scratchCopy});  // the one bit of the image that no field of the state holds
  std::vector<std::string> errors;
  const auto first = kamata::v1::loadState({ramCopy, scratchCopy}, errors);
  for (const std::string& error : errors) {
    if (totals.loader_errors++ < 3) std::printf("call %u %s: %s\n", call, what, error.c_str());
  }
  for (std::uint32_t ref : first->race.allCars) totals.car_refs += ref != 0 && ref <= kamata::sim::kMaxRaceCars;
  // Store over the copy with every byte the maps cover changed first, so that the store has to write them all.
  std::vector<std::uint8_t> ramTest(ramCopy), scratchTest(scratchCopy);
  kamata::v1::storeState(*first, {ramTest, scratchTest});
  ++totals.images;
  bool same = ramTest == ramCopy && scratchTest == scratchCopy;
  if (!same) {
    std::size_t shown = 0;
    for (std::size_t i = 0; i < ramTest.size() && shown < 4; ++i)
      if (ramTest[i] != ramCopy[i]) {
        std::printf("call %u %s: RAM 0x%08zx is %02x, was %02x\n", call, what, i, ramTest[i], ramCopy[i]);
        ++shown;
      }
    for (std::size_t i = 0; i < scratchTest.size() && shown < 4; ++i)
      if (scratchTest[i] != scratchCopy[i]) {
        std::printf("call %u %s: scratchpad 0x%04zx is %02x, was %02x\n", call, what, i, scratchTest[i], scratchCopy[i]);
        ++shown;
      }
  }
  // The store has to write every byte the maps cover: into an all-zero image and into an all-ones one, the bytes that agree are the covered ones, and
  // they must be the image's.
  std::vector<std::uint8_t> zeroRam(ram.size(), 0x00), onesRam(ram.size(), 0xFF), zeroScratch(scratchpad.size(), 0x00), onesScratch(scratchpad.size(), 0xFF);
  kamata::v1::storeState(*first, {zeroRam, zeroScratch}, {ramCopy, scratchCopy});
  kamata::v1::storeState(*first, {onesRam, onesScratch}, {ramCopy, scratchCopy});
  std::size_t covered = 0;
  for (std::size_t i = 0; i < ramCopy.size(); ++i)
    if (zeroRam[i] == onesRam[i]) {
      ++covered;
      if (zeroRam[i] != ramCopy[i] && same) {
        std::printf("call %u %s: RAM 0x%08zx is stored as %02x, was %02x\n", call, what, i, zeroRam[i], ramCopy[i]);
        same = false;
      }
    }
  for (std::size_t i = 0; i < scratchCopy.size(); ++i)
    if (zeroScratch[i] == onesScratch[i]) {
      ++covered;
      if (zeroScratch[i] != scratchCopy[i] && same) {
        std::printf("call %u %s: scratchpad 0x%04zx is stored as %02x, was %02x\n", call, what, i, zeroScratch[i], scratchCopy[i]);
        same = false;
      }
    }
  totals.covered_bytes = covered;
  // The specifications of the cars in play are in the form after the original's one-time scaling of the handling record (the flag word of the image is
  // set), which is what lets the car build leave the specification as it is (setup-and-seed 4.2): the specifications nobody uses still have it clear, and
  // loadData scales those, so that every specification of SimData has it set.
  std::vector<std::string> dataErrors;
  const auto data = kamata::v1::loadData({ramCopy, scratchCopy}, dataErrors);
  for (const std::string& error : dataErrors) {
    if (totals.loader_errors++ < 3) std::printf("call %u %s: %s\n", call, what, error.c_str());
  }
  // The specification ref of each car in play (the loader turned the address into a ref) names a specification of SimData, and it is scaled.
  for (std::int32_t i = 0; i < first->race.carCount && i < kamata::sim::kMaxRaceCars; ++i) {
    const kamata::sim::CarBody& body = data->carBodies[static_cast<std::size_t>(i)];
    const std::uint32_t ref = kamata::sim::specRefOfPart(body.spec);
    const bool parts = kamata::sim::partOfRef(body.spec) == kamata::sim::SpecPart::Whole &&
                       kamata::sim::specRefOfPart(body.handling) == ref && kamata::sim::partOfRef(body.handling) == kamata::sim::SpecPart::Handling &&
                       kamata::sim::specRefOfPart(body.engineData) == ref && kamata::sim::partOfRef(body.engineData) == kamata::sim::SpecPart::Engine;
    const kamata::v1::ImageMemory image{ramCopy, scratchCopy};
    const std::uint32_t flagAt = ref == 0 || ref > kamata::sim::kSpecCount ? 0 : kamata::v1::image_detail::specPlaces(image).data[ref - 1];
    const bool scaledInImage = flagAt != 0 && kamata::v1::image_detail::readWord(image, flagAt + 0xEC) != 0;
    if (!kamata::sim::isSpecRef(ref) || !parts || !scaledInImage || data->specs[ref - 1].handlingScaled == 0) {
      std::printf("call %u %s: car %d has refs to a specification that are not one of the hub's tables, or one that has not been scaled\n", call, what, i);
      same = false;
      break;
    }
  }
  // The game's constants the car build uses (gp - 0x799C .. - 0x797C) are the values of kGameCarBuildConstants and kGameCarPhysicsConstants.
  const auto gpWord = [&](std::uint32_t below) {
    return kamata::core::bitsToFloat(kamata::v1::image_detail::readWord({ramCopy, scratchCopy}, kamata::v1::image_layout::kGlobalPointer - below));
  };
  const kamata::sim::CarBuildConstants build = kamata::sim::kGameCarBuildConstants;
  const kamata::sim::CarPhysicsConstants physics = kamata::sim::kGameCarPhysicsConstants;
  const float expected[] = {build.rideBias, build.snapLimit, build.rearInset, physics.inertiaYZ, physics.inertiaX, physics.damperNumerator,
                            physics.damperDivisor, physics.springNumerator, physics.handlingScale};
  for (std::uint32_t k = 0; k < 9; ++k)
    if (kamata::core::floatToBits(gpWord(0x799C - 4 * k)) != kamata::core::floatToBits(expected[k])) {
      std::printf("call %u %s: the game's constant at gp - 0x%X is not the one in the car build's tables\n", call, what, 0x799C - 4 * k);
      same = false;
      break;
    }
  std::vector<std::string> again;
  const auto second = kamata::v1::loadState({ramTest, scratchTest}, again);
  if (!kamata::sim::sameBytes(*first, *second)) {
    std::printf("call %u %s: the state loaded from the stored image is not the state\n", call, what);
    same = false;
  }
  if (!same) ++totals.differing;
  return same;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v1_sim_image_check <tree.kotr> [--ticks N]\n");
    return 2;
  }
  unsigned max_calls = 0xFFFFFFFFu;
  for (int i = 2; i + 1 < argc; ++i)
    if (std::strcmp(argv[i], "--ticks") == 0) max_calls = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::printf("SKIP: no snapshot file at %s\n", argv[1]);
    return kExitSkip;
  }
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s\n", opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  Totals totals;
  TreeRecord record;
  unsigned call = 0;
  while (call < max_calls && reader.next(record)) {
    const bool entry = record.kind == kamata::oracle_import::TreeRecordKind::Entry;
    checkImage(entry ? "entry" : "exit", call, reader.ram(), reader.scratchpad(), totals);
    if (!entry) ++call;
  }
  std::printf("%u images of %u calls: %u differ, %u loader errors, %zu bytes covered by the maps, %u pool references in the hub's car list\n", totals.images,
              call, totals.differing, totals.loader_errors, totals.covered_bytes, totals.car_refs);
  return totals.differing == 0 && totals.loader_errors == 0 ? 0 : 1;
}
