#include "assets/geometry/car_model.h"

#include <cstdio>
#include <string>

#include "assets/geometry/part_set.h"
#include "assets/geometry/units.h"

namespace kamata::assets::geometry {
namespace {

constexpr std::uint32_t kSectionCount = 5;
constexpr std::size_t kBodySetEntry = 2;    // the word at 4 * 2 of the file: the part set of the body
constexpr std::size_t kWheelSetEntry = 5;   // the word at 4 * 5: the part set of the wheels
constexpr std::size_t kShadowEntry = 3;     // the word at 4 * 3: the shadow's chain of pieces, which ends where the section of the next word starts
constexpr std::size_t kAfterShadowEntry = 4;
constexpr std::size_t kPieceHeaderBytes = 4;  // flags, one byte not used, the point count, the piece's kind
constexpr std::uint8_t kPieceKind = 0x69;
constexpr std::size_t kPointBytes = 6;
constexpr std::size_t kTrailHeaderBytes = 4;    // two halfwords: the size in quadwords, the record count
constexpr std::size_t kTrailRecordBytes = 20;   // a channel, two points, two colours
constexpr std::uint16_t kTrailChannelCount = 3;

std::string hexAt(const std::string& what, std::size_t at) {
  char where[32];
  std::snprintf(where, sizeof where, " at offset 0x%zX", at);
  return what + where;
}

// The shadow: pieces of a 4-byte header and their points (three 16-bit numbers each), every piece padded to 16 bytes, until a piece
// with no points.
core::Outcome<std::vector<ShadowPiece>> liftShadow(const FileView& file, std::size_t from, std::size_t end) {
  using Result = core::Outcome<std::vector<ShadowPiece>>;
  FileReader r(file);
  std::vector<ShadowPiece> pieces;
  for (std::size_t at = from; at + kPieceHeaderBytes <= end;) {
    const std::size_t points = r.u8(at + 2);
    if (!r.ok()) return Result::failure(r.error());
    if (points == 0) return Result::success(std::move(pieces));
    if (r.u8(at + 3) != kPieceKind) return Result::failure(hexAt("a shadow piece of a kind other than 0x69", at));
    const std::size_t bytes = (kPieceHeaderBytes + points * kPointBytes + 15) & ~std::size_t{15};
    if (at + bytes > end) return Result::failure(hexAt("a shadow piece that runs past its section", at));
    ShadowPiece piece;
    piece.flags = r.u8(at);
    for (std::size_t k = 0; k < points; ++k) {
      const std::size_t p = at + kPieceHeaderBytes + k * kPointBytes;
      piece.points.push_back({static_cast<float>(r.s16(p)) * kPositionUnit, static_cast<float>(r.s16(p + 2)) * kPositionUnit,
                              static_cast<float>(r.s16(p + 4)) * kPositionUnit});
    }
    if (!r.ok()) return Result::failure(r.error());
    pieces.push_back(std::move(piece));
    at += bytes;
  }
  return Result::failure("the shadow's pieces are not ended by a piece with no points");
}

// The trail ribbons: a header of two halfwords (the size of the section in 16-byte quadwords, which is the transfer size of the game's DMA, and the number of records), then that many records of 20 bytes:
// the channel, point A (three s16), point B, colour A (three bytes), colour B; the section is padded to 16 bytes. The first halfword is the record count's quadwords, which the lift checks.
core::Outcome<std::vector<TrailRecord>> liftTrails(const FileView& file, std::size_t from, std::size_t end) {
  using Result = core::Outcome<std::vector<TrailRecord>>;
  FileReader r(file);
  const std::size_t quadwords = r.u16(from);
  const std::size_t count = r.u16(from + 2);
  if (!r.ok()) return Result::failure(r.error());
  if (end < from || end - from < kTrailHeaderBytes + count * kTrailRecordBytes) return Result::failure(hexAt(std::to_string(count) + " trail records that do not fit their section", from));
  if (quadwords != (kTrailHeaderBytes + count * kTrailRecordBytes + 15) / 16) return Result::failure(hexAt("a trail section whose size in quadwords is not its records'", from));
  std::vector<TrailRecord> trails;
  for (std::size_t i = 0; i < count; ++i) {
    const std::size_t at = from + kTrailHeaderBytes + i * kTrailRecordBytes;
    TrailRecord record;
    const std::uint16_t channel = r.u16(at);
    if (channel >= kTrailChannelCount) return Result::failure(hexAt("a trail record of a channel above 2", at));
    record.channel = static_cast<std::uint8_t>(channel);
    for (std::size_t k = 0; k < 3; ++k) {
      record.a[k] = static_cast<float>(r.s16(at + 2 + 2 * k)) * kPositionUnit;
      record.b[k] = static_cast<float>(r.s16(at + 8 + 2 * k)) * kPositionUnit;
      record.colourA[k] = r.u8(at + 14 + k);
      record.colourB[k] = r.u8(at + 17 + k);
    }
    if (!r.ok()) return Result::failure(r.error());
    trails.push_back(record);
  }
  return Result::success(std::move(trails));
}

}  // namespace

core::Outcome<CarModel> liftCarModel(const FileView& file) {
  using Result = core::Outcome<CarModel>;
  FileReader r(file);
  if (r.u32(0) != kSectionCount) return Result::failure(r.ok() ? "the car file's section table does not have five sections" : r.error());
  const std::size_t bodyAt = r.pointer(4 * kBodySetEntry, 0);
  const std::size_t wheelsAt = r.pointer(4 * kWheelSetEntry, 0);
  const std::size_t shadowAt = r.pointer(4 * kShadowEntry, 0);
  const std::size_t shadowEnd = r.pointer(4 * kAfterShadowEntry, 0);
  if (!r.ok()) return Result::failure(r.error());
  CarModel model;
  auto body = liftPartSet(file, bodyAt);
  if (!body.ok()) return Result::failure("body parts: " + body.error);
  model.body = std::move(body.value);
  auto wheels = liftPartSet(file, wheelsAt);
  if (!wheels.ok()) return Result::failure("wheel parts: " + wheels.error);
  model.wheels = std::move(wheels.value);
  auto shadow = liftShadow(file, shadowAt, shadowEnd);
  if (!shadow.ok()) return Result::failure("shadow: " + shadow.error);
  model.shadow = std::move(shadow.value);
  auto trails = liftTrails(file, shadowEnd, wheelsAt);
  if (!trails.ok()) return Result::failure("trails: " + trails.error);
  model.trails = std::move(trails.value);
  return Result::success(std::move(model));
}

}  // namespace kamata::assets::geometry
