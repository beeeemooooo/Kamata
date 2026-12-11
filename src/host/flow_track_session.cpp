#include "host/flow_track_session.h"

#include <algorithm>
#include <atomic>
#include <random>
#include <system_error>

#include "host/file_bytes.h"
#include "host/flow_track_file.h"
#include "host/kamata_version.h"

namespace kamata::host {

core::Outcome<std::unique_ptr<ScratchFolder>> ScratchFolder::make(const std::filesystem::path& parent) {
  using Result = core::Outcome<std::unique_ptr<ScratchFolder>>;
  static std::atomic<unsigned> counter{0};
  std::random_device entropy;
  std::error_code error;
  for (int attempt = 0; attempt < 8; ++attempt) {
    const std::filesystem::path path = parent / ("kamata-flow-" + std::to_string((static_cast<std::uint64_t>(entropy()) << 32) | entropy()) + "-" + std::to_string(counter++));
    error.clear();
    if (std::filesystem::create_directory(path, error)) return Result::success(std::unique_ptr<ScratchFolder>(new ScratchFolder(path)));   // (false and no error: the name was taken; try another)
    if (error) return Result::failure("the scratch folder " + path.string() + " cannot be made: " + error.message());
  }
  return Result::failure("no free name for a scratch folder under " + parent.string());
}

ScratchFolder::~ScratchFolder() {
  std::error_code ignored;
  std::filesystem::remove_all(path_, ignored);
}

core::Outcome<std::unique_ptr<FlowTrackSession>> FlowTrackSession::open(const RaceOptions& options, const std::filesystem::path& scratchParent) {
  using Result = core::Outcome<std::unique_ptr<FlowTrackSession>>;
  std::unique_ptr<FlowTrackSession> session(new FlowTrackSession());
  session->careerPath_ = options.careerFile;
  session->extraChaseCamera_ = options.extraChaseCamera;
  if (!options.recordFlow.empty()) {
    if (const core::Status writable = checkWritable(options.recordFlow); !writable.ok()) return Result::failure("--record-flow: " + writable.error);
    session->recording_ = true;
    session->path_ = options.recordFlow;
    FlowTrack& track = session->writer_.track();
    track.version = KAMATA_VERSION_STRING;
    track.extraChaseCamera = options.extraChaseCamera;
    track.hasStore = !options.careerFile.empty();
    if (track.hasStore && std::filesystem::exists(std::filesystem::path(options.careerFile))) {
      auto bytes = readFileBytes(options.careerFile);
      if (!bytes.ok()) return Result::failure("--record-flow: the career file " + options.careerFile + " cannot be read: " + bytes.error);
      track.hasCareer = true;
      track.career = std::move(bytes.value);
    }
    return Result::success(std::move(session));
  }
  if (options.playFlow.empty()) return Result::success(std::move(session));
  auto bytes = readFileBytes(options.playFlow);
  if (!bytes.ok()) return Result::failure("--play-flow: " + bytes.error);
  auto decoded = decodeFlowTrack(bytes.value);
  if (!decoded.ok()) return Result::failure("--play-flow " + options.playFlow + ": " + decoded.error);
  session->playing_ = true;
  session->track_ = std::move(decoded.value);
  const FlowTrack& track = session->track_;
  if (!track.refusal.empty()) return Result::failure("--play-flow " + options.playFlow + ": the run it recorded cannot be reproduced: " + track.refusal);
  session->extraChaseCamera_ = track.extraChaseCamera;
  session->careerPath_.clear();   // (a recording of a run with no store has none: a hidden run's)
  if (!track.hasStore) return Result::success(std::move(session));
  std::error_code error;
  const std::filesystem::path parent = scratchParent.empty() ? std::filesystem::temp_directory_path(error) : scratchParent;
  if (error) return Result::failure("--play-flow: no temporary folder: " + error.message());
  auto scratch = ScratchFolder::make(parent);
  if (!scratch.ok()) return Result::failure("--play-flow: " + scratch.error);
  session->scratch_ = std::move(scratch.value);
  session->careerPath_ = (session->scratch_->path() / "career.kcar").string();   // (a store over a file that is not there when the recording had none, as the played run's)
  if (track.hasCareer) {
    if (const core::Status written = writeFileBytes(session->careerPath_, track.career); !written.ok()) return Result::failure("--play-flow: the recorded career cannot be put in " + session->careerPath_ + ": " + written.error);
  }
  return Result::success(std::move(session));
}

std::optional<std::uint64_t> FlowTrackSession::limit(const std::vector<std::uint64_t>& shots) const {
  if (!playing_) return std::nullopt;
  std::uint64_t end = track_.endTick;
  if (!shots.empty()) end = std::min(end, *std::max_element(shots.begin(), shots.end()));
  return end;
}

core::Status FlowTrackSession::write(std::uint64_t ticks) {
  if (!recording_) return core::done();
  writer_.track().endTick = ticks;
  if (const core::Status written = writeFileBytes(path_, encodeFlowTrack(writer_.track())); !written.ok()) return core::failed("--record-flow: " + written.error);
  return core::done();
}

core::Status FlowTrackSession::writeIfDue(std::int64_t nowNs, std::uint64_t ticks) {
  if (!recording_) return core::done();
  if (!lastWriteNs_) {
    lastWriteNs_ = nowNs;
    return core::done();
  }
  if (nowNs - *lastWriteNs_ < kFlushIntervalNs) return core::done();
  lastWriteNs_ = nowNs;
  return write(ticks);
}

std::string FlowTrackSession::summary() const {
  if (!recording_) return {};
  const FlowTrack& track = writer_.track();
  if (track.refusal.empty()) return "recorded the flow's controls (" + std::to_string(track.changes.size()) + " changes, " + std::to_string(track.checkpoints.size()) + " checkpoints, " + std::to_string(track.endTick) + " ticks) to " + path_;
  return "recorded the flow's controls to " + path_ + ", which cannot be played again: " + track.refusal;
}

}  // namespace kamata::host
