#include "load/sound_levels_load.h"

#include <string>

#include "load/code_word.h"
#include "load/decibel_levels.h"

namespace kamata::load {
namespace {

// The US release's template: for each ramp the place of the `ori rt,zero,imm` that makes its base and the place of the `sw` that stores it into the table of bases at 0x1E36780 (`$s6` is the
// table's high half, made by the `lui` at kHigh; `$t0` is `$s6 + 0x6780`, made by the `addiu` at kLow; ramp 0's store is through `$s6` with the offset 0x6780, the others through `$t0`).
struct Base {
  std::uint32_t source, store, storeBase, storeOffset;
};
constexpr std::uint32_t kRegisterT0 = 8, kRegisterS6 = 22;
constexpr std::array<Base, sim::kLevelRamps> kBases = {{{0x29bf8c, 0x29c130, kRegisterS6, 0x6780}, {0x29bf84, 0x29bfb0, kRegisterT0, 4}, {0x29bf94, 0x29bfbc, kRegisterT0, 8}, {0x29bfc8, 0x29c134, kRegisterT0, 12}}};
constexpr std::uint32_t kHigh = 0x29be84, kLow = 0x29be9c, kTableHigh = 0x1E3, kTableLow = 0x6780;
constexpr std::uint32_t kSelectorBase = 0x334380;  // the options' selector bytes (data: the defaults the executable holds)

}  // namespace

core::Outcome<sim::RampLevels> loadRampLevels(const assets::ExecutableImage& image) {
  using Result = core::Outcome<sim::RampLevels>;
  assets::ImageReader reader(image);
  const auto mismatch = [&](std::uint32_t pc, const char* what) {
    return Result::failure(std::string("the function that sets the sound levels' bases is not the one this release's template describes: ") + what + " at " + codePlace(pc));
  };
  const CodeWord high = decodeCodeWord(reader, kHigh), low = decodeCodeWord(reader, kLow);
  if (high.op != kOpLui || high.rt != kRegisterS6 || high.imm != kTableHigh) return mismatch(kHigh, "the table's high half is not made by a lui");
  if (low.op != kOpAddiu || low.rs != kRegisterS6 || low.rt != kRegisterT0 || low.imm != kTableLow) return mismatch(kLow, "the table's address is not completed by an addiu of the low half");
  sim::RampLevels levels;
  for (std::size_t ramp = 0; ramp < kBases.size(); ++ramp) {
    const Base& b = kBases[ramp];
    const CodeWord source = decodeCodeWord(reader, b.source), store = decodeCodeWord(reader, b.store);
    if (source.op != kOpOri || source.rs != 0) return mismatch(b.source, "a base that is not an ori from zero");
    if (store.op != kOpSw || store.rs != b.storeBase || store.rt != source.rt || store.imm != b.storeOffset) return mismatch(b.store, "a store that is not of that base into the table");
    const std::int32_t base = static_cast<std::int32_t>(source.imm);
    if (ramp == sim::kLevelRamps - 1) levels.table[ramp].fill(static_cast<std::uint16_t>(base));  // ramp 3: every step is the base
    else {
      const auto steps = decibelLevels(base);
      if (!steps.ok()) return Result::failure(steps.error);
      levels.table[ramp] = steps.value;
    }
    const std::uint8_t selector = reader.u8(kSelectorBase + static_cast<std::uint32_t>(ramp));
    if (selector >= sim::kLevelSteps) return Result::failure("the options' volume setting of ramp " + std::to_string(ramp) + " is " + std::to_string(selector) + ", beyond the table of " + std::to_string(sim::kLevelSteps) + " steps");
    levels.selector[ramp] = selector;
  }
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  return Result::success(levels);
}

}  // namespace kamata::load
