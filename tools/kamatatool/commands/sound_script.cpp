#include "commands/sound_script.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string>

#include "assets/sound/sound_envelope.h"

namespace kamata::tool {
namespace {

using Fields = std::map<std::string, std::string>;

std::optional<std::int64_t> number(std::string_view text) {
  bool negative = false;
  if (!text.empty() && text.front() == '-') {
    negative = true;
    text.remove_prefix(1);
  }
  int base = 10;
  if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
    base = 16;
    text.remove_prefix(2);
  }
  std::int64_t value = 0;
  const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value, base);
  if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) return std::nullopt;
  return negative ? -value : value;
}

std::vector<std::string_view> words(std::string_view line) {
  std::vector<std::string_view> out;
  std::size_t at = 0;
  while (at < line.size()) {
    while (at < line.size() && (line[at] == ' ' || line[at] == '\t' || line[at] == '\r')) ++at;
    const std::size_t begin = at;
    while (at < line.size() && line[at] != ' ' && line[at] != '\t' && line[at] != '\r') ++at;
    if (at > begin) out.push_back(line.substr(begin, at - begin));
  }
  return out;
}

// One line's key=value words, with the keys the command may have; sets `error` for anything else.
class Reader {
 public:
  Reader(const Fields& fields, std::string& error) : fields_(fields), error_(error) {}

  // The value of a key as a number in [low, high]; the default when the key is absent, and a failure when it is absent with no default.
  std::int64_t get(const std::string& key, std::int64_t low, std::int64_t high, std::optional<std::int64_t> fallback = std::nullopt) {
    used_.push_back(key);
    const auto it = fields_.find(key);
    if (it == fields_.end()) {
      if (fallback) return *fallback;
      fail("missing " + key);
      return 0;
    }
    const std::optional<std::int64_t> value = number(it->second);
    if (!value || *value < low || *value > high) {
      fail(key + "=" + it->second + " is not a number from " + std::to_string(low) + " to " + std::to_string(high));
      return 0;
    }
    return *value;
  }

  std::optional<std::int64_t> optional(const std::string& key, std::int64_t low, std::int64_t high) {
    if (fields_.find(key) == fields_.end()) {
      used_.push_back(key);
      return std::nullopt;
    }
    return get(key, low, high);
  }

  // A key whose value is one of two words: true for `second`.
  bool word(const std::string& key, std::string_view first, std::string_view second, bool fallback) {
    used_.push_back(key);
    const auto it = fields_.find(key);
    if (it == fields_.end()) return fallback;
    if (it->second == first) return false;
    if (it->second == second) return true;
    fail(key + "=" + it->second + " is neither " + std::string(first) + " nor " + std::string(second));
    return fallback;
  }

  // A key's value as it is written, or nothing when the key is absent.
  std::optional<std::string> text(const std::string& key) {
    used_.push_back(key);
    const auto it = fields_.find(key);
    if (it == fields_.end()) return std::nullopt;
    return it->second;
  }

  void fail(const std::string& message) {
    if (error_.empty()) error_ = message;
  }

  // Every key of the line must have been asked for.
  void finish() {
    for (const auto& [key, value] : fields_) {
      if (std::find(used_.begin(), used_.end(), key) == used_.end()) fail("unknown key " + key);
    }
  }

 private:
  const Fields& fields_;
  std::string& error_;
  std::vector<std::string> used_;
};

