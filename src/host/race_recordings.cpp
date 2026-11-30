#include "host/race_recordings.h"

#include <filesystem>

#include "host/file_bytes.h"

namespace kamata::host {

std::string recordingPathOf(const std::string& base, std::uint32_t number) {
  if (base.empty() || number <= 1) return base;
  const std::filesystem::path path(base);
  std::filesystem::path numbered = path.parent_path() / (path.stem().string() + "." + std::to_string(number) + path.extension().string());
  return numbered.string();
}

RecordingReport writeRecording(const RaceRecordings& recordings, std::uint32_t number, const core::Outcome<std::vector<std::uint8_t>>& bytes) {
  RecordingReport report;
  const auto put = [&](const std::string& path, bool explicitFile) {
    if (path.empty()) return;
    const core::Status status = bytes.ok() ? writeFileBytes(path, bytes.value) : core::failed(bytes.error);
    if (status.ok()) report.written.push_back(path);
    else if (explicitFile) report.error = status.error;
    else report.warnings.push_back("the last race could not be recorded: " + status.error);
  };
  put(recordingPathOf(recordings.explicitPath, number), true);
  put(recordings.lastRace, false);
  return report;
}

}  // namespace kamata::host
