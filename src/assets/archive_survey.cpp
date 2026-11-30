#include "assets/archive_survey.h"

#include <exception>
#include <memory>

#include "assets/game_files.h"
#include "core/byte_io.h"
#include "core/fixed_split.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

// What one entry gave; each part of the split writes only the slots of its own entries.
struct EntryResult {
  bool located = false;
  bool readable = false;
  std::uint64_t hash = 0;
  std::string problem;
};

void surveyEntry(R5Archive& archive, std::size_t index, EntryResult& result) {
  if (const core::Status located = archive.checkLocated(index); !located.ok()) {
    result.problem = located.error;
    return;
  }
  result.located = true;
  try {
    const auto bytes = archive.readUnpacked(index);
    if (!bytes.ok()) {
      result.problem = bytes.error;
      return;
    }
    result.readable = true;
    result.hash = core::fnv1a64(bytes.value.data(), bytes.value.size());
  } catch (const std::exception& error) {  // a part of the split must not throw (core/fixed_split.h): say which entry failed instead
    result.problem = "entry " + std::to_string(index) + ": " + error.what();
  }
}

}  // namespace

core::Outcome<ArchiveSurvey> surveyArchive(const GameOpener& open, unsigned threads) {
  using Result = core::Outcome<ArchiveSurvey>;
  auto first = open();
  if (!first.ok()) return Result::failure(first.error);
  const R5Table table = first.value->archive().table();
  const std::size_t count = table.entries.size();

  // Entries differ in size by a factor of thousands, so the blocks are cut by the work an entry costs: its sectors read, and its
  // unpacked bytes when it is compressed. The cut depends on the table alone.
  std::vector<std::uint64_t> weights;
  for (const R5Entry& entry : table.entries) weights.push_back(entry.sectorCount + (entry.compressed() ? entry.unpackedBytes / kR5SectorBytes : 0));
  const std::vector<core::IndexRange> blocks = core::splitByWeight(weights, core::partsFor(count, threads));

  std::vector<EntryResult> results(count);
  std::vector<std::string> openErrors(blocks.size());  // by part: a worker that cannot open its own copy says so
  core::runBlocks(blocks, [&](std::size_t part, core::IndexRange range) {
    std::unique_ptr<GameFiles> mine;
    if (part == 0) {
      mine = std::move(first.value);
    } else {
      auto opened = open();
      if (!opened.ok()) {
        openErrors[part] = opened.error;
        return;
      }
      mine = std::move(opened.value);
    }
    for (std::size_t i = range.begin; i < range.end; ++i) surveyEntry(mine->archive(), i, results[i]);
  });
  for (const std::string& error : openErrors) {
    if (!error.empty()) return Result::failure(error);
  }

  ArchiveSurvey survey;
  survey.entries = static_cast<std::uint32_t>(count);
  core::ByteWriter digest;
  for (std::size_t i = 0; i < count; ++i) {
    const R5Entry& entry = table.entries[i];
    survey.located += results[i].located;
    survey.readable += results[i].readable;
    survey.compressed += entry.compressed();
    survey.decoded += entry.compressed() && results[i].readable;
    survey.storedBytes += entry.storedBytes;
    survey.unpackedBytes += entry.unpackedBytes;
    if (!results[i].problem.empty()) survey.problems.push_back(results[i].problem);
    digest.u64(results[i].hash);
    digest.u32(entry.unpackedBytes);
  }
  survey.digest = core::fnv1a64(digest.bytes().data(), digest.bytes().size());
  return Result::success(std::move(survey));
}

core::Outcome<ArchiveSurvey> surveyArchive(const std::filesystem::path& disc, unsigned threads) {
  return surveyArchive([&disc] { return GameFiles::open(disc); }, threads);
}

}  // namespace kamata::assets
