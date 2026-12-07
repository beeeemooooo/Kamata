#include "ui/menu/screens/select_class_round/select_class_round.h"

#include "ui/menu/screens/select_class_round/select_class_round_parts.h"

namespace kamata::ui::menu {

using namespace class_round;

void enterSelectClassRound(MenuKit& kit, std::size_t row) {
  ClassRound s;
  s.cursorBack = kit.exeWord(0x333EB0);   // the two globals keep what the executable's data holds until the round list first writes them (the EXTRA row reads the first before it moves)
  s.pending = kit.exeWord(0x333EB4);
  writePool(kit.state(), row, s);
}

SelectClassRoundResult selectClassRoundResult(const MenuState& state, std::size_t row) {
  const ClassRound s = readPool<ClassRound>(state, row);
  SelectClassRoundResult result;
  result.finished = s.finished != 0;
  result.course = s.course;
  result.timeOfDay = s.timeOfDay;
  result.reverse = s.reverse;
  return result;
}

namespace {

// 0x265850: the fade in, and the fade out that ends the screen. True once the fade out has ended: the screen is finished and hands its words to the runner (`s`).
bool stepFades(MenuKit& kit, ClassRound& s, int classRow) {
  std::uint32_t& subMode = kit.word(word::kSubMode);
  if (subMode == 0) {
    if (kit.fadeInStep(kFadeIn) == 1) subMode = 1;
    kit.word(word::kTimer20) = 0;
    kit.word(word::kSelV) = 0;
    kit.word(word::kFlag) = 0;
    kit.word(word::kTimer24) = 0;
  }
  if (subMode == 2 || kit.word(word::kTimer20) == 0x3C) {
    if (kit.fadeOutStep(kFadeOut)) {
      s.timeOfDay = runner::tableWord(kit, kTimeByRound + asWord(classRow) * 0x10);
      s.course = runner::tableWord(kit, kCourseByRound + asWord(classRow) * 0x10);
      s.reverse = runner::prefixHalf(kit, kClassAddress) == 3 ? 1u : 0u;
      runner::setPrefixHalf(kit, kRoundAddress, 0);
      if (runner::prefixHalf(kit, kClassAddress) == 4) {
        for (std::size_t k = 0; k < 6; ++k) {
          career::CarState& state = kit.record().car_state[2 + 3 * k];
          if (kit.record().car_state[1 + 3 * k] == career::CarState::Won && state == career::CarState::Locked) state = career::CarState::Available;
        }
      }
      subMode = 0;
      kit.word(word::kCounter) = 0;
      kit.word(word::kTimer20) = 0;
      kit.word(word::kTimer24) = 0;
      kit.word(word::kFlag) = 0;
      kit.word(word::kSelH) = 0;
      kit.word(word::kSelV) = 0;
      s.finished = 1;
      return true;
    }
    subMode = 2;
  }
  return false;
}

// 0x262558 by the flag word: the class list, the round list or the course roll.
MenuResult stepByFlag(MenuKit& kit, ClassRound& s, int classRow) {
  const career::Record& record = kit.record();
  std::uint32_t& flag = kit.word(word::kFlag);
  MenuResult result;
  switch (flag) {
    case 0:
    case 1:
      if (record.gp_milestones < 1) {
        kit.word(word::kTextId) = asWord(record.difficulty + 6);
        kit.word(word::kPrelude) = kPreludeProfile;
        kit.word(word::kTimer24) = 0x12;
        kit.word(word::kCounter) = 0xA0;
        flag = 2;
      } else {
        result = classList(kit, s);
      }
      break;
    case 2:
    case 3:
      result = roundList(kit, s, classRow);
      break;
    case 4:
    case 5:
      result = courseRoll(kit, s, classRow);
      break;
    default:
      break;
  }
  (void)kHintClassList;
  return result;
}

}  // namespace

MenuResult stepSelectClassRound(MenuKit& kit, std::size_t row) {
  ClassRound s = readPool<ClassRound>(kit.state(), row);
  s.finished = 0;
  const career::Record& record = kit.record();
  const int classValue = recordClass(kit);
  const int classRow = (record.gp_progress < 5 || classValue < 1 || classValue > 3) ? classValue : 6;
  MenuResult result;
  if (!stepFades(kit, s, classRow)) result = stepByFlag(kit, s, classRow);
  writePool(kit.state(), row, s);
  return result;
}

}  // namespace kamata::ui::menu
