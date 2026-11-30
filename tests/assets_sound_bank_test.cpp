// The sound bank reader (src/assets/sound/sound_bank.h, sound_envelope.h) over a made-up bank: two programs in slots 0 and 5 with a spare tone block after them, every field of a
// tone read from where the format puts it (docs/formats/SOUND_BANK.md 2 to 4), the samples section cut by the header's lengths, and every refusal. No byte of the game is in it;
// the real banks are read by the disc test of the survey (`kamatatool sound-survey`).
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/sound/sound_bank.h"
#include "assets/sound/sound_table.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t kFirstRecord = 32, kProgramBytes = 16, kProgramSlots = 128, kToneBytes = 32, kTonesPerProgram = 16;
constexpr std::size_t kTones = kFirstRecord + kProgramSlots * kProgramBytes;

void put16(Bytes& out, std::size_t at, std::uint16_t value) {
  out[at] = static_cast<std::uint8_t>(value);
  out[at + 1] = static_cast<std::uint8_t>(value >> 8);
}

struct Tone {
  std::uint8_t priority = 3, mode = 4, volume = 100, pan = 48, centre = 72, fine = 57, lowest = 10, highest = 110, bendDown = 6, bendUp = 12;
  std::uint16_t first = 0x80FF, second = 0x5FC9, sample = 1;
};

void putTone(Bytes& out, std::size_t at, const Tone& t) {
  out[at] = t.priority, out[at + 1] = t.mode, out[at + 2] = t.volume, out[at + 3] = t.pan;
  out[at + 4] = t.centre, out[at + 5] = t.fine, out[at + 6] = t.lowest, out[at + 7] = t.highest;
  out[at + 12] = t.bendDown, out[at + 13] = t.bendUp;
  put16(out, at + 16, t.first), put16(out, at + 18, t.second), put16(out, at + 22, t.sample);
}

std::size_t toneAt(std::size_t block, std::size_t tone) { return kTones + (block * kTonesPerProgram + tone) * kToneBytes; }

// A header of three tone blocks: program slot 0 with two tones, slot 5 with one, and a block no slot uses. Two samples of 32 and 48 bytes.
Bytes goodHeader() {
  constexpr std::size_t kBlocks = 3;
  Bytes out(kTones + kBlocks * kTonesPerProgram * kToneBytes + 512, 0);
  out[0] = 'p', out[1] = 'B', out[2] = 'A', out[3] = 'V', out[4] = 7;
  put16(out, 18, kBlocks), put16(out, 20, 3), put16(out, 22, 2);
  out[24] = 127, out[25] = 64;
  out[kFirstRecord] = 2, out[kFirstRecord + 1] = 120, out[kFirstRecord + 4] = 60;
  out[kFirstRecord + 5 * kProgramBytes] = 1, out[kFirstRecord + 5 * kProgramBytes + 1] = 90, out[kFirstRecord + 5 * kProgramBytes + 4] = 70;
  putTone(out, toneAt(0, 0), {});
  putTone(out, toneAt(0, 1), {.mode = 0, .volume = 127, .pan = 64, .first = 0x1234, .second = 0xE0A5, .sample = 2});
  putTone(out, toneAt(1, 0), {.priority = 9, .sample = 2});
  const std::size_t sizes = kTones + kBlocks * kTonesPerProgram * kToneBytes;
  put16(out, sizes + 2, 32 / 8), put16(out, sizes + 4, 48 / 8);
  return out;
}

bool refused(const Bytes& bytes, const char* part) {
  const auto result = parseSoundBankHeader(bytes);
  if (result.ok()) return false;
  if (result.error.find(part) == std::string::npos) std::printf("refused with '%s', expected a mention of '%s'\n", result.error.c_str(), part);
  return result.error.find(part) != std::string::npos;
}

Bytes changed(std::size_t at, std::uint8_t value) {
  Bytes out = goodHeader();
  out[at] = value;
  return out;
}

Bytes goodSamples();

