#include "commands/sound_race_render_command.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "audio/timing.h"
#include "command.h"
#include "commands/audio_compare.h"
#include "core/hash.h"
#include "core/wav_bytes.h"
#include "file_io.h"
#include "host/hash_chain.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/race_sound.h"
#include "host/steady_clock.h"
#include "host/tick_step.h"
#include "wav_file.h"

namespace kamata::tool {
namespace {

constexpr std::size_t kWindowTicks = 60;
constexpr std::size_t kBlockSamples = static_cast<std::size_t>(audio::kFramesPerTick) * 2;

}  // namespace

int runSoundRaceRender(std::span<const std::string_view> args) {
  constexpr const char* kUsage = "usage: kamatatool sound-render <disc> --replay <file.krpl> <out.wav> [--levels] [--starts <starts.tsv>]\n";
  bool levels = false;
  std::string startsPath;
  if (args.size() < 4 || args[1] != "--replay") {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  for (std::size_t i = 4; i < args.size(); ++i) {
    if (args[i] == "--levels") {
      levels = true;
    } else if (args[i] == "--starts" && i + 1 < args.size() && startsPath.empty()) {
      startsPath = std::string(args[++i]);
    } else {
      std::fputs(kUsage, stderr);
      return kExitError;
    }
  }
  host::RaceOptions options;
  options.replay = std::string(args[2]);
  const host::SteadyClock clock;
  auto race = host::prepareRace(options, std::string(args[0]), clock);
  if (!race.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", race.error.c_str());
    return kExitError;
  }
  if (!race.value.sound) {
    std::fprintf(stderr, "kamatatool: the race has no sound\n");
    return kExitError;
  }
  std::vector<std::int16_t> mix;
  race.value.sound->captureInto(&mix);
  std::vector<host::VoiceStartRecord> starts;
  if (!startsPath.empty()) race.value.sound->recordStartsInto(&starts);
  host::HashChain replay;
  const host::RaceSource& source = race.value.source;
  for (std::uint64_t tick = 0; tick < source.ticks(); ++tick) {
    const host::TickResult stepped = host::stepTick(*race.value.session, source, tick, replay, std::nullopt, race.value.sound.get());
    if (stepped.kind == host::TickKind::Ended) break;   // the race ended: the render is of the ticks it had
    if (stepped.kind != host::TickKind::Stepped) {
      std::fprintf(stderr, "kamatatool: tick %llu: %s\n", static_cast<unsigned long long>(tick), stepped.message.c_str());
      return kExitError;
    }
  }
  const auto written = writeFile(std::string(args[3]), core::wavBytes(mix, 2, audio::kSampleRate));
  if (!written.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
    return kExitError;
  }

  if (!startsPath.empty()) {
    std::string tsv = "tick\tvoice\tleft\tright\tbank\tsample\n";
    for (const host::VoiceStartRecord& s : starts)
      tsv += std::to_string(s.tick) + "\t" + std::to_string(s.voice) + "\t" + std::to_string(s.left) + "\t" + std::to_string(s.right) + "\t" + std::to_string(s.bank) + "\t" + std::to_string(s.sample) + "\n";
    const auto startsWritten = writeFile(startsPath, std::vector<std::uint8_t>(tsv.begin(), tsv.end()));
    if (!startsWritten.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", startsWritten.error.c_str());
      return kExitError;
    }
  }

  double sum = 0.0;
  int peak = 0;
  std::size_t soundingBlocks = 0;
  const std::size_t blocks = mix.size() / kBlockSamples;
  std::vector<double> windowLevels;
  double windowSum = 0.0;
  for (std::size_t b = 0; b < blocks; ++b) {
    bool any = false;
    for (std::size_t i = b * kBlockSamples; i < (b + 1) * kBlockSamples; ++i) {
      const double v = static_cast<double>(mix[i]) / 32768.0;
      sum += v * v;
      windowSum += v * v;
      peak = std::max(peak, std::abs(static_cast<int>(mix[i])));
      any = any || mix[i] != 0;
    }
    if (any) ++soundingBlocks;
    if ((b + 1) % kWindowTicks == 0) {
      windowLevels.push_back(levelDb(windowSum / static_cast<double>(kBlockSamples * kWindowTicks)));
      windowSum = 0.0;
    }
  }
  std::printf("ticks      %zu (%zu frames)\n", blocks, mix.size() / 2);
  std::printf("replay     %s\naudio      %s\n", core::toHex16(replay.value()).c_str(), core::toHex16(race.value.sound->hash()).c_str());
  std::printf("level      peak %.2f dBFS, RMS %.2f dBFS, %zu of %zu blocks not silent\n", peak == 0 ? kSilenceDb : 20.0 * std::log10(static_cast<double>(peak) / 32768.0), levelDb(mix.empty() ? 0.0 : sum / static_cast<double>(mix.size())), soundingBlocks, blocks);
  if (levels) {
    for (std::size_t w = 0; w < windowLevels.size(); ++w) std::printf("second %3zu (tick %5zu)  %8.2f dBFS\n", w, w * kWindowTicks, windowLevels[w]);
  }
  std::printf("%s\n", race.value.sound->summary().c_str());
  return kExitOk;
}

}  // namespace kamata::tool
