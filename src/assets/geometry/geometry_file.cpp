#include "assets/geometry/geometry_file.h"

#include <utility>

#include "assets/geometry/geometry_check.h"

namespace kamata::assets::geometry {
namespace {

constexpr unsigned kCheckThreads = 3;  // the thread count a course is lifted at a second time, to compare with one

void append(std::vector<std::string>& to, std::vector<std::string> more) {
  for (std::string& problem : more) to.push_back(std::move(problem));
}

LiftedFile liftCourseFile(const FileView& file) {
  LiftedFile out;
  auto course = liftCourse(file);
  if (!course.ok()) {
    out.problems.push_back(course.error);
    return out;
  }
  out.lifted = true;
  out.hash = hashGeometry(course.value);
  out.visibilityHash = hashVisibility(course.value.visibility);
  out.counts = countGeometry(course.value);
  auto again = liftCourse(file, kCheckThreads);
  if (!again.ok() || hashGeometry(again.value) != out.hash) out.problems.push_back("the course's geometry depends on the number of threads");
  for (const CourseBlock& b : course.value.blocks)
    for (const PassGeometry& p : b.passes) append(out.problems, checkInvariants(p));
  for (const PassGeometry& p : course.value.sky) append(out.problems, checkInvariants(p));
  return out;
}

LiftedFile liftCarFile(const FileView& file, unsigned carModel, const CarLodTables& lodTables) {
  LiftedFile out;
  auto car = liftCarModel(file);
  if (!car.ok()) {
    out.problems.push_back(car.error);
    return out;
  }
  out.lifted = true;
  out.hash = hashGeometry(car.value);
  out.counts = countGeometry(car.value);
  for (const CarPart& p : car.value.body) append(out.problems, checkInvariants(p));
  for (const CarPart& p : car.value.wheels) append(out.problems, checkInvariants(p));
  append(out.problems, checkCarModel(car.value, lodTables, carModel));
  return out;
}

}  // namespace

LiftedFile liftFile(const FileView& file, FileKind kind, unsigned carModel, const CarLodTables& lodTables) {
  return kind == FileKind::Course ? liftCourseFile(file) : liftCarFile(file, carModel, lodTables);
}

}  // namespace kamata::assets::geometry