void readsTheHeader() {
  const auto parsed = parseSoundBankHeader(goodHeader());
  CHECK(parsed.ok());
  if (!parsed.ok()) {
    std::printf("%s\n", parsed.error.c_str());
    return;
  }
  const SoundBankHeader& header = parsed.value;
  CHECK(header.volume == 127 && header.pan == 64);
  CHECK(header.sampleBytes == std::vector<std::uint32_t>({32, 48}));
  CHECK(header.programs.size() == 2);
  if (header.programs.size() != 2) return;

  const SoundProgram& first = header.programs[0];
  CHECK(first.slot == 0 && first.volume == 120 && first.pan == 60 && first.tones.size() == 2);
  const SoundTone& tone = first.tones[0];
  CHECK(tone.priority == 3 && tone.reverb && tone.volume == 100 && tone.pan == 48);
  CHECK(tone.centreNote == 72 && tone.centreFine == 57 && tone.lowestNote == 10 && tone.highestNote == 110);
  CHECK(tone.bendDown == 6 && tone.bendUp == 12 && tone.sample == 0);
  CHECK(tone.envelope == decodeEnvelopeWords(0x80FF, 0x5FC9));
  const SoundTone& second = first.tones[1];
  CHECK(!second.reverb && second.volume == 127 && second.sample == 1 && second.envelope == decodeEnvelopeWords(0x1234, 0xE0A5));

  // The second tone block belongs to the next used slot, whatever its number.
  const SoundProgram& other = header.programs[1];
  CHECK(other.slot == 5 && other.volume == 90 && other.pan == 70 && other.tones.size() == 1 && other.tones[0].priority == 9 && other.tones[0].sample == 1);
}

void readsTheEnvelope() {
  // The words most tones of the disc have: the fastest exponential attack, the fastest decay to full, a hold, a linear release.
  const core::SoundEnvelope common = decodeEnvelopeWords(0x80FF, 0x5FC9);
  CHECK(common.attackCurve == core::EnvelopeCurve::Exponential && common.attackRate == 0 && common.decayRate == 15 && common.sustainLevel == 15);
  CHECK(common.sustainCurve == core::EnvelopeCurve::Linear && common.sustainDirection == core::EnvelopeDirection::Fall && common.sustainRate == 127);
  CHECK(common.releaseCurve == core::EnvelopeCurve::Linear && common.releaseRate == 9);
  // Each field from its own bits.
  const core::SoundEnvelope other = decodeEnvelopeWords(0x1234, 0xE0A5);
  CHECK(other.attackCurve == core::EnvelopeCurve::Linear && other.attackRate == 0x12 && other.decayRate == 3 && other.sustainLevel == 4);
  CHECK(other.sustainCurve == core::EnvelopeCurve::Exponential && other.sustainDirection == core::EnvelopeDirection::Fall && other.sustainRate == 2);
  CHECK(other.releaseCurve == core::EnvelopeCurve::Exponential && other.releaseRate == 5);
  CHECK(decodeEnvelopeWords(0x7F00, 0x1FC0).attackRate == 127 && decodeEnvelopeWords(0x7F00, 0x1FC0).sustainRate == 127);
  CHECK(decodeEnvelopeWords(0, 0x2000) == decodeEnvelopeWords(0, 0));  // bit 13 of the second word is not read
}

