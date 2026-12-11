#include "commands/sound_render_command.h"

#include <array>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/file_system.h"
#include "assets/game_files.h"
#include "assets/sound/reverb_modes.h"
#include "assets/sound/sound_bank.h"
#include "audio/bank_samples.h"
#include "audio/mixer.h"
#include "host/sound_assets.h"
#include "host/sound_start_reverb.h"
#include "audio/stream_player.h"
#include "audio/output_hash.h"
#include "audio/stream_source.h"
#include "audio/timing.h"
#include "command.h"
#include "commands/sound_race_render_command.h"
#include "commands/sound_script.h"
#include "core/hash.h"
#include "core/wav_bytes.h"
#include "file_io.h"
#include "wav_file.h"

namespace kamata::tool {
namespace {

// Decodes the banks a script names from the game's archive into `samples`. Fails, saying which bank, for an entry that cannot be read or has no samples.
core::Outcome<bool> loadBanks(assets::GameFiles& game, const SoundScript& script, audio::BankSamples& samples) {
  for (const std::uint32_t entry : script.banks) {
    const auto bytes = game.archive().readUnpacked(entry);
    if (!bytes.ok()) return core::Outcome<bool>::failure("bank " + std::to_string(entry) + ": " + bytes.error);
    auto bank = assets::readSoundBankEntry(bytes.value);
    if (!bank.ok()) return core::Outcome<bool>::failure("bank " + std::to_string(entry) + ": " + bank.error);
    if (bank.value.shape != assets::SoundBankEntryShape::Samples) return core::Outcome<bool>::failure("bank " + std::to_string(entry) + ": the entry has no samples");
    samples.add(entry, std::move(bank.value.samples));
  }
  return core::Outcome<bool>::success(true);
}

// The streams of the disc as the player asks for them: an entry is read whole from the archive and decoded block by block as it plays.
class ArchiveStreams final : public audio::StreamSource {
 public:
  explicit ArchiveStreams(assets::GameFiles& game) : game_(game) {}

  std::unique_ptr<audio::StreamFeed> open(std::uint32_t entry, std::uint32_t channels) const override {
    auto bytes = game_.archive().readUnpacked(entry);
    if (!bytes.ok()) return nullptr;
    return audio::openDecodedStream(std::make_shared<const std::vector<std::uint8_t>>(std::move(bytes.value)), channels);
  }

 private:
  assets::GameFiles& game_;
};

struct Rendered {
  std::vector<std::int16_t> samples;  // interleaved stereo
  audio::OutputHashChain hash;
  audio::Mixer::Ignored ignored;
  std::array<audio::StreamStatus, audio::kStreamSlotCount> streams;
};

// Runs the script's ticks through a mixer that starts as the game's sound does (the driver's reverb modes, set as 0x295AF8 sets them): the commands of each tick, then 800 frames.
Rendered renderScript(const SoundScript& script, const audio::SampleSource& source, const audio::StreamSource& streams, const assets::ReverbModes& reverbModes) {
  audio::Mixer mixer(source, &streams, audio::MixerOutput::Game, &reverbModes);
  mixer.apply(host::soundStartReverb());
  Rendered rendered;
  for (std::uint32_t tick = 0; tick < script.ticks; ++tick) {
    const auto commands = script.commandsByTick.find(tick);
    const std::span<const audio::Command> now = commands == script.commandsByTick.end() ? std::span<const audio::Command>() : std::span<const audio::Command>(commands->second);
    const std::span<const std::int16_t> out = mixer.render(now, audio::kFramesPerTick);
    rendered.hash.add(out);
    rendered.samples.insert(rendered.samples.end(), out.begin(), out.end());
  }
  rendered.ignored = mixer.ignored();
  rendered.streams = mixer.streamStates();
  return rendered;
}

unsigned long long wide(std::uint64_t value) { return static_cast<unsigned long long>(value); }

}  // namespace

int runSoundRender(std::span<const std::string_view> args) {
  if (args.size() >= 2 && args[1] == "--replay") return runSoundRaceRender(args);
  if (args.size() != 3) {
    std::fprintf(stderr, "usage: kamatatool sound-render <disc: CHD or folder> <script> <out.wav>\n");
    return kExitError;
  }
  const auto scriptBytes = readFile(std::string(args[1]));
  if (!scriptBytes.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", scriptBytes.error.c_str());
    return kExitError;
  }
  const auto script = parseSoundScript(std::string_view(reinterpret_cast<const char*>(scriptBytes.value.data()), scriptBytes.value.size()));
  if (!script.ok()) {
    std::fprintf(stderr, "kamatatool: %s: %s\n", std::string(args[1]).c_str(), script.error.c_str());
    return kExitError;
  }
  auto game = assets::GameFiles::open(std::string(args[0]));
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  audio::BankSamples samples;
  if (const auto loaded = loadBanks(*game.value, script.value, samples); !loaded.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", loaded.error.c_str());
    return kExitError;
  }

  const auto reverbModes = host::loadReverbModes(*game.value);
  if (!reverbModes.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", reverbModes.error.c_str());
    return kExitError;
  }

  const Rendered rendered = renderScript(script.value, samples, ArchiveStreams(*game.value), reverbModes.value);
  const auto written = writeFile(std::string(args[2]), core::wavBytes(rendered.samples, 2, audio::kSampleRate));
  if (!written.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
    return kExitError;
  }
  std::printf("ticks      %u (%zu frames)\n", script.value.ticks, rendered.samples.size() / 2);
  const audio::Mixer::Ignored& ignored = rendered.ignored;
  std::printf("ignored    %llu bad voice, %llu missing sample, %llu bad half, %llu unknown reverb mode, %llu bad stream, %llu missing stream, %llu stream failed\n", wide(ignored.badVoice),
              wide(ignored.missingSample), wide(ignored.badHalf), wide(ignored.unknownMode), wide(ignored.badStream), wide(ignored.missingStream), wide(ignored.streamFailed));
  for (std::uint32_t slot = 0; slot < audio::kStreamSlotCount; ++slot) {
    const audio::StreamStatus& status = rendered.streams[slot];
    const char* state = status.state == audio::StreamState::Playing ? "playing" : status.state == audio::StreamState::Ended ? "ended" : "idle";
    std::printf("stream %u   %s, %llu blocks\n", slot, state, wide(status.blocks));
  }
  std::printf("hash       %s\n", core::toHex16(rendered.hash.value()).c_str());
  return kExitOk;
}

}  // namespace kamata::tool
