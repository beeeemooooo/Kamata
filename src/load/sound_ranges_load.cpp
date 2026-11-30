#include "load/sound_ranges_load.h"

#include <string>

#include "load/code_word.h"

namespace kamata::load {
namespace {

// The US release's template (D620): for each stored word of the table, its byte offset in the table, the place of the `addiu rt,zero,imm` that makes the number and the place of the
// `sw rt,offset($v1)` that stores it. $v1 is the table's address: `lui` at kBaseHigh (t2 = 0x1E3 << 16), `addiu` at kBaseLow ($v1 = t2 + 0x6580).
struct Store {
  std::uint32_t offset, source, store;
};
constexpr std::array<Store, 27> kStores = {{{4, 0x29bfa4, 0x29bfd4}, {8, 0x29bfb8, 0x29bfe0}, {12, 0x29bfdc, 0x29bff0}, {16, 0x29bfec, 0x29c004}, {20, 0x29bff8, 0x29c010}, {24, 0x29c00c, 0x29c01c}, {28, 0x29c018, 0x29c028}, {32, 0x29c024, 0x29c034}, {36, 0x29c030, 0x29c040}, {40, 0x29c03c, 0x29c04c}, {44, 0x29c048, 0x29c058}, {48, 0x29c054, 0x29c064}, {52, 0x29c060, 0x29c070}, {56, 0x29beec, 0x29c184}, {60, 0x29bfd0, 0x29c174}, {64, 0x29bec4, 0x29bed8}, {68, 0x29bf0c, 0x29c188}, {72, 0x29becc, 0x29c1c8}, {76, 0x29bedc, 0x29c1cc}, {80, 0x29bf7c, 0x29c178}, {84, 0x29bf9c, 0x29c17c}, {88, 0x29becc, 0x29c18c}, {92, 0x29bedc, 0x29c190}, {96, 0x29bfc0, 0x29c194}, {100, 0x29bfac, 0x29c198}, {104, 0x29bfe4, 0x29c19c}, {108, 0x29c06c, 0x29c180}}};
// The word at offset 0 is stored by a load of the word at offset 0x40 (`lw $fp,0x40($v1)`) and a store through t2 (`sw $fp,0x6580($t2)`), whose `lui` is at kFirstHigh.
constexpr std::uint32_t kBaseHigh = 0x29be5c, kBaseLow = 0x29be64, kFirstHigh = 0x29c13c, kFirstLoad = 0x29c154, kFirstStore = 0x29c158;
constexpr std::uint32_t kTableHigh = 0x1E3, kTableLow = 0x6580, kOffsetOfCopied = 0x40;
constexpr std::uint32_t kRegisterV1 = 3, kRegisterT2 = 10, kRegisterFp = 30;

}  // namespace

core::Outcome<SoundRanges> loadSoundRanges(const assets::ExecutableImage& image) {
  using Result = core::Outcome<SoundRanges>;
  assets::ImageReader reader(image);
  const auto mismatch = [&](std::uint32_t pc, const char* what) { return Result::failure(std::string("the function that makes the table of ranges is not the one this release's template describes: ") + what + " at " + codePlace(pc)); };
  const CodeWord high = decodeCodeWord(reader, kBaseHigh), low = decodeCodeWord(reader, kBaseLow);
  if (high.op != kOpLui || high.rt != kRegisterT2 || high.imm != kTableHigh) return mismatch(kBaseHigh, "the table's address is not made by a lui of the high half");
  if (low.op != kOpAddiu || low.rs != kRegisterT2 || low.rt != kRegisterV1 || low.imm != kTableLow) return mismatch(kBaseLow, "the table's address is not completed by an addiu of the low half");
  std::array<std::int32_t, sim::kSoundRangeSelectors * sim::kSoundRangeDirections * 2> words{};
  for (const Store& s : kStores) {
    const CodeWord source = decodeCodeWord(reader, s.source), store = decodeCodeWord(reader, s.store);
    if (source.op != kOpAddiu || source.rs != 0) return mismatch(s.source, "a number that is not an addiu from zero");
    if (store.op != kOpSw || store.rs != kRegisterV1 || store.rt != source.rt || store.imm != s.offset) return mismatch(s.store, "a store that is not of that number into the table");
    words[s.offset / 4] = static_cast<std::int16_t>(source.imm);
  }
  const CodeWord first = decodeCodeWord(reader, kFirstHigh), load = decodeCodeWord(reader, kFirstLoad), copy = decodeCodeWord(reader, kFirstStore);
  if (first.op != kOpLui || first.rt != kRegisterT2 || first.imm != kTableHigh) return mismatch(kFirstHigh, "the first word's base is not the table's high half");
  if (load.op != kOpLw || load.rs != kRegisterV1 || load.rt != kRegisterFp || load.imm != kOffsetOfCopied) return mismatch(kFirstLoad, "the first word is not loaded from the word 0x40 on");
  if (copy.op != kOpSw || copy.rs != kRegisterT2 || copy.rt != kRegisterFp || copy.imm != kTableLow) return mismatch(kFirstStore, "the first word is not stored from that load");
  words[0] = words[kOffsetOfCopied / 4];
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  SoundRanges ranges{};
  for (std::size_t i = 0; i < ranges.size(); ++i) ranges[i] = {words[2 * i], words[2 * i + 1]};
  return Result::success(ranges);
}

}  // namespace kamata::load
