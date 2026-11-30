#include "assets/sound/sound_survey.h"

#include <optional>
#include <utility>

#include "assets/sound/sound_bank.h"
#include "assets/sound/sound_table.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

void countHeader(const SoundBankHeader& header, SoundSurvey& survey) {
  survey.programs += header.programs.size();
  if (!header.programs.empty() && header.programs.back().slot >= header.programCount) ++survey.slotsPastCount;
  for (const SoundProgram& program : header.programs) {
    survey.tones += program.tones.size();
    for (const SoundTone& tone : program.tones) survey.reverbTones += tone.reverb;
  }
}

// The PCM digest hashes the values as this machine holds them, which is little-endian on every machine the program builds for (tools/study/sound_pcm_check.py packs them so).
void countSamples(const std::vector<SoundSample>& samples, SoundSurvey& survey) {
  for (const SoundSample& sample : samples) {
    ++survey.samples;
    survey.loopedSamples += sample.loopStart.has_value();
    survey.frames += sample.frames.size();
    const std::int64_t loopStart = sample.loopStart ? std::int64_t{*sample.loopStart} : -1;
    survey.pcmDigest = core::fnv1a64(&loopStart, sizeof loopStart, survey.pcmDigest);
    survey.pcmDigest = core::fnv1a64(sample.frames.data(), sample.frames.size() * sizeof(std::int16_t), survey.pcmDigest);
  }
}

void countTable(const SoundBankTable& source, SoundSurvey& survey) {
  ++survey.tablesRead;
  survey.tableRecords += source.table.records.size();
  for (const SoundRecord& record : source.table.records) {
    survey.recordsOfOtherKind += record.kind > 2;
    survey.recordsOfOtherAttributes += record.attributes != 0;
  }
  std::size_t tones = 0;
  for (const SoundProgram& program : source.header.programs) tones += program.tones.size();
  survey.tablesLongerThanTones += source.table.records.size() > tones;
}

// Counts one entry; what is wrong with it, or nothing. `previous` is the header of the entry before, when that entry was read.
std::string countEntry(const SoundBankEntry& entry, const std::optional<SoundBankHeader>& previous, SoundSurvey& survey) {
  countHeader(entry.header, survey);
  switch (entry.shape) {
    case SoundBankEntryShape::Samples:
      ++survey.withSamples;
      countSamples(entry.samples, survey);
      return {};
    case SoundBankEntryShape::Tables:
      ++survey.withTables;
      return {};
    case SoundBankEntryShape::SoundTable:
      // A table of sounds follows its bank and repeats its header; a second section of another length under any other header is a samples section that is damaged.
      if (!previous || entry.header != *previous) return "a second section that is neither the header's samples nor the table of sounds of the entry before";
      ++survey.withSoundTable;
      return {};
  }
  return "an entry of no known shape";
}

}  // namespace

SoundSurvey surveySoundBanks(R5Archive& archive, const ReleaseInfo& release) {
  SoundSurvey survey;
  survey.entries = release.sound.bankEntryCount;
  survey.digest = survey.pcmDigest = core::kFnvOffset;
  std::optional<SoundBankHeader> previous;
  for (std::uint32_t i = 0; i < release.sound.bankEntryCount; ++i) {
    const std::uint32_t entry = release.sound.firstBankEntry + i;
    const std::string name = "entry " + std::to_string(entry) + ": ";
    const std::optional<SoundBankHeader> before = std::exchange(previous, std::nullopt);
    const auto bytes = archive.readUnpacked(entry);
    if (!bytes.ok()) {
      survey.problems.push_back(name + bytes.error);
      continue;
    }
    survey.digest = core::fnv1a64(&entry, sizeof entry, survey.digest);
    survey.digest = core::fnv1a64(bytes.value.data(), bytes.value.size(), survey.digest);
    auto read = readSoundBankEntry(bytes.value);
    if (!read.ok()) {
      survey.problems.push_back(name + read.error);
      continue;
    }
    if (read.value.shape != SoundBankEntryShape::Samples) {
      const auto table = readSoundBankTable(bytes.value);
      if (!table.ok()) {
        survey.problems.push_back(name + "the table of sounds: " + table.error);
        continue;
      }
      countTable(table.value, survey);
    }
    const std::string problem = countEntry(read.value, before, survey);
    if (problem.empty()) ++survey.parsed;
    else survey.problems.push_back(name + problem);
    previous = std::move(read.value.header);
  }
  return survey;
}

}  // namespace kamata::assets
