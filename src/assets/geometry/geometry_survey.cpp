#include "assets/geometry/geometry_survey.h"

#include <memory>
#include <mutex>

#include "core/fixed_split.h"
#include "core/hash.h"

namespace kamata::assets::geometry {
namespace {

// One file to lift: a course or a car model's body file.
struct Job {
  std::uint16_t entry;
  FileKind kind;
  unsigned model;  // cars
};

SurveyedFile liftJob(GameFiles& game, const Job& job, const CarLodTables& lod) {
  SurveyedFile out;
  out.entry = job.entry;
  auto bytes = game.archive().readUnpacked(job.entry);
  if (!bytes.ok()) {
    out.problems.push_back(bytes.error);
    return out;
  }
  static_cast<LiftedFile&>(out) = liftFile(FileView::stored(bytes.value), job.kind, job.model, lod);
  return out;
}

}  // namespace

core::Outcome<GeometrySurvey> surveyGeometry(const GameOpener& open, unsigned threads) {
  using Result = core::Outcome<GeometrySurvey>;
  auto first = open();
  if (!first.ok()) return Result::failure(first.error);
  const ReleaseInfo& release = first.value->release();
  const GeometryRelease& row = release.geometry;
  auto lod = readCarLodTables(first.value->files(), release);
  if (!lod.ok()) return Result::failure(lod.error);

  std::vector<Job> jobs;
  for (std::uint16_t entry : row.courseEntries) jobs.push_back({entry, FileKind::Course, 0});
  for (unsigned m = 0; m < row.carModels; ++m) jobs.push_back({static_cast<std::uint16_t>(row.firstCarEntry + m * row.entriesPerCar), FileKind::CarModel, m});

  std::vector<std::uint64_t> weights;
  for (const Job& job : jobs) {
    auto entry = first.value->archive().entry(job.entry);
    weights.push_back(entry.ok() ? std::uint64_t{entry.value.unpackedBytes} + 1 : 1);
  }
  std::vector<SurveyedFile> results(jobs.size());
  std::string openFailure;
  std::mutex failureLock;
  const auto ranges = core::splitByWeight(weights, core::partsFor(jobs.size(), threads));
  core::runBlocks(ranges, [&](std::size_t part, const core::IndexRange& range) {
    std::unique_ptr<GameFiles> mine;
    GameFiles* game = nullptr;
    if (part == 0) {
      game = first.value.get();  // the game opened above serves the first block
    } else {
      auto opened = open();
      if (!opened.ok()) {
        std::lock_guard guard(failureLock);
        if (openFailure.empty()) openFailure = opened.error;
        return;
      }
      mine = std::move(opened.value);
      game = mine.get();
    }
    for (std::size_t i = range.begin; i < range.end; ++i) results[i] = liftJob(*game, jobs[i], lod.value);
  });
  if (!openFailure.empty()) return Result::failure(openFailure);

  GeometrySurvey survey;
  std::uint64_t digest = core::kFnvOffset;
  for (std::size_t i = 0; i < jobs.size(); ++i) {
    (jobs[i].kind == FileKind::Course ? survey.courses : survey.cars).push_back(results[i]);
    std::uint8_t hashBytes[8];
    for (unsigned b = 0; b < 8; ++b) hashBytes[b] = static_cast<std::uint8_t>(results[i].hash >> (8 * b));
    digest = core::fnv1a64(hashBytes, sizeof hashBytes, digest);
    for (const std::string& problem : results[i].problems) survey.problems.push_back("entry " + std::to_string(jobs[i].entry) + ": " + problem);
  }
  survey.digest = digest;
  return Result::success(std::move(survey));
}

core::Outcome<GeometrySurvey> surveyGeometry(const std::filesystem::path& disc, unsigned threads) {
  return surveyGeometry([&disc] { return GameFiles::open(disc); }, threads);
}

}  // namespace kamata::assets::geometry
