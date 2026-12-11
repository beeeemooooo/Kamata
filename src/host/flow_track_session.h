#pragma once
// The file side of `--record-flow` and `--play-flow` (ours; docs/formats/FLOW_TRACK.md), made once for a run and wired by the live run: nothing here draws, opens a window or reads a clock.
// Recording: before anything can change them, the career file the menus will load and the extra chase camera are taken into the track; the track is written (atomically, `writeFileBytes`) every couple of minutes of a run
// that is played and when it ends. Replaying: the recording is read and refused if it says it cannot be reproduced, its career is put in a scratch folder as the career file the menus load and save (the player's own is never
// touched), and the folder is removed with the session. A kill or a crash leaves the scratch folder behind (a temporary folder, `kamata-flow-*`).
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/outcome.h"
#include "core/status.h"
#include "host/flow_track.h"
#include "host/options.h"

namespace kamata::host {

// A folder made under `parent` and removed, with what is in it, when this goes. Its name is random and its making must succeed (an existing name is tried again, a few times).
class ScratchFolder {
 public:
  static core::Outcome<std::unique_ptr<ScratchFolder>> make(const std::filesystem::path& parent);
  ScratchFolder(const ScratchFolder&) = delete;
  ScratchFolder& operator=(const ScratchFolder&) = delete;
  ~ScratchFolder();
  const std::filesystem::path& path() const { return path_; }

 private:
  explicit ScratchFolder(std::filesystem::path path) : path_(std::move(path)) {}
  std::filesystem::path path_;
};

class FlowTrackSession {
 public:
  // The session of a run: inactive when it has neither option. `scratchParent` is where a replay's scratch folder is made (empty: the system's temporary folder).
  static core::Outcome<std::unique_ptr<FlowTrackSession>> open(const RaceOptions& options, const std::filesystem::path& scratchParent = {});

  bool recording() const { return recording_; }
  bool playing() const { return playing_; }
  // The career file the menus' store is over: the options' own, or a replay's scratch copy; empty: none (a run with no store).
  const std::string& careerPath() const { return careerPath_; }
  // The extra chase camera the races are made with: the recording's when replaying, else the options'.
  bool extraChaseCamera() const { return extraChaseCamera_; }
  const FlowTrack* played() const { return playing_ ? &track_ : nullptr; }
  FlowTrackWriter* writer() { return recording_ ? &writer_ : nullptr; }
  void refuse(std::string reason) { if (recording_) writer_.refuse(std::move(reason)); }

  // The flow's tick at which a replay ends: the recording's end, or the last picture asked for (`shots`) if that is sooner.
  std::optional<std::uint64_t> limit(const std::vector<std::uint64_t>& shots) const;

  // Recording: writes the file (the flow having run `ticks`). `periodically`: only when `intervalNs` has passed since the last write (the run's own clock, `nowNs`).
  core::Status write(std::uint64_t ticks);
  core::Status writeIfDue(std::int64_t nowNs, std::uint64_t ticks);
  // What the last `write` did, for the run to say.
  std::string summary() const;

  static constexpr std::int64_t kFlushIntervalNs = 120'000'000'000;   // two minutes

 private:
  FlowTrackSession() = default;

  bool recording_ = false, playing_ = false;
  bool extraChaseCamera_ = false;
  std::string path_;         // where a recording is written
  std::string careerPath_;
  FlowTrack track_;          // a replay's recording
  FlowTrackWriter writer_;   // a recording's track as it is made
  std::optional<std::int64_t> lastWriteNs_;   // the clock's reading at the last write (the first reading of `writeIfDue` is the baseline)
  std::unique_ptr<ScratchFolder> scratch_;   // last member: removed after everything that could use the career in it
};

}  // namespace kamata::host
