#include "load/reflection_data_load.h"

#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <utility>

namespace kamata::load {
namespace {

constexpr std::uint32_t kRowBytes = 12;
constexpr std::size_t kMaxReflectionRows = 128;

using Result = core::Outcome<sim::ReflectionData>;

}  // namespace

core::Outcome<sim::ReflectionData> loadReflectionData(const assets::ExecutableImage& image, const assets::ReflectionRelease& release) {
  if (release.modeGroups == 0 || release.modeGroups > sim::kReflectionGroups) return Result::failure("the reflection modes' group count " + std::to_string(release.modeGroups) + " does not fit the draw data");
  assets::ImageReader reader(image);
  std::array<std::uint32_t, sim::kReflectionGroups> table{};
  for (std::uint32_t group = 0; group < release.modeGroups; ++group) table[group] = reader.u32(release.modeTables + 4 * group);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure("the reflection modes' table of tables: " + status.error);
  const auto tables = std::span<const std::uint32_t>(table).first(release.modeGroups);
  const std::uint32_t lowest = *std::min_element(tables.begin(), tables.end()), highest = *std::max_element(tables.begin(), tables.end());
  sim::ReflectionData data;
  for (std::uint32_t at = lowest;; at += kRowBytes) {
    if (data.rows.size() >= kMaxReflectionRows) return Result::failure("the reflection modes' rows do not end within " + std::to_string(kMaxReflectionRows) + " rows");
    data.rows.push_back({reader.f32(at), reader.f32(at + 4), reader.u32(at + 8)});
    if (const core::Status status = reader.status(); !status.ok()) return Result::failure("the reflection modes' rows: " + status.error);
    if (!(data.rows.back().start < data.rows.back().end)) return Result::failure("the reflection modes: the row at " + std::to_string(at) + " ends before it starts");
    if (data.rows.back().mode > sim::kMaxReflectionMode) {   // 0x226460 indexes the four-word table at 0x2F5230 by the mode: a larger one would read past it
      return Result::failure("the reflection modes: row " + std::to_string(data.rows.size() - 1) + " (at " + std::to_string(at) + ") has the mode " + std::to_string(data.rows.back().mode) + ", above " +
                             std::to_string(sim::kMaxReflectionMode));
    }
    if (at >= highest && data.rows.back().end == release.modeTableEnd) break;   // the last table's last row
  }
  data.first.resize(release.modeGroups);
  for (std::uint32_t group = 0; group < release.modeGroups; ++group) {
    if ((table[group] - lowest) % kRowBytes != 0) return Result::failure("the reflection modes' table " + std::to_string(group) + " does not start on a row");
    data.first[group] = (table[group] - lowest) / kRowBytes;
  }
  return Result::success(std::move(data));
}

core::Status checkModeThreePicture(const sim::ReflectionData& modes, std::uint32_t group, bool hasModeThree) {
  if (hasModeThree) return core::done();
  if (group >= modes.first.size()) return core::failed("the reflection modes have no table for the course group " + std::to_string(group));
  const std::size_t begin = modes.first[group];
  std::size_t end = modes.rows.size();   // the table's rows run to the first row of the next table, or to the end of the last
  for (const std::uint32_t other : modes.first) {
    if (other > begin && other < end) end = other;
  }
  for (std::size_t row = begin; row < end && row < modes.rows.size(); ++row) {
    if (modes.rows[row].mode == 3) {
      return core::failed("the course group " + std::to_string(group) + "'s reflection table has a mode 3 row (row " + std::to_string(row) + ") but the course's reflection file holds no mode 3 picture: the game never draws that");
    }
  }
  return core::done();
}

}  // namespace kamata::load
