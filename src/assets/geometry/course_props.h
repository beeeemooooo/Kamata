#pragma once
// The course's props file (docs/formats/COURSE_MODEL.md, 9): a part set of objects drawn along the course, and the texture chains that
// animate two of the course's textures (each chain uploads one frame: a patch of texels and a palette). It is the archive entry 495 +
// the course's index in the release's course order (the loader's function 0x220FF0 reads entry 0x1EF + the index 0x21EA38 gives the
// course key, which counts the 15 keys in order). The file is a table of pointers: all but the last are frame chains, the last is the
// part set.
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/geometry/car_part.h"
#include "assets/geometry/file_view.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

struct ByteRange {
  std::size_t offset = 0;
  std::size_t bytes = 0;
};

struct CourseProps {
  std::vector<CarPart> parts;
  // In the file, in the order the file lists them; each is a DMA chain of GIF packets (texture/course_chain.h). The chains of a course
  // form groups with one destination each (a rectangle of one atlas and a palette); the frames of a group follow each other.
  std::vector<ByteRange> frameChains;
};

core::Outcome<CourseProps> liftCourseProps(const FileView& file);

// The props file's texture chains, as the bytes of each in `file` (empty for a course with none).
inline std::vector<std::span<const std::uint8_t>> frameChainBytes(const FileView& file, const CourseProps& props) {
  std::vector<std::span<const std::uint8_t>> chains;
  for (const ByteRange& range : props.frameChains) chains.push_back(file.bytes().subspan(range.offset, range.bytes));
  return chains;
}

}  // namespace kamata::assets::geometry
