#pragma once
// A course's geometry, lifted from its file: R5.ALL entry 41 + course key (docs/formats/COURSE_MODEL.md). The file holds the
// course's blocks (each in four passes, each pass a stream of vector-unit commands), its sky records, and the chain that uploads
// its textures; this lifts the first two into meshes and says where the third is.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/geometry/course_pass.h"
#include "assets/geometry/course_visibility.h"
#include "assets/geometry/file_view.h"
#include "core/outcome.h"

namespace kamata::assets::geometry {

struct CourseBlock {
  std::array<PassGeometry, 4> passes;
};

struct CourseGeometry {
  std::vector<CourseBlock> blocks;
  std::vector<PassGeometry> sky;   // one per sky record: the gradient bands and the cloud bands
  CourseVisibility visibility;     // which blocks to draw from where (not part of the geometry hash)
  std::size_t textureChainOffset = 0;  // where the course's texture chain starts in the file, and
  std::size_t textureChainBytes = 0;   // how long it is (the texture lift reads it)
};

// Lifts the course in `file`. The blocks are independent, so they are cut into fixed blocks by index and lifted on `threads`
// threads; the result does not depend on the count.
core::Outcome<CourseGeometry> liftCourse(const FileView& file, unsigned threads = 1);

// The two parts of liftCourse, for a file that holds a model or a sky without the course file's header (the opening cinematic's pack, docs/formats/CINEMATIC.md 3, whose
// sections are bare models and skies). `liftCourseModel` lifts the blocks and the visibility lists of the model header at `modelAt` (all its pointers are relative to it) and
// leaves the sky and the texture chain of the result empty; `liftCourseSky` lifts the sky records of the sky header at `skyAt`.
core::Outcome<CourseGeometry> liftCourseModel(const FileView& file, std::size_t modelAt, unsigned threads = 1);
core::Outcome<std::vector<PassGeometry>> liftCourseSky(const FileView& file, std::size_t skyAt);

}  // namespace kamata::assets::geometry