// The envelope a start line says: the tone's two words, or the named fields over the default (an instant attack and a held full level).
core::SoundEnvelope envelopeOf(Reader& r) {
  core::SoundEnvelope envelope;
  envelope.sustainLevel = 15;
  if (const std::optional<std::string> pair = r.text("words")) {
    const std::size_t colon = pair->find(':');
    const std::optional<std::int64_t> first = colon == std::string::npos ? std::nullopt : number(std::string_view(*pair).substr(0, colon));
    const std::optional<std::int64_t> second = colon == std::string::npos ? std::nullopt : number(std::string_view(*pair).substr(colon + 1));
    if (!first || !second || *first < 0 || *first > 0xFFFF || *second < 0 || *second > 0xFFFF) {
      r.fail("words=" + *pair + " is not two 16-bit numbers as first:second");
      return envelope;
    }
    return assets::decodeEnvelopeWords(static_cast<std::uint16_t>(*first), static_cast<std::uint16_t>(*second));
  }
  const auto curve = [&r](const char* key) { return r.word(key, "lin", "exp", false) ? core::EnvelopeCurve::Exponential : core::EnvelopeCurve::Linear; };
  envelope.attackRate = static_cast<std::uint8_t>(r.get("attack", 0, 127, 0));
  envelope.attackCurve = curve("attackcurve");
  envelope.decayRate = static_cast<std::uint8_t>(r.get("decay", 0, 15, 0));
  envelope.sustainLevel = static_cast<std::uint8_t>(r.get("sustain", 0, 15, 15));
  envelope.sustainRate = static_cast<std::uint8_t>(r.get("sustainrate", 0, 127, 0));
  envelope.sustainCurve = curve("sustaincurve");
  envelope.sustainDirection = r.word("sustaindir", "rise", "fall", false) ? core::EnvelopeDirection::Fall : core::EnvelopeDirection::Rise;
  envelope.releaseRate = static_cast<std::uint8_t>(r.get("release", 0, 31, 0));
  envelope.releaseCurve = curve("releasecurve");
  return envelope;
}

// The pitch a line says: `pitch=<4.12 ratio>` (default 0x1000), or `note=<word> centre=<word>`, each a note in the high byte and a fine tune in the low one.
audio::Pitch pitchOf(Reader& r) {
  if (r.text("note")) {
    const auto note = static_cast<std::uint32_t>(r.get("note", 0, 0xFFFF));
    const auto centre = static_cast<std::uint32_t>(r.get("centre", 0, 0xFFFF));
    if (r.text("pitch")) r.fail("pitch and note together");
    return audio::PitchNote{static_cast<std::uint8_t>(note >> 8), static_cast<std::uint8_t>(note & 0xFF), static_cast<std::uint8_t>(centre >> 8), static_cast<std::uint8_t>(centre & 0xFF)};
  }
  return audio::PitchRatio{static_cast<std::uint16_t>(r.get("pitch", 0, 0xFFFF, 0x1000))};
}

std::int16_t level(Reader& r, const char* key, std::optional<std::int64_t> fallback = std::nullopt) { return static_cast<std::int16_t>(r.get(key, -0x7FFF, 0x7FFF, fallback)); }

// The command a line says, or nothing with the reader's error set.
std::optional<audio::Command> commandOf(std::string_view name, Reader& r, SoundScript& script) {
  const auto voice = [&r] { return static_cast<std::uint32_t>(r.get("voice", 0, audio::kVoiceCount - 1)); };
  if (name == "start") {
    audio::StartVoice start;
    start.voice = voice();
    start.sample.bank = static_cast<std::uint16_t>(r.get("bank", 0, 0xFFFF));
    start.sample.sample = static_cast<std::uint16_t>(r.get("sample", 0, 0xFFFF));
    start.pitch = pitchOf(r);
    start.left = level(r, "left", audio::kFullLevel);
    start.right = level(r, "right", audio::kFullLevel);
    start.reverbSend = r.get("reverb", 0, 1, 0) != 0;
    start.envelope = envelopeOf(r);
    script.banks.insert(start.sample.bank);
    return start;
  }
  if (name == "change") {
    audio::ChangeVoice change;
    change.voice = voice();
    if (r.text("note")) change.pitch = pitchOf(r);
    else if (const auto pitch = r.optional("pitch", 0, 0xFFFF)) change.pitch = audio::PitchRatio{static_cast<std::uint16_t>(*pitch)};
    if (const auto left = r.optional("left", -0x7FFF, 0x7FFF)) change.left = static_cast<std::int16_t>(*left);
    if (const auto right = r.optional("right", -0x7FFF, 0x7FFF)) change.right = static_cast<std::int16_t>(*right);
    return change;
  }
  if (name == "release") return audio::ReleaseVoice{voice()};
  if (name == "stop") return audio::StopVoice{voice()};
  if (name == "master") {
    audio::SetMasterVolume master;
    master.left = level(r, "left");
    master.right = level(r, "right");
    return master;
  }
  if (name == "reverb") {
    audio::SetReverb reverb;
    if (const auto mode = r.optional("mode", 0, 0xFFFF)) reverb.mode = static_cast<std::uint32_t>(*mode);
    reverb.depthLeft = static_cast<std::int16_t>(r.get("left", -0x8000, 0x7FFF));
    reverb.depthRight = static_cast<std::int16_t>(r.get("right", -0x8000, 0x7FFF));
    reverb.half = static_cast<std::uint32_t>(r.get("half", 0, 0xFFFF, 0));
    return reverb;
  }
  if (name == "voicereverb") {
    audio::SetVoiceReverb send;
    send.voice = voice();
    send.on = r.get("on", 0, 1) != 0;
    return send;
  }
  const auto slot = [&r] { return static_cast<std::uint32_t>(r.get("slot", 0, 0xFFFF)); };
  if (name == "stream") {
    audio::StartStream stream;
    stream.slot = slot();
    stream.entry = static_cast<std::uint32_t>(r.get("entry", 0, 0xFFFFFF));
    stream.channels = static_cast<std::uint32_t>(r.get("channels", 1, 64, 2));
    stream.pair = static_cast<std::uint32_t>(r.get("pair", 0, 63, 0));
    stream.pitch = audio::PitchRatio{static_cast<std::uint16_t>(r.get("pitch", 0, 0xFFFF, audio::kStreamPitch))};
    stream.left = level(r, "left", audio::kFullLevel);
    stream.right = level(r, "right", audio::kFullLevel);
    stream.reverbSend = r.get("reverb", 0, 1, 0) != 0;
    return stream;
  }
  if (name == "streamstop") return audio::StopStream{slot()};
  if (name == "streamlevel") {
    audio::SetStreamLevel streamLevel;
    streamLevel.slot = slot();
    streamLevel.left = level(r, "left");
    streamLevel.right = level(r, "right");
    return streamLevel;
  }
  r.fail("unknown command " + std::string(name));
  return std::nullopt;
}

}  // namespace

