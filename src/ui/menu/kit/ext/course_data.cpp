#include "ui/menu/kit/ext/course_data.h"

#include <string>

#include "career/rules/course_kind.h"
#include "core/contract.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/runner_support.h"

namespace kamata::ui::menu::kit::ext {

namespace {

constexpr Site kCourseResource = 0x27DC68;  // `0x27DA68`'s resource load
constexpr std::uint32_t kCourseFileTable = 0x30C068;   // 8 bytes an entry: the course data's file number, `course_kind * 8`
constexpr std::uint32_t kClassAddress = 0x1E2D14A;
// The three loader pointers of the course card (docs/formats/COURSE_CARD.md): the route, the base model and the parts model.
constexpr std::size_t kRoute = blockIndex(0x1E30888), kBaseModel = blockIndex(0x1E308AC), kPartsModel = blockIndex(0x1E308B0);
constexpr std::uint32_t kStepLoadFile = 0, kStepRoute = 1, kStepBaseModel = 2, kStepSkip = 3, kStepPartsModel = 4, kStepResource = 5, kStepDone = 6;

}  // namespace

bool courseDataStep(MenuKit& kit, CourseDataWords w, std::uint32_t mode, std::uint32_t course, std::uint32_t reverse) {
  switch (w.step) {
    case kStepLoadFile: {
      const std::uint32_t file = kit.exeWord(kCourseFileTable + career::course_kind(course, reverse) * 8);
      if (libraryFile(kit, w.pending, w.pendingFile, file)) return false;
      ++w.step;
      return false;
    }
    case kStepRoute:
      kit.word(kRoute) = pointer_word::kLoaderHandle;
      ++w.step;
      return false;
    case kStepBaseModel:
      kit.word(kBaseModel) = pointer_word::kLoaderHandle;
      ++w.step;
      return false;
    case kStepSkip:
      ++w.step;
      return false;
    case kStepPartsModel:
      kit.word(kPartsModel) = pointer_word::kLoaderHandle;
      if (w.heapMark != nullptr) *w.heapMark = pointer_word::kLoaderHandle;
      ++w.step;
      return false;
    case kStepResource: {
      int first = 0;
      switch (mode) {
        case 0: first = kit.record().difficulty * 5 + static_cast<std::int16_t>(runner::prefixHalf(kit, kClassAddress)); break;
        case 1: first = 0x10; break;
        case 2: first = 0x11; break;
        case 3: first = 0x14; break;
        case 4: first = 0x13; break;
        case 5: first = 0x15; break;
        case kStepDone: first = reverse != 0 ? 0x17 : 0x16; break;
        default: first = 0x12; break;
      }
      if (resourceLoad(kit, kCourseResource, first + 0x307, 1, 1) != 1) return false;
      ++w.step;
      return false;
    }
    case 6:
      w.step = 0;
      return true;
    default: core::contractViolation(("the course data loader has no step " + std::to_string(w.step)).c_str());
  }
}

}  // namespace kamata::ui::menu::kit::ext
