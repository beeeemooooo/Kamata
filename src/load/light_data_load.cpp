#include "load/light_data_load.h"

#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>


namespace kamata::load {
namespace {

constexpr std::size_t kMatrixBytes = 64;
using Result = core::Outcome<sim::LightData>;

std::uint32_t wordAt(std::span<const std::uint8_t> file, std::size_t at) {
  std::uint32_t value = 0;
  std::memcpy(&value, file.data() + at, 4);
  return value;
}

core::Mat4 matrixAt(std::span<const std::uint8_t> file, std::size_t at) {
  core::Mat4 m;
  std::memcpy(&m, file.data() + at, kMatrixBytes);
  return m;
}

// 0x22A648 for one record: the first three rows times -1 and normalised (0x2CA480, 0x2CA2E0: the squares of x and y added, then z, a square root, one divided by it, each lane times
// that, w zero), then the matrix transposed (0x2CA318).
void fixDirections(core::Mat4& m) {
  for (int row = 0; row < 3; ++row) {
    core::Vec4 v = core::scale(m.row[row], -1.0f);
    const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    const float inverse = length > 0.0f ? 1.0f / length : std::numeric_limits<float>::max();   // the vector unit's divide by zero gives the largest finite float: a zero row stays zero
    m.row[row] = {v.x * inverse, v.y * inverse, v.z * inverse, 0.0f};
  }
  const core::Mat4 source = m;
  const auto lane = [&](int row, int column) {
    const core::Vec4& v = source.row[row];
    return column == 0 ? v.x : column == 1 ? v.y : column == 2 ? v.z : v.w;
  };
  for (int row = 0; row < 4; ++row) m.row[row] = {lane(0, row), lane(1, row), lane(2, row), lane(3, row)};
}

// What the walks of `sim::carLight` rely on, said once at load (the stage keeps its refusals as a guard): both run-length tables are whole pairs that cover the same number of nodes,
// every record they name exists, and each station table has a nibble for every node. Sets `light.nodeCount` from the tables.
core::Status validate(sim::LightData& light) {
  const auto covered = [&](const std::vector<std::uint8_t>& runs, std::uint64_t& nodes) -> core::Status {
    if (runs.size() % 2 != 0) return core::failed("a run-length table is not whole pairs");
    nodes = 0;
    for (std::size_t i = 0; i < runs.size(); i += 2) {
      if (runs[i] >= light.directions.size()) return core::failed("a run-length table names record " + std::to_string(runs[i]) + " of " + std::to_string(light.directions.size()));
      nodes += runs[i + 1];
    }
    return core::done();
  };
  std::uint64_t a = 0, b = 0;
  if (const core::Status status = covered(light.runsA, a); !status.ok()) return status;
  if (const core::Status status = covered(light.runsB, b); !status.ok()) return status;
  if (a == 0 || a != b) return core::failed("the two run-length tables cover " + std::to_string(a) + " and " + std::to_string(b) + " nodes");
  for (const std::vector<std::uint8_t>& station : light.stations)
    if (station.size() < (a + 1) / 2) return core::failed("a station table has fewer nibbles than the " + std::to_string(a) + " nodes");
  light.nodeCount = static_cast<std::uint32_t>(a);
  return core::done();
}

}  // namespace

core::Outcome<std::uint32_t> lightEntryOf(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, std::uint32_t courseKey) {
  assets::ImageReader reader(image);
  if (courseKey >= release.light.courseKeys) return core::Outcome<std::uint32_t>::failure("the course key " + std::to_string(courseKey) + " has no light file (the table holds " + std::to_string(release.light.courseKeys) + " keys)");
  const std::uint8_t byte = reader.u8(release.light.courseTable + courseKey);
  if (const core::Status status = reader.status(); !status.ok()) return core::Outcome<std::uint32_t>::failure("the light file's table: " + status.error);
  return core::Outcome<std::uint32_t>::success(release.light.courseFirstEntry + byte);
}

core::Outcome<sim::LightData> loadLightData(std::span<const std::uint8_t> file, const assets::ExecutableImage& image, const assets::LightRelease& release) {
  if (file.size() < 8) return Result::failure("the light file is shorter than its bundle's header");
  const std::uint32_t blocks = wordAt(file, 0);
  if (blocks == 0 || file.size() < 4 + 4ull * blocks) return Result::failure("the light file's bundle has no block");
  const std::size_t block = wordAt(file, 4);
  if (block + 4 + 4 * 9 > file.size()) return Result::failure("the light block's header is outside the file (or the bundle's offset is)");
  const std::uint32_t count = wordAt(file, block);
  std::array<std::size_t, 9> offset{};
  for (std::size_t i = 0; i < offset.size(); ++i) offset[i] = block + wordAt(file, block + 4 + 4 * i);
  // The tables follow each other in this order: directions, colours, the two run-length tables, the five stations; the last ends with the file.
  for (std::size_t i = 0; i < offset.size(); ++i) {
    const std::size_t end = i + 1 < offset.size() ? offset[i + 1] : file.size();
    if (offset[i] > end || end > file.size()) return Result::failure("the light file's tables are out of order or outside the file");
  }
  if (count == 0 || offset[0] + count * kMatrixBytes > offset[1] || offset[1] + count * kMatrixBytes > offset[2]) return Result::failure("the light file's record tables do not hold its count of records");
  sim::LightData light;
  for (std::uint32_t i = 0; i < count; ++i) {
    core::Mat4 directions = matrixAt(file, offset[0] + i * kMatrixBytes);
    fixDirections(directions);
    light.directions.push_back(directions);
    light.colours.push_back(matrixAt(file, offset[1] + i * kMatrixBytes));
  }
  const auto bytes = [&](std::size_t from, std::size_t to) { return std::vector<std::uint8_t>(file.begin() + static_cast<std::ptrdiff_t>(from), file.begin() + static_cast<std::ptrdiff_t>(to)); };
  light.runsA = bytes(offset[2], offset[3]);
  light.runsB = bytes(offset[3], offset[4]);
  for (std::size_t i = 0; i < light.stations.size(); ++i) light.stations[i] = bytes(offset[4 + i], i + 1 < light.stations.size() ? offset[5 + i] : file.size());
  if (const core::Status status = validate(light); !status.ok()) return Result::failure(status.error);
  assets::ImageReader reader(image);
  light.tintScale = reader.vec4(release.tintScale);
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure("the tint scale: " + status.error);
  return Result::success(std::move(light));
}

}  // namespace kamata::load