core::Outcome<SoundScript> parseSoundScript(std::string_view text) {
  SoundScript script;
  std::optional<std::uint32_t> ticks;
  std::uint32_t lineNumber = 0;
  std::uint32_t lastTick = 0;
  std::size_t at = 0;
  while (at <= text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(at, end - at);
    at = end + 1;
    ++lineNumber;
    if (const std::size_t hash = line.find('#'); hash != std::string_view::npos) line = line.substr(0, hash);
    const std::vector<std::string_view> parts = words(line);
    if (parts.empty()) continue;
    const auto failure = [lineNumber](const std::string& message) { return core::Outcome<SoundScript>::failure("line " + std::to_string(lineNumber) + ": " + message); };

    if (parts[0] == "ticks") {
      const std::optional<std::int64_t> value = parts.size() == 2 ? number(parts[1]) : std::nullopt;
      if (!value || *value < 0 || *value > 0xFFFFFF) return failure("ticks needs one number");
      ticks = static_cast<std::uint32_t>(*value);
      continue;
    }
    if (parts[0] != "tick" || parts.size() < 3) return failure("a line is `ticks N` or `tick N command key=value...`");
    const std::optional<std::int64_t> tick = number(parts[1]);
    if (!tick || *tick < 0 || *tick > 0xFFFFFF) return failure("the tick is not a number");

    Fields fields;
    for (std::size_t i = 3; i < parts.size(); ++i) {
      const std::size_t equals = parts[i].find('=');
      if (equals == std::string_view::npos || equals == 0) return failure("`" + std::string(parts[i]) + "` is not key=value");
      if (!fields.emplace(std::string(parts[i].substr(0, equals)), std::string(parts[i].substr(equals + 1))).second) return failure("`" + std::string(parts[i].substr(0, equals)) + "` is given twice");
    }
    std::string error;
    Reader reader(fields, error);
    const std::optional<audio::Command> command = commandOf(parts[2], reader, script);
    reader.finish();
    if (!error.empty() || !command) return failure(error);
    script.commandsByTick[static_cast<std::uint32_t>(*tick)].push_back(*command);
    lastTick = std::max(lastTick, static_cast<std::uint32_t>(*tick));
  }
  script.ticks = ticks ? *ticks : (script.commandsByTick.empty() ? 0 : lastTick + 60);
  return core::Outcome<SoundScript>::success(std::move(script));
}

}  // namespace kamata::tool
