#include "assets/geometry/course_geometry.h"

#include <cstdio>
#include <string>

#include "core/fixed_split.h"

namespace kamata::assets::geometry {
namespace {

constexpr std::uint32_t kSupportedVersion = 3;
constexpr std::size_t kBlockRecordBytes = 0x40;  // four tags of 16 bytes
constexpr std::size_t kTagBytes = 16;
constexpr std::size_t kSkyRecordsAt = 0x10;      // from the sky header
constexpr std::uint32_t kReferenceTag = 3;       // a tag that sends the data it points at

// A pass of a block, or a sky record, is one tag: its first word holds the kind of tag and the quadword count, its second the
// pointer to the data, its upper 8 bytes two commands that the stream starts with. The stream the unit sees is those 8 bytes and
// then the data.
bool readStream(FileReader& r, std::size_t tagAt, std::size_t structureAt, std::vector<std::uint8_t>& stream) {
  const std::uint32_t head = r.u32(tagAt);
  if (!r.ok()) return false;
  if (((head >> 28) & 7u) != kReferenceTag) {
    char text[96];
    std::snprintf(text, sizeof text, "the tag at offset 0x%zX is of kind %u, not a reference tag", tagAt, (head >> 28) & 7u);
    r.fail(text);
    return false;
  }
  const std::size_t quadwords = head & 0xFFFFu;
  const auto commands = r.bytes(tagAt + 8, 8);
  const std::size_t data = quadwords ? r.pointer(tagAt + 4, structureAt) : 0;
  const auto bytes = quadwords ? r.bytes(data, quadwords * 16) : std::span<const std::uint8_t>{};
  if (!r.ok()) return false;
  stream.assign(commands.begin(), commands.end());
  stream.insert(stream.end(), bytes.begin(), bytes.end());
  return true;
}

core::Outcome<CourseBlock> liftBlock(const FileView& file, std::size_t recordsAt, std::size_t modelAt, std::size_t index) {
  using Result = core::Outcome<CourseBlock>;
  FileReader r(file);
  CourseBlock block;
  std::vector<std::uint8_t> stream;
  for (std::size_t p = 0; p < 4; ++p) {
    if (!readStream(r, recordsAt + kBlockRecordBytes * index + kTagBytes * p, modelAt, stream)) {
      return Result::failure("block " + std::to_string(index) + " pass " + std::to_string(p) + ": " + r.error());
    }
    auto pass = liftPass(stream, StreamKind::CourseBlock);
    if (!pass.ok()) return Result::failure("block " + std::to_string(index) + " pass " + std::to_string(p) + ": " + pass.error);
    block.passes[p] = std::move(pass.value);
  }
  return Result::success(std::move(block));
}

core::Outcome<PassGeometry> liftSkyRecord(const FileView& file, std::size_t skyAt, std::size_t index) {
  using Result = core::Outcome<PassGeometry>;
  FileReader r(file);
  std::vector<std::uint8_t> stream;
  if (!readStream(r, skyAt + kSkyRecordsAt + kTagBytes * index, skyAt, stream)) return Result::failure("sky record " + std::to_string(index) + ": " + r.error());
  auto pass = liftPass(stream, StreamKind::Sky);
  if (!pass.ok()) return Result::failure("sky record " + std::to_string(index) + ": " + pass.error);
  return pass;
}

}  // namespace

core::Outcome<CourseGeometry> liftCourseModel(const FileView& file, std::size_t modelAt, unsigned threads) {
  using Result = core::Outcome<CourseGeometry>;
  FileReader r(file);
  // The model header: a count of block records, where they are, then the visibility lists.
  const std::size_t blockCount = r.u32(modelAt + 4);
  const std::size_t recordsAt = r.pointer(modelAt + 8, modelAt);
  r.bytes(recordsAt, blockCount * kBlockRecordBytes);  // the records lie inside the file
  if (!r.ok()) return Result::failure(r.error());

  CourseGeometry course;
  course.blocks.resize(blockCount);
  auto visibility = liftVisibility(file, modelAt, blockCount);
  if (!visibility.ok()) return Result::failure(visibility.error);
  course.visibility = std::move(visibility.value);

  // The weight of a block is the size of its four streams: known from the records without lifting anything.
  std::vector<std::uint64_t> weights(blockCount, 1);
  for (std::size_t b = 0; b < blockCount; ++b) {
    for (std::size_t p = 0; p < 4; ++p) weights[b] += r.u32(recordsAt + kBlockRecordBytes * b + kTagBytes * p) & 0xFFFFu;
  }
  if (!r.ok()) return Result::failure(r.error());

  const std::size_t parts = core::partsFor(blockCount, threads);
  const auto ranges = core::splitByWeight(weights, parts);
  std::vector<std::string> errors(blockCount);  // the message of a block that failed; empty for the others
  core::runBlocks(ranges, [&](std::size_t, const core::IndexRange& range) {
    for (std::size_t b = range.begin; b < range.end; ++b) {
      auto block = liftBlock(file, recordsAt, modelAt, b);
      if (block.ok()) course.blocks[b] = std::move(block.value);
      else errors[b] = std::move(block.error);
    }
  });
  for (const std::string& e : errors)
    if (!e.empty()) return Result::failure(e);
  return Result::success(std::move(course));
}

core::Outcome<std::vector<PassGeometry>> liftCourseSky(const FileView& file, std::size_t skyAt) {
  using Result = core::Outcome<std::vector<PassGeometry>>;
  FileReader r(file);
  const std::size_t skyCount = r.u32(skyAt);
  if (!r.ok()) return Result::failure(r.error());
  std::vector<PassGeometry> sky;
  for (std::size_t s = 0; s < skyCount; ++s) {
    auto record = liftSkyRecord(file, skyAt, s);
    if (!record.ok()) return Result::failure(record.error);
    sky.push_back(std::move(record.value));
  }
  return Result::success(std::move(sky));
}

core::Outcome<CourseGeometry> liftCourse(const FileView& file, unsigned threads) {
  using Result = core::Outcome<CourseGeometry>;
  FileReader r(file);
  if (r.u32(0) != kSupportedVersion) return Result::failure(r.ok() ? "the course file's version is " + std::to_string(r.u32(0)) + ", not 3" : r.error());
  const std::size_t modelAt = r.u32(4), skyAt = r.u32(8), chainAt = r.u32(12), declaredBytes = r.u32(16);
  if (!r.ok()) return Result::failure(r.error());
  if (declaredBytes > file.size() || chainAt > declaredBytes || modelAt >= skyAt || skyAt >= chainAt) {
    return Result::failure("the course file's header names sections that do not fit its size");
  }
  auto course = liftCourseModel(file, modelAt, threads);
  if (!course.ok()) return course;
  course.value.textureChainOffset = chainAt;
  course.value.textureChainBytes = declaredBytes - chainAt;
  auto sky = liftCourseSky(file, skyAt);
  if (!sky.ok()) return Result::failure(sky.error);
  course.value.sky = std::move(sky.value);
  return course;
}

}  // namespace kamata::assets::geometry