void refusesWhatIsWrong() {
  CHECK(refused(Bytes(16, 0), "shorter than its first record"));
  CHECK(refused(changed(0, 'q'), "pBAV"));
  CHECK(refused(changed(4, 6), "version 6"));
  Bytes shortTables = goodHeader();
  shortTables.pop_back();
  CHECK(refused(shortTables, "shorter than its tables"));
  CHECK(refused(changed(18, 1), "2 program slots are used and the header counts 1"));
  CHECK(refused(changed(kFirstRecord, 17), "program 0: 17 tones"));
  CHECK(refused(changed(toneAt(1, 0) + 1, 2), "program 5, tone 0: the mode 2"));
  CHECK(refused(changed(toneAt(0, 1) + 8, 1), "program 0, tone 1: a vibrato or a portamento"));
  CHECK(refused(changed(toneAt(0, 0) + 11, 1), "a vibrato or a portamento"));
  CHECK(refused(changed(toneAt(0, 0) + 6, 111), "a lowest note above the highest"));
  CHECK(refused(changed(toneAt(0, 0) + 22, 0), "the sample number 0 of 2"));
  CHECK(refused(changed(toneAt(0, 0) + 22, 3), "the sample number 3 of 2"));
  Bytes manySamples = goodHeader();
  put16(manySamples, 22, 256);
  CHECK(refused(manySamples, "256 samples"));
  // A tone past its program's count is not read, so what it holds is not refused.
  CHECK(parseSoundBankHeader(changed(toneAt(0, 2) + 1, 2)).ok());

  // A header cut short says where it ends, not what the missing bytes would have meant.
  const Bytes whole = goodHeader();
  CHECK(refused(Bytes(whole.begin(), whole.begin() + kFirstRecord + 40), "shorter than its program slots"));
  CHECK(refused(Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(toneAt(0, 1) + 10)), "program 0, tone 1: the header ends inside it"));
  CHECK(refused(Bytes(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(toneAt(2, 0) + 10)), "shorter than its tone blocks"));

  // Levels and pans are 0 to 127.
  CHECK(refused(changed(24, 128), "a bank level or pan above 127"));
  CHECK(refused(changed(kFirstRecord + 1, 128), "program 0: a level or a pan above 127"));
  CHECK(refused(changed(kFirstRecord + 5 * kProgramBytes + 4, 200), "program 5: a level or a pan above 127"));
  CHECK(refused(changed(toneAt(0, 0) + 2, 128), "program 0, tone 0: a level or a pan above 127"));
  CHECK(refused(changed(toneAt(0, 0) + 3, 128), "program 0, tone 0: a level or a pan above 127"));
}

// A pack of the sections: the count, the offsets, the sections.
Bytes pack(const std::vector<Bytes>& sections) {
  Bytes out(4 + 4 * sections.size(), 0);
  out[0] = static_cast<std::uint8_t>(sections.size());
  std::size_t at = out.size();
  for (std::size_t i = 0; i < sections.size(); ++i) {
    put16(out, 4 + 4 * i, static_cast<std::uint16_t>(at));
    at += sections[i].size();
  }
  for (const Bytes& section : sections) out.insert(out.end(), section.begin(), section.end());
  return out;
}

// The samples section `goodHeader` describes: a sample that plays once and a looped one.
Bytes goodSamples() {
  Bytes samples(32 + 48, 0);
  samples[16] = 0x0C, samples[17] = 1, samples[18] = 0x05;
  samples[32 + 16] = 0x0C, samples[32 + 17] = 6;
  samples[32 + 32] = 0x0C, samples[32 + 33] = 3, samples[32 + 34] = 0x07;
  return samples;
}

void readsAnEntry() {
  const auto parsed = parseSoundBankHeader(goodHeader());
  CHECK(parsed.ok());

  const auto bank = readSoundBankEntry(pack({goodHeader(), goodSamples()}));
  CHECK(bank.ok() && bank.value.shape == SoundBankEntryShape::Samples && bank.value.samples.size() == 2 && bank.value.header == parsed.value);

  // A second section that is not as long as the samples is the table of sounds; it is not decoded.
  const auto table = readSoundBankEntry(pack({goodHeader(), Bytes(32, 0xEE)}));
  CHECK(table.ok() && table.value.shape == SoundBankEntryShape::SoundTable && table.value.samples.empty() && table.value.header == parsed.value);

  const auto tables = readSoundBankEntry(pack({goodHeader(), Bytes(8, 1), Bytes(8, 2)}));
  CHECK(tables.ok() && tables.value.shape == SoundBankEntryShape::Tables && tables.value.samples.empty());

  const auto refusedEntry = [](const Bytes& bytes, const char* part) {
    const auto result = readSoundBankEntry(bytes);
    if (!result.ok() && result.error.find(part) == std::string::npos) std::printf("refused with '%s', expected a mention of '%s'\n", result.error.c_str(), part);
    return !result.ok() && result.error.find(part) != std::string::npos;
  };
  CHECK(refusedEntry(Bytes(3, 0), "a pack shorter than its count"));
  CHECK(refusedEntry(pack({goodHeader()}), "a pack of 1 sections"));
  CHECK(refusedEntry(pack({goodHeader(), {}, {}, {}}), "a pack of 4 sections"));
  CHECK(refusedEntry(pack({changed(4, 6), goodSamples()}), "version 6"));
  Bytes unended = goodSamples();
  unended[17] = 0;
  CHECK(refusedEntry(pack({goodHeader(), unended}), "sample 0: no block ends"));
}

