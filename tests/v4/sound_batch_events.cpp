#include "v4/sound_batch_events.h"

#include <bit>
#include <sstream>

#include "assets/sound/sound_envelope.h"

namespace kamata::v4 {

using oracle_import::SoundBatchCommand;
using oracle_import::SoundBatchCommandNumber;

core::SampleRef sampleKeptAsAddress(std::uint32_t address) {
  return {static_cast<std::uint16_t>(address & 0xFFFF), static_cast<std::uint16_t>(address >> 16)};
}

namespace {

using Result = core::Outcome<TranslatedBatch>;

constexpr std::int32_t kVoicesPerCore = 24;
// The driver's own numbering of what a record sets (libspu's masks). These two are the driver side of what `sim::sound_flush_stage.h` calls kReverbModeBit and
// kCommonKnownFields: the duplicates are deliberate, so that the translator does not depend on the code it checks.
constexpr std::uint32_t kReverbModeBit = 1;
constexpr std::uint32_t kCommonKnown = 0x1003;
// The bits of a voice record's mask, the driver's; the simulation's own are `sim::kUpdate...` (the game's pending-change word) and `sim::VoiceFields`.
constexpr std::uint32_t kDriverLeft = 1u << 0, kDriverRight = 1u << 1, kDriverNote = 1u << 5, kDriverBaseNote = 1u << 6, kDriverSample = 1u << 7, kDriverAdsr1 = 1u << 17,
                        kDriverAdsr2 = 1u << 18;
constexpr std::uint32_t kDriverKnown = kDriverLeft | kDriverRight | kDriverNote | kDriverBaseNote | kDriverSample | kDriverAdsr1 | kDriverAdsr2;

std::string hex(std::uint32_t value) {
  std::ostringstream out;
  out << "0x" << std::hex << value;
  return out.str();
}

// The voices of a core named by a mask, ascending.
template <class Emit>
void eachVoice(std::int32_t core, std::uint32_t mask, Emit&& emit) {
  for (std::int32_t bit = 0; bit < 32; ++bit)
    if ((mask >> bit & 1u) != 0) emit(core * kVoicesPerCore + bit);
}

// A voice attribute record (16 words after the command number): the layout is the driver's (libspu's `SpuVoiceAttr`).
Result voiceChange(const std::vector<std::uint32_t>& w, std::int32_t core, const SampleOfAddress& sampleOf, sim::VoiceChange& out) {
  if (std::popcount(w[0]) != 1 || std::countr_zero(w[0]) >= kVoicesPerCore) return Result::failure("a voice record names no single voice of the core: " + hex(w[0]));
  if ((w[1] & ~kDriverKnown) != 0) return Result::failure("a voice record sets fields this translator has no event for: " + hex(w[1]));
  out = {};
  out.voice = core * kVoicesPerCore + std::countr_zero(w[0]);
  out.fields = {(w[1] & kDriverLeft) != 0, (w[1] & kDriverRight) != 0, (w[1] & kDriverNote) != 0, (w[1] & kDriverBaseNote) != 0, (w[1] & kDriverSample) != 0, (w[1] & kDriverAdsr1) != 0, (w[1] & kDriverAdsr2) != 0};
  if (out.fields.left) out.left = static_cast<std::int16_t>(w[2] & 0xFFFF);
  if (out.fields.right) out.right = static_cast<std::int16_t>(w[2] >> 16);
  if (out.fields.note) out.note = static_cast<std::uint16_t>(w[5] >> 16);
  if (out.fields.baseNote) out.baseNote = static_cast<std::uint16_t>(w[6] & 0xFFFF);
  if (out.fields.sample) out.sample = sampleOf(w[7]);
  // The two packed words are the driver's; the event says the envelope they mean (a half whose word is not set stays zero, as the event's fields say).
  const std::uint16_t first = out.fields.attackDecay ? static_cast<std::uint16_t>(w[14] >> 16) : std::uint16_t{0};
  const std::uint16_t second = out.fields.sustainRelease ? static_cast<std::uint16_t>(w[15] & 0xFFFF) : std::uint16_t{0};
  out.envelope = core::withHalvesOf({}, assets::decodeEnvelopeWords(first, second), out.fields.attackDecay, out.fields.sustainRelease);
  return Result::success({});
}

}  // namespace

Result translateSoundBatch(std::span<const SoundBatchCommand> commands, const SampleOfAddress& sampleOf) {
  TranslatedBatch batch;
  std::int32_t core = -1;
  const auto fail = [&](const SoundBatchCommand& c, const std::string& why) { return Result::failure("batch command " + hex(c.number) + ": " + why); };
  for (const SoundBatchCommand& c : commands) {
    switch (static_cast<SoundBatchCommandNumber>(c.number)) {
      case SoundBatchCommandNumber::SelectCore:
        if (c.words[0] > 1) return fail(c, "selects core " + hex(c.words[0]));
        core = static_cast<std::int32_t>(c.words[0]);
        break;
      case SoundBatchCommandNumber::KeyStatus:
        ++batch.keyStatusAsks;
        break;
      case SoundBatchCommandNumber::StreamTransfer:
        ++batch.streamCommands;
        break;
      case SoundBatchCommandNumber::Reverb:
        return fail(c, "the reverb switch is a direct call, never in the tick's batch (no meaning here)");
      default: {
        if (core < 0) return fail(c, "comes before any core is selected");
        switch (static_cast<SoundBatchCommandNumber>(c.number)) {
          case SoundBatchCommandNumber::Key:
            ++batch.counts["key"];
            eachVoice(core, c.words[1], [&](std::int32_t voice) { batch.events.push_back(sim::VoiceKey{voice, c.words[0] != 0}); });
            break;
          case SoundBatchCommandNumber::ReverbVoices:
            ++batch.counts["reverb voices"];
            eachVoice(core, c.words[1], [&](std::int32_t voice) { batch.events.push_back(sim::VoiceReverb{voice, c.words[0] != 0}); });
            break;
          case SoundBatchCommandNumber::ReverbDepth:
            ++batch.counts["reverb depth"];
            batch.events.push_back(sim::ReverbDepth{core, static_cast<std::int16_t>(c.words[0] & 0xFFFF), static_cast<std::int16_t>(c.words[1] & 0xFFFF)});
            break;
          case SoundBatchCommandNumber::ReverbMode:
            ++batch.counts["reverb mode"];
            if ((c.words[0] & ~7u) != 0 || (c.words[0] & kReverbModeBit) == 0) return fail(c, "sets reverb fields this translator has no event for: " + hex(c.words[0]));
            batch.events.push_back(sim::ReverbMode{core, static_cast<std::int32_t>(c.words[1]), static_cast<std::int32_t>(c.words[3]), static_cast<std::int32_t>(c.words[4])});
            break;
          case SoundBatchCommandNumber::CommonAttributes:
            ++batch.counts["master volume"];
            if ((c.words[0] & ~kCommonKnown) != 0) return fail(c, "sets common fields this translator has no event for: " + hex(c.words[0]));
            for (std::size_t i = 2; i < c.words.size(); ++i)
              if (c.words[i] != 0) return fail(c, "carries a non-zero word beyond the master volume");
            batch.events.push_back(sim::MasterVolume{core, c.words[0], static_cast<std::int16_t>(c.words[1] & 0xFFFF), static_cast<std::int16_t>(c.words[1] >> 16)});
            break;
          case SoundBatchCommandNumber::VoiceAttributes: {
            ++batch.counts["voice fields"];
            sim::VoiceChange change;
            const Result r = voiceChange(c.words, core, sampleOf, change);
            if (!r.ok()) return fail(c, r.error);
            batch.events.push_back(change);
            break;
          }
          default:
            return fail(c, "has no meaning here");
        }
      }
    }
  }
  return Result::success(std::move(batch));
}

Result translateSoundBatchBytes(std::span<const std::uint8_t> sent, const SampleOfAddress& sampleOf) {
  const auto commands = oracle_import::splitSoundBatch(sent);
  if (!commands.ok()) return Result::failure(commands.error);
  return translateSoundBatch(commands.value, sampleOf);
}

std::string describeEnvelope(const core::SoundEnvelope& v) {
  std::ostringstream out;
  out << static_cast<int>(v.attackCurve) << "," << static_cast<int>(v.attackRate) << "," << static_cast<int>(v.decayRate) << "," << static_cast<int>(v.sustainLevel) << "," << static_cast<int>(v.sustainCurve) << ","
      << static_cast<int>(v.sustainDirection) << "," << static_cast<int>(v.sustainRate) << "," << static_cast<int>(v.releaseCurve) << "," << static_cast<int>(v.releaseRate);
  return out.str();
}

std::string describe(const sim::SoundEvent& event) {
  std::ostringstream out;
  struct Visit {
    std::ostringstream& out;
    void operator()(const sim::VoiceChange& e) const {
      out << "voice " << e.voice << " fields " << e.fields.left << e.fields.right << e.fields.note << e.fields.baseNote << e.fields.sample << e.fields.attackDecay << e.fields.sustainRelease << " L " << e.left << " R " << e.right << " note " << hex(e.note) << " base " << hex(e.baseNote) << " sample " << e.sample.bank << "/"
          << e.sample.sample << " envelope " << describeEnvelope(e.envelope);
    }
    void operator()(const sim::VoiceKey& e) const { out << "voice " << e.voice << (e.on ? " key on" : " key off"); }
    void operator()(const sim::VoiceReverb& e) const { out << "voice " << e.voice << (e.on ? " reverb on" : " reverb off"); }
    void operator()(const sim::ReverbMode& e) const { out << "half " << e.half << " reverb mode " << e.mode << " delay " << e.delay << " feedback " << e.feedback; }
    void operator()(const sim::ReverbDepth& e) const { out << "half " << e.half << " reverb depth " << e.left << " " << e.right; }
    void operator()(const sim::MasterVolume& e) const { out << "half " << e.half << " master volume " << hex(e.fields) << " " << e.left << " " << e.right; }
    void operator()(const sim::StreamClip& e) const { out << "stream clip " << e.slot << " " << e.clip << " " << e.pages; }
    void operator()(const sim::StreamMemoryClip& e) const { out << "stream memory clip " << e.slot << " " << e.place << " " << e.blocks; }
    void operator()(const sim::StreamStop& e) const { out << "stream stop " << e.slot; }
    void operator()(const sim::StreamDiscStart& e) const { out << "disc start " << e.entry; }
    void operator()(const sim::StreamDiscRun&) const { out << "disc run"; }
    void operator()(const sim::StreamDiscPair& e) const { out << "disc pair " << e.pair; }
    void operator()(const sim::StreamDiscStop&) const { out << "disc stop"; }
  };
  std::visit(Visit{out}, event);
  return out.str();
}

std::string firstDifference(std::span<const sim::SoundEvent> expected, std::span<const sim::SoundEvent> actual) {
  const std::size_t common = expected.size() < actual.size() ? expected.size() : actual.size();
  for (std::size_t i = 0; i < common; ++i)
    if (describe(expected[i]) != describe(actual[i])) return "event " + std::to_string(i) + ": expected [" + describe(expected[i]) + "] got [" + describe(actual[i]) + "]";
  if (expected.size() != actual.size()) return "the lists differ in length: " + std::to_string(expected.size()) + " expected, " + std::to_string(actual.size()) + " got";
  return "";
}

}  // namespace kamata::v4
