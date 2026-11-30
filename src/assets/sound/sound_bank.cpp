#include "assets/sound/sound_bank.h"

#include <numeric>
#include <string>
#include <utility>

#include "assets/r5_pack.h"
#include "core/byte_io.h"
#include "core/status.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kMagic = 0x56414270;  // "pBAV"
constexpr std::uint32_t kVersion = 7;
constexpr std::size_t kProgramSlots = 128, kProgramBytes = 16;
constexpr std::size_t kTonesPerProgram = 16, kToneBytes = 32;
constexpr std::size_t kSampleSizeSlots = 256;  // the first is not a sample
constexpr std::uint32_t kLargestSampleCount = kSampleSizeSlots - 1;
constexpr std::uint8_t kReverbMode = 4;
constexpr std::uint8_t kLargestLevel = 127;  // of a level and of a pan

// The bytes the reader skips (docs/formats/SOUND_BANK.md 2 and 3, "not checked").
constexpr std::size_t kBankNumberLengthAndReserved = 10, kToneCountBytes = 2, kBankAttributes = 6;
constexpr std::size_t kProgramPriorityAndMode = 2, kProgramRest = kProgramBytes - 5;
constexpr std::size_t kToneReservedAfterBend = 2, kToneBlockNumber = 2, kToneRest = 8;

constexpr std::uint32_t kHeaderSection = 0, kSecondSection = 1;
constexpr std::uint32_t kSectionsOfABank = 2, kSectionsWithTables = 3;

using HeaderResult = core::Outcome<SoundBankHeader>;

// The record at the start of the header: what it counts and the bank's own level.
struct BankCounts {
  std::uint32_t magic = 0, version = 0, toneBlocks = 0, samples = 0;
  std::uint8_t volume = 0, pan = 0;
};

BankCounts readCounts(core::ByteReader& reader) {
  BankCounts counts;
  counts.magic = reader.u32();
  counts.version = reader.u32();
  reader.raw(kBankNumberLengthAndReserved);
  counts.toneBlocks = reader.u16();
  reader.raw(kToneCountBytes);  // the programs' own counts are what is read
  counts.samples = reader.u16();
  counts.volume = reader.u8();
  counts.pan = reader.u8();
  reader.raw(kBankAttributes);
  return counts;
}

bool levelInRange(std::uint8_t volume, std::uint8_t pan) { return volume <= kLargestLevel && pan <= kLargestLevel; }

// A used program slot: the program, its tones still to read, and how many they are.
struct UsedSlot {
  SoundProgram program;
  std::uint8_t toneCount = 0;
};

// The used program slots, in slot order. A slot with no tones is not a program.
core::Outcome<std::vector<UsedSlot>> readProgramSlots(core::ByteReader& reader) {
  using Result = core::Outcome<std::vector<UsedSlot>>;
  std::vector<UsedSlot> used;
  for (std::size_t slot = 0; slot < kProgramSlots; ++slot) {
    UsedSlot entry;
    entry.program.slot = static_cast<std::uint8_t>(slot);
    entry.toneCount = reader.u8();
    entry.program.volume = reader.u8();
    reader.raw(kProgramPriorityAndMode);
    entry.program.pan = reader.u8();
    reader.raw(kProgramRest);
    if (!reader.ok()) return Result::failure("a bank header shorter than its program slots");
    if (entry.toneCount == 0) continue;
    const std::string name = "program " + std::to_string(slot) + ": ";
    if (entry.toneCount > kTonesPerProgram) return Result::failure(name + std::to_string(entry.toneCount) + " tones");
    if (!levelInRange(entry.program.volume, entry.program.pan)) return Result::failure(name + "a level or a pan above 127");
    used.push_back(std::move(entry));
  }
  return Result::success(std::move(used));
}

core::Outcome<SoundTone> readTone(core::ByteReader& reader, std::uint32_t sampleCount) {
  using Result = core::Outcome<SoundTone>;
  SoundTone tone;
  tone.priority = reader.u8();
  const std::uint8_t mode = reader.u8();
  tone.reverb = mode == kReverbMode;
  tone.volume = reader.u8();
  tone.pan = reader.u8();
  tone.centreNote = reader.u8();
  tone.centreFine = reader.u8();
  tone.lowestNote = reader.u8();
  tone.highestNote = reader.u8();
  const std::uint32_t vibratoAndPortamento = reader.u32();
  tone.bendDown = reader.u8();
  tone.bendUp = reader.u8();
  reader.raw(kToneReservedAfterBend);
  const std::uint16_t first = reader.u16(), second = reader.u16();
  tone.envelope = decodeEnvelopeWords(first, second);
  reader.raw(kToneBlockNumber);  // the program's place among the tone blocks, which the order already says
  const std::uint16_t sampleNumber = reader.u16();
  reader.raw(kToneRest);
  if (!reader.ok()) return Result::failure("the header ends inside it");
  if (mode != 0 && mode != kReverbMode) return Result::failure("the mode " + std::to_string(mode));
  if (vibratoAndPortamento != 0) return Result::failure("a vibrato or a portamento");
  if (!levelInRange(tone.volume, tone.pan)) return Result::failure("a level or a pan above 127");
  if (tone.lowestNote > tone.highestNote) return Result::failure("a lowest note above the highest");
  if (sampleNumber == 0 || sampleNumber > sampleCount) {
    return Result::failure("the sample number " + std::to_string(sampleNumber) + " of " + std::to_string(sampleCount));
  }
  tone.sample = static_cast<std::uint16_t>(sampleNumber - 1);
  return Result::success(tone);
}

