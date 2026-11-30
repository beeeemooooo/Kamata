#include "commands/sound_survey_command.h"

#include <cstdio>
#include <optional>
#include <string>

#include "assets/game_files.h"
#include "assets/sound/sound_stream_survey.h"
#include "assets/sound/sound_survey.h"
#include "command.h"
#include "core/hash.h"
#include "survey_options.h"

namespace kamata::tool {
namespace {

std::string count(std::uint64_t value) { return std::to_string(value); }

// The value of a survey figure as text, or nothing for a key the survey does not have.
std::optional<std::string> figure(const assets::SoundSurvey& s, const std::string& key) {
  if (key == "entries") return count(s.entries);
  if (key == "parsed") return count(s.parsed);
  if (key == "with_samples") return count(s.withSamples);
  if (key == "with_sound_table") return count(s.withSoundTable);
  if (key == "with_tables") return count(s.withTables);
  if (key == "tables_read") return count(s.tablesRead);
  if (key == "table_records") return count(s.tableRecords);
  if (key == "records_of_other_kind") return count(s.recordsOfOtherKind);
  if (key == "records_of_other_attributes") return count(s.recordsOfOtherAttributes);
  if (key == "tables_longer_than_tones") return count(s.tablesLongerThanTones);
  if (key == "slots_past_count") return count(s.slotsPastCount);
  if (key == "programs") return count(s.programs);
  if (key == "tones") return count(s.tones);
  if (key == "reverb_tones") return count(s.reverbTones);
  if (key == "samples") return count(s.samples);
  if (key == "looped_samples") return count(s.loopedSamples);
  if (key == "frames") return count(s.frames);
  if (key == "digest") return core::toHex16(s.digest);
  if (key == "pcm_digest") return core::toHex16(s.pcmDigest);
  return std::nullopt;
}

// The same for the streams' and clips' figures.
std::optional<std::string> figure(const assets::SoundStreamSurvey& s, const std::string& key) {
  if (key == "streams") return count(s.streams);
  if (key == "stream_channels") return count(s.streamChannels);
  if (key == "stream_frames") return count(s.streamFrames);
  if (key == "clip_entries") return count(s.clipEntries);
  if (key == "clip_packs") return count(s.clipPacks);
  if (key == "packed_clips") return count(s.packedClips);
  if (key == "clip_frames") return count(s.clipFrames);
  if (key == "stream_pcm_digest") return core::toHex16(s.pcmDigest);
  return std::nullopt;
}

unsigned long long wide(std::uint64_t value) { return static_cast<unsigned long long>(value); }

}  // namespace

int runSoundSurvey(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool sound-survey <disc: CHD or folder> [--expect key=value]...\n";
  SurveyOptions options;
  if (!parseSurveyOptions(args, usage, options)) return kExitError;

  auto game = assets::GameFiles::open(options.disc);
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  const assets::SoundSurvey banks = assets::surveySoundBanks(game.value->archive(), game.value->release());
  const assets::SoundStreamSurvey streams = assets::surveySoundStreams(game.value->archive(), game.value->release());
  std::printf("entries          %u\n", banks.entries);
  std::printf("parsed           %u of %u\n", banks.parsed, banks.entries);
  std::printf("with samples     %u\n", banks.withSamples);
  std::printf("with sound table %u\n", banks.withSoundTable);
  std::printf("with tables      %u\n", banks.withTables);
  std::printf("tables of sounds %u read, %llu records (kind past 2: %llu, first halfword not 0: %llu, longer than the tones: %u)\n", banks.tablesRead, wide(banks.tableRecords),
              wide(banks.recordsOfOtherKind), wide(banks.recordsOfOtherAttributes), banks.tablesLongerThanTones);
  std::printf("slots past count %u\n", banks.slotsPastCount);
  std::printf("programs         %llu\n", wide(banks.programs));
  std::printf("tones            %llu (to the reverb: %llu)\n", wide(banks.tones), wide(banks.reverbTones));
  std::printf("samples          %llu (looped: %llu), %llu frames\n", wide(banks.samples), wide(banks.loopedSamples), wide(banks.frames));
  std::printf("digest           %s\n", core::toHex16(banks.digest).c_str());
  std::printf("pcm digest       %s\n", core::toHex16(banks.pcmDigest).c_str());
  std::printf("streams          %u (channels: %u), %llu frames\n", streams.streams, streams.streamChannels, wide(streams.streamFrames));
  std::printf("clips            %u single, %u in %u packs, %llu frames\n", streams.clipEntries, streams.packedClips, streams.clipPacks, wide(streams.clipFrames));
  std::printf("stream pcm digest %s\n", core::toHex16(streams.pcmDigest).c_str());
  std::printf("problems         %zu\n", banks.problems.size() + streams.problems.size());
  for (const std::string& problem : banks.problems) std::printf("  %s\n", problem.c_str());
  for (const std::string& problem : streams.problems) std::printf("  %s\n", problem.c_str());

  const bool clean = banks.problems.empty() && streams.problems.empty();
  return options.expectations.check(
      [&](const std::string& key) {
        const auto bank = figure(banks, key);
        return bank ? *bank : figure(streams, key).value_or("");
      },
      clean ? kExitOk : kExitDiffers);
}

}  // namespace kamata::tool