void cutsTheSamples() {
  const auto header = parseSoundBankHeader(goodHeader());
  CHECK(header.ok());
  if (!header.ok()) return;
  // Two blocks, the second the end; then three, the last the end and the second the loop's start.
  const Bytes samples = goodSamples();
  const auto decoded = decodeSoundBankSamples(header.value, samples);
  CHECK(decoded.ok() && decoded.value.size() == 2);
  if (decoded.ok() && decoded.value.size() == 2) {
    CHECK(decoded.value[0].frames.size() == 56 && decoded.value[0].frames[28] == 5 && !decoded.value[0].loopStart);
    CHECK(decoded.value[1].frames.size() == 84 && decoded.value[1].frames[56] == 7 && decoded.value[1].loopStart && *decoded.value[1].loopStart == 28);
  }

  Bytes longer = samples;
  longer.resize(samples.size() + 16);
  const auto wrongLength = decodeSoundBankSamples(header.value, longer);
  CHECK(!wrongLength.ok() && wrongLength.error.find("holds 96 bytes and the header's lengths add up to 80") != std::string::npos);
  Bytes unended = samples;
  unended[17] = 0;
  const auto noEnd = decodeSoundBankSamples(header.value, unended);
  CHECK(!noEnd.ok() && noEnd.error.find("sample 0: no block ends") != std::string::npos);
}

}  // namespace

// A table of sounds of two records: the first number 97, the count 2; the first record has its halfword 2 and no kind or spread, the second kind 1 and spread 3 (the bytes between are
// not read and hold other values here to show it).
Bytes tableSection(std::uint32_t count = 2) {
  Bytes table(8 + 12 * 2 + 8, 0);
  table[0] = 97, table[4] = static_cast<std::uint8_t>(count);
  table[8] = 2, table[8 + 2] = 0x55, table[8 + 5] = 0x66;
  table[20] = 2, table[20 + 4] = 1, table[20 + 8] = 3, table[20 + 11] = 0x77;
  return table;
}

void readsATableOfSounds() {
  // The header holds its program count.
  const auto header = parseSoundBankHeader(goodHeader());
  CHECK(header.ok() && header.value.programCount == 3);

  const auto table = parseSoundTable(tableSection());
  CHECK(table.ok() && table.value.firstSound == 97 && table.value.records.size() == 2);
  if (table.ok() && table.value.records.size() == 2) {
    CHECK((table.value.records[0] == SoundRecord{.attributes = 2, .kind = 0, .pitchSpread = 0}));
    CHECK((table.value.records[1] == SoundRecord{.attributes = 2, .kind = 1, .pitchSpread = 3}));
  }
  CHECK(!parseSoundTable(Bytes(7, 0)).ok());
  const auto tooMany = parseSoundTable(tableSection(3));
  CHECK(!tooMany.ok() && tooMany.error.find("counts 3 records") != std::string::npos);
  CHECK(parseSoundTable(tableSection(0)).ok() && parseSoundTable(tableSection(0)).value.records.empty());

  // The entry after a bank: its header and its table; a third section is not read.
  const auto two = readSoundBankTable(pack({goodHeader(), tableSection()}));
  CHECK(two.ok() && two.value.header == header.value && two.value.table == table.value);
  CHECK(readSoundBankTable(pack({goodHeader(), tableSection(), Bytes(8, 9)})).ok());
  CHECK(!readSoundBankTable(pack({goodHeader()})).ok());
  CHECK(!readSoundBankTable(pack({changed(4, 6), tableSection()})).ok());
}

int main() {
  readsTheHeader();
  readsTheEnvelope();
  refusesWhatIsWrong();
  cutsTheSamples();
  readsAnEntry();
  readsATableOfSounds();
  if (g_failures != 0) std::printf("%d checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