// The tone blocks: one of 16 records for each program the header counts, the used slots' first, in slot order. Fills the programs' tones.
core::Status readToneBlocks(core::ByteReader& reader, const BankCounts& counts, std::vector<UsedSlot>& used) {
  for (std::uint32_t block = 0; block < counts.toneBlocks; ++block) {
    const std::size_t tones = block < used.size() ? used[block].toneCount : 0;
    for (std::size_t index = 0; index < tones; ++index) {
      SoundProgram& program = used[block].program;
      const auto tone = readTone(reader, counts.samples);
      if (!tone.ok()) return core::failed("program " + std::to_string(program.slot) + ", tone " + std::to_string(index) + ": " + tone.error);
      program.tones.push_back(tone.value);
    }
    reader.raw((kTonesPerProgram - tones) * kToneBytes);
    if (!reader.ok()) return core::failed("a bank header shorter than its tone blocks");
  }
  return core::done();
}

// The samples' lengths: 256 halfwords in units of 8 bytes, the first not a sample.
core::Outcome<std::vector<std::uint32_t>> readSampleLengths(core::ByteReader& reader, std::uint32_t sampleCount) {
  using Result = core::Outcome<std::vector<std::uint32_t>>;
  std::vector<std::uint32_t> lengths;
  reader.u16();
  for (std::uint32_t index = 0; index < sampleCount; ++index) lengths.push_back(std::uint32_t{reader.u16()} * 8);
  reader.raw((kSampleSizeSlots - 1 - sampleCount) * 2);
  if (!reader.ok()) return Result::failure("a bank header shorter than its tables");
  return Result::success(std::move(lengths));
}

std::uint64_t samplesLength(const SoundBankHeader& header) { return std::accumulate(header.sampleBytes.begin(), header.sampleBytes.end(), std::uint64_t{0}); }

}  // namespace

core::Outcome<SoundBankHeader> parseSoundBankHeader(std::span<const std::uint8_t> section) {
  core::ByteReader reader(section);
  const BankCounts counts = readCounts(reader);
  if (!reader.ok()) return HeaderResult::failure("a bank header shorter than its first record");
  if (counts.magic != kMagic) return HeaderResult::failure("a bank header that does not start with pBAV");
  if (counts.version != kVersion) return HeaderResult::failure("the bank version " + std::to_string(counts.version));
  if (counts.samples > kLargestSampleCount) return HeaderResult::failure("a bank of " + std::to_string(counts.samples) + " samples");
  if (!levelInRange(counts.volume, counts.pan)) return HeaderResult::failure("a bank level or pan above 127");

  auto used = readProgramSlots(reader);
  if (!used.ok()) return HeaderResult::failure(used.error);
  if (used.value.size() > counts.toneBlocks) {
    return HeaderResult::failure(std::to_string(used.value.size()) + " program slots are used and the header counts " + std::to_string(counts.toneBlocks));
  }
  if (const core::Status tones = readToneBlocks(reader, counts, used.value); !tones.ok()) return HeaderResult::failure(tones.error);
  auto lengths = readSampleLengths(reader, counts.samples);
  if (!lengths.ok()) return HeaderResult::failure(lengths.error);

  SoundBankHeader header{.volume = counts.volume, .pan = counts.pan, .programCount = static_cast<std::uint16_t>(counts.toneBlocks), .programs = {}, .sampleBytes = std::move(lengths.value)};
  for (UsedSlot& slot : used.value) header.programs.push_back(std::move(slot.program));
  return HeaderResult::success(std::move(header));
}

core::Outcome<std::vector<SoundSample>> decodeSoundBankSamples(const SoundBankHeader& header, std::span<const std::uint8_t> section) {
  using Result = core::Outcome<std::vector<SoundSample>>;
  const std::uint64_t total = samplesLength(header);
  if (total != section.size()) {
    return Result::failure("the samples section holds " + std::to_string(section.size()) + " bytes and the header's lengths add up to " + std::to_string(total));
  }
  std::vector<SoundSample> samples;
  std::size_t at = 0;
  for (std::size_t index = 0; index < header.sampleBytes.size(); ++index) {
    auto sample = decodeEndedSample(section.subspan(at, header.sampleBytes[index]));
    if (!sample.ok()) return Result::failure("sample " + std::to_string(index) + ": " + sample.error);
    samples.push_back(std::move(sample.value));
    at += header.sampleBytes[index];
  }
  return Result::success(std::move(samples));
}

core::Outcome<SoundBankEntry> readSoundBankEntry(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<SoundBankEntry>;
  const auto sections = r5PackSectionCount(pack);
  if (!sections.ok()) return Result::failure(sections.error);
  if (sections.value != kSectionsOfABank && sections.value != kSectionsWithTables) return Result::failure("a pack of " + std::to_string(sections.value) + " sections");
  const auto headerBytes = r5PackSection(pack, kHeaderSection);
  if (!headerBytes.ok()) return Result::failure(headerBytes.error);
  auto header = parseSoundBankHeader(headerBytes.value);
  if (!header.ok()) return Result::failure(header.error);

  SoundBankEntry entry{.shape = SoundBankEntryShape::Tables, .header = std::move(header.value), .samples = {}};
  if (sections.value == kSectionsWithTables) return Result::success(std::move(entry));
  const auto second = r5PackSection(pack, kSecondSection);
  if (!second.ok()) return Result::failure(second.error);
  if (second.value.size() != samplesLength(entry.header)) {
    entry.shape = SoundBankEntryShape::SoundTable;
    return Result::success(std::move(entry));
  }
  auto samples = decodeSoundBankSamples(entry.header, second.value);
  if (!samples.ok()) return Result::failure(samples.error);
  entry.shape = SoundBankEntryShape::Samples;
  entry.samples = std::move(samples.value);
  return Result::success(std::move(entry));
}

}  // namespace kamata::assets
