#include "load/car_sound_load.h"

#include <optional>
#include <string>

#include "load/code_word.h"

namespace kamata::load {
namespace {

// A number the function makes into a register (`addiu rt,zero,imm` or `ori rt,zero,imm` at `source`) and stores into a table (`sw rt,4 * index(base)` at `store`).
struct Store {
  std::uint32_t index, source, store;
};

// The US release's template of the function that stores the engines' percents (D620): for each non-zero word of the table, its index and the two places. $v0 is the table's address:
// `lui $v1` at kBaseHigh (0x1E3 << 16), `addiu $v0,$v1` at kBaseLow (+0x65F0 = 0x1E365F0). The words the function stores as zero or does not store are zero.
constexpr std::array<Store, 28> kStores = {{
    {4, 0x29bde4, 0x29be10}, {6, 0x29bdd4, 0x29be60}, {7, 0x29bddc, 0x29be94}, {9, 0x29bddc, 0x29be18}, {15, 0x29bdd4, 0x29be20}, {16, 0x29bdec, 0x29be28},
    {17, 0x29bdf4, 0x29be30}, {18, 0x29bdfc, 0x29be38}, {19, 0x29bdcc, 0x29bee0}, {20, 0x29be04, 0x29be40}, {21, 0x29bdcc, 0x29bef0}, {22, 0x29be0c, 0x29be48},
    {23, 0x29bdcc, 0x29be50}, {32, 0x29be34, 0x29bf64}, {33, 0x29be3c, 0x29bf70}, {35, 0x29be44, 0x29bf80}, {36, 0x29be7c, 0x29bfd8}, {40, 0x29be74, 0x29bf90},
    {41, 0x29be8c, 0x29bfa0}, {42, 0x29be7c, 0x29bfa8}, {43, 0x29bea4, 0x29bfb4}, {44, 0x29beac, 0x29bfc4}, {80, 0x29be34, 0x29c0bc}, {81, 0x29be34, 0x29c0c0},
    {82, 0x29be34, 0x29c0c4}, {83, 0x29be34, 0x29c0ac}, {90, 0x29beb4, 0x29c10c}, {91, 0x29beb4, 0x29c0b0},
}};
constexpr std::uint32_t kBaseHigh = 0x29bdbc, kBaseLow = 0x29bdc0, kTableHigh = 0x1E3, kTableLow = 0x65F0;
constexpr std::uint32_t kRegisterV0 = 2, kRegisterV1 = 3, kRegisterA3 = 7, kRegisterT1 = 9, kRegisterGp = 28, kRegisterFp = 30;

// The US release's template of where the same function (0x29BDB8, the sound's start at boot, the table's only writer: Ghidra's cross-references of 0x1E37450 to 0x1E37460) stores the
// five ceilings of the engines' layers. $a3 is the table (`lui $t1, 0x1E3` at `high`, `addiu $a3, $t1, 0x7450` at `low`); ceilings 1 to 4 are `stores` off $a3. Ceiling 0 is made into $v1
// at `firstSource`, kept in the word gp - 0x62E0 (`sw $v1` at `firstKept`), read back into $fp at `firstReload` and stored at $t1 + 0x7450 at `firstStore`.
struct CeilingTemplate {
  std::uint32_t high = 0x29be4c, low = 0x29be54, tableLow = 0x7450;
  std::array<Store, 4> stores = {{{1, 0x29be1c, 0x29be88}, {2, 0x29bed4, 0x29bee8}, {3, 0x29bee4, 0x29bef8}, {4, 0x29befc, 0x29bf08}}};
  std::uint32_t firstSource = 0x29be14, firstKept = 0x29be58, firstReload = 0x29c0a8, firstStore = 0x29c0b8;
  std::uint32_t keptWord = 0x9D20;   // gp - 0x62E0 as the instruction's halfword (also the stream options' cue level, `kCueLevel` of sound_streams_load.cpp: D688)
};
constexpr CeilingTemplate kCeilings;

// A failure of a template: what differs and where.
struct Mismatch {
  std::uint32_t pc;
  const char* what;
};

// The table's address made by `lui high, 0x1E3` and `addiu table, high, tableLow`.
std::optional<Mismatch> checkTableAddress(assets::ImageReader& reader, std::uint32_t highPc, std::uint32_t lowPc, std::uint32_t highRegister, std::uint32_t tableRegister, std::uint32_t tableLow) {
  const CodeWord high = decodeCodeWord(reader, highPc), low = decodeCodeWord(reader, lowPc);
  if (high.op != kOpLui || high.rt != highRegister || high.imm != kTableHigh) return Mismatch{highPc, "the table's address is not made by a lui of the high half"};
  if (low.op != kOpAddiu || low.rs != highRegister || low.rt != tableRegister || low.imm != tableLow) return Mismatch{lowPc, "the table's address is not completed by an addiu of the low half"};
  return std::nullopt;
}

// The number `s` stores into the table `base` holds, or what differs from the template.
struct StoredNumber {
  std::int32_t value = 0;
  std::optional<Mismatch> mismatch;
};
StoredNumber storedNumber(assets::ImageReader& reader, const Store& s, std::uint32_t base) {
  const CodeWord source = decodeCodeWord(reader, s.source), store = decodeCodeWord(reader, s.store);
  if (!isImmediateFromZero(source)) return {0, Mismatch{s.source, "a number that is not an addiu or ori from zero"}};
  if (store.op != kOpSw || store.rs != base || store.rt != source.rt || store.imm != 4 * s.index) return {0, Mismatch{s.store, "a store that is not of that number into the table"}};
  return {immediateOf(source), std::nullopt};
}

std::string templateFailure(const char* function, const Mismatch& m) {
  return std::string("the function that ") + function + " is not the one this release's template describes: " + m.what + " at " + codePlace(m.pc);
}

}  // namespace

core::Outcome<std::array<std::int32_t, sim::kEngineNumbers>> loadEnginePercents(const assets::ExecutableImage& image) {
  using Result = core::Outcome<std::array<std::int32_t, sim::kEngineNumbers>>;
  constexpr const char* kFunction = "makes the table of engine percents";
  assets::ImageReader reader(image);
  if (const auto m = checkTableAddress(reader, kBaseHigh, kBaseLow, kRegisterV1, kRegisterV0, kTableLow)) return Result::failure(templateFailure(kFunction, *m));
  std::array<std::int32_t, sim::kEngineNumbers> percents{};
  for (const Store& s : kStores) {
    const StoredNumber n = storedNumber(reader, s, kRegisterV0);
    if (n.mismatch) return Result::failure(templateFailure(kFunction, *n.mismatch));
    percents[s.index] = n.value;
  }
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  return Result::success(percents);
}

core::Outcome<std::array<std::int32_t, 5>> loadEngineCeilings(const assets::ExecutableImage& image) {
  using Result = core::Outcome<std::array<std::int32_t, 5>>;
  constexpr const char* kFunction = "stores the engines' ceilings";
  const CeilingTemplate& t = kCeilings;
  assets::ImageReader reader(image);
  const auto failure = [&](std::uint32_t pc, const char* what) { return Result::failure(templateFailure(kFunction, {pc, what})); };
  if (const auto m = checkTableAddress(reader, t.high, t.low, kRegisterT1, kRegisterA3, t.tableLow)) return Result::failure(templateFailure(kFunction, *m));
  std::array<std::int32_t, 5> ceilings{};
  for (const Store& s : t.stores) {
    const StoredNumber n = storedNumber(reader, s, kRegisterA3);
    if (n.mismatch) return Result::failure(templateFailure(kFunction, *n.mismatch));
    ceilings[s.index] = n.value;
  }
  const CodeWord first = decodeCodeWord(reader, t.firstSource), kept = decodeCodeWord(reader, t.firstKept), reload = decodeCodeWord(reader, t.firstReload), stored = decodeCodeWord(reader, t.firstStore);
  if (!isImmediateFromZero(first) || first.rt != kRegisterV1) return failure(t.firstSource, "the first ceiling is not an addiu or ori from zero into $v1");
  if (kept.op != kOpSw || kept.rs != kRegisterGp || kept.rt != kRegisterV1 || kept.imm != t.keptWord) return failure(t.firstKept, "the first ceiling is not kept in gp - 0x62E0");
  if (reload.op != kOpLw || reload.rs != kRegisterGp || reload.rt != kRegisterFp || reload.imm != t.keptWord) return failure(t.firstReload, "the first ceiling is not read back from gp - 0x62E0");
  if (stored.op != kOpSw || stored.rs != kRegisterT1 || stored.rt != kRegisterFp || stored.imm != t.tableLow) return failure(t.firstStore, "the first ceiling is not stored at the table's start");
  ceilings[0] = immediateOf(first);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  return Result::success(ceilings);
}

core::Outcome<sim::CarSoundData> loadCarSoundData(const assets::ExecutableImage& image) {
  using Result = core::Outcome<sim::CarSoundData>;
  assets::ImageReader reader(image);
  sim::CarSoundData data = readCarSoundData(reader);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure("the cars' sound constants: " + status.error);
  auto percents = loadEnginePercents(image);
  if (!percents.ok()) return Result::failure(percents.error);
  data.enginePercents = percents.value;
  auto ceilings = loadEngineCeilings(image);
  if (!ceilings.ok()) return Result::failure(ceilings.error);
  data.engineCeilings = ceilings.value;
  data.loaded = 1;
  return Result::success(std::move(data));
}

}  // namespace kamata::load
