#include "assets/cinematic_cameras.h"

#include <bit>
#include <cmath>
#include <string>

#include "assets/r5_pack.h"
#include "core/byte_io.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kHeaderBytes = 16;
constexpr std::size_t kRowBytes = 64;
constexpr std::uint16_t kHeaderKind = 4;
constexpr std::uint16_t kHeaderConstant = 15;  // the third halfword of every track [observed]; no code reads it

}  // namespace

core::Outcome<CinematicCameraTrack> readCinematicCameraTrack(std::span<const std::uint8_t> section) {
  using Result = core::Outcome<CinematicCameraTrack>;
  core::ByteReader header(section);
  const std::uint16_t kind = header.u16();
  const auto rows = static_cast<std::int16_t>(header.u16());
  const std::uint16_t constant = header.u16();
  if (!header.ok()) return Result::failure("shorter than its header");
  if (kind != kHeaderKind || constant != kHeaderConstant) return Result::failure("its header is " + std::to_string(kind) + " and " + std::to_string(constant) + ", not 4 and 15");
  if (rows <= 0) return Result::failure("holds " + std::to_string(rows) + " rows");
  if (section.size() != kHeaderBytes + kRowBytes * static_cast<std::size_t>(rows)) return Result::failure("is " + std::to_string(section.size()) + " bytes, not 16 and " + std::to_string(rows) + " rows of 64");
  CinematicCameraTrack track;
  track.rows.resize(static_cast<std::size_t>(rows));
  core::ByteReader reader(section.subspan(kHeaderBytes));
  const auto next = [&reader] { return std::bit_cast<float>(reader.u32()); };
  for (CinematicCameraRow& row : track.rows) {
    row.eye = {next(), next(), next()};
    row.lens = next();
    row.target = {next(), next(), next()};
    next();  // word 7: the lens again [observed]; not read
    row.reference = {next(), next(), next()};
    for (int i = 0; i < 5; ++i) next();  // words 11 to 15: not read
    for (const float f : {row.eye[0], row.eye[1], row.eye[2], row.lens, row.target[0], row.target[1], row.target[2], row.reference[0], row.reference[1], row.reference[2]}) {
      if (!std::isfinite(f)) return Result::failure("holds a word that is not finite");
    }
  }
  return Result::success(std::move(track));
}

core::Outcome<CinematicCameras> readCinematicCameras(std::span<const std::uint8_t> pack) {
  using Result = core::Outcome<CinematicCameras>;
  const auto count = r5PackSectionCount(pack);
  if (!count.ok()) return Result::failure("the character pack: " + count.error);
  if (count.value != kCharacterPackSections) return Result::failure("the character pack holds " + std::to_string(count.value) + " sections, not " + std::to_string(kCharacterPackSections));
  CinematicCameras out;
  for (std::uint32_t i = 0; i < kCameraTracks; ++i) {
    const std::uint32_t index = kCameraFirstSection + i;
    const std::string where = "the character pack, camera section " + std::to_string(index) + ": ";
    const auto section = r5PackSection(pack, index);
    if (!section.ok()) return Result::failure(where + section.error);
    auto track = readCinematicCameraTrack(section.value);
    if (!track.ok()) return Result::failure(where + track.error);
    out.tracks[i] = std::move(track.value);
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::assets
