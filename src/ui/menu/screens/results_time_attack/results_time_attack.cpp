#include "ui/menu/screens/results_time_attack/results_time_attack.h"

#include <array>
#include <cstring>

#include "career/rules/password.h"
#include "career/rules/rival_courses.h"
#include "career/rules/time_attack_rank.h"
#include "core/convert.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/results_exit.h"
#include "ui/menu/kit/ext/results_history.h"
#include "ui/menu/kit/ext/results_name_entry.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/ext/word_cast.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/results_time_attack/results_time_attack_page.h"

namespace kamata::ui::menu {

namespace u1b = kit::ext::u1b;
namespace race = kit::ext::race;
using namespace time_attack_results;

namespace {

using kit::ext::cast::asInt;
using kit::ext::results::kResultLeave;   // the results' answers (`0x212DA8`'s switch, `kit/ext/results_exit.h`)
using kit::ext::results::kResultReplay;
using kit::ext::results::kResultRetry;
using kit::ext::results::kResultStay;
constexpr std::int32_t kNoPlace = -1;

// The password's coder (`0x290750`): its record on the stack of the reference machine and the buffer it writes, the tables of the executable (the 32 characters and the 11-byte key), the library's draw it makes
// inside (`0x2904A8`, site 0x290520).
constexpr std::uint32_t kPasswordFields = 0x1FFFEA0, kPasswordBuffer = 0x1D6AC60, kHelperPassword = 0x290750, kPasswordDraw = 0x290520;
constexpr std::uint32_t kPasswordAlphabet = 0x30C1B0, kPasswordKey = 0x30C1D8, kCarValues = 0x304A4E, kCarStride = 12;
constexpr std::uint32_t kTextPassword = 0x32CA68, kFormatPassword = 0x334038;

std::int32_t f2i(float v) { return core::softFloatToInt32(v); }

// ---- The password -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The coder's answer and its twelve characters live in two globals for the screen's length (the kit's outside words).
std::uint32_t& passwordResult(MenuKit& kit) { return kit.state().outside[outside_word::kResultsPasswordResult]; }

std::uint32_t passwordText(MenuKit& kit) {
  std::array<char, 13> text{};
  const std::uint32_t* words = &kit.state().outside[outside_word::kResultsPassword];
  for (std::size_t i = 0; i < 12; ++i) text[i] = static_cast<char>(words[i / 4] >> (8 * (i % 4)));
  return runtimeText(kit.context().frame, std::string_view(text.data(), std::strlen(text.data())));
}

// 0x290750(fields, 0x1D6AC60) at the list's fade end: the run's course kind, car, best lap, total and the pad's class make the code; it is refused when a field is out of its range.
void makePassword(MenuKit& kit, const Run& run) {
  const RaceFacts& racef = kit.state().race;
  career::PasswordFields fields;
  fields.course_kind = static_cast<std::uint32_t>(run.kind);
  fields.car = kit.exeHalf(kCarValues + static_cast<std::uint32_t>(static_cast<std::int32_t>(kit.record().selected_car)) * kCarStride);
  fields.lap_time = static_cast<std::uint32_t>(race::bestLapCall(kit, 0x26F868));
  fields.total_time = racef.raceTime;
  const std::uint32_t padType = kit.pads().pad[0].controllerType;
  fields.pad_class = padType == 3 ? 1 : padType == 4 ? 2 : 0;
  race::helper(kit, 0x26F8B4, kHelperPassword, {kPasswordFields, kPasswordBuffer});
  career::PasswordTables tables;
  for (std::size_t i = 0; i < tables.alphabet.size(); ++i) tables.alphabet[i] = static_cast<std::uint8_t>(kit.exeByte(kPasswordAlphabet + static_cast<std::uint32_t>(i)));
  for (std::size_t i = 0; i < tables.key.size(); ++i) tables.key[i] = static_cast<std::uint8_t>(kit.exeByte(kPasswordKey + static_cast<std::uint32_t>(i)));
  passwordResult(kit) = 1;
  if (!career::password_fields_in_range(fields)) return;   // out of range: the game makes no code and draws nothing
  const auto made = career::encode_password(fields, tables, kit.context().services.random(kPasswordDraw));
  std::uint32_t* words = &kit.state().outside[outside_word::kResultsPassword];
  words[0] = words[1] = words[2] = 0;
  for (std::size_t i = 0; i < made.value.size(); ++i) words[i / 4] |= static_cast<std::uint32_t>(made.value[i]) << (8 * (i % 4));
  passwordResult(kit) = 0;
  // 0x2D5ED0(0x32CA58, the code) is the game's debug print (the C library's printf to its log, like the runner's "Course %c-%d"): it draws nothing and the walks leave it out (docs/formats/MENU_TRACE.md), so
  // there is no message to model (D1948 3, closed: it was read as the info line's text).
}

// The password's panel of the list (a finished run whose code was made): L1 and R1 held fold it open (the timer climbs to 0x1D), else it closes. Two rules grow out of the middle, the title and the code fade in.
void drawPasswordPanel(MenuKit& kit) {
  std::uint32_t& timer = kit.word(word::kTimer24);
  const bool bothHeld = (kit.pads().pad[0].held & 0x88) == 0x88;
  const std::int32_t step = bothHeld ? (asInt(timer) < 0x1D ? 1 : 0) : (0 < asInt(timer) ? -1 : 0);
  timer = static_cast<std::uint32_t>(asInt(timer) + step);
  const int half = f2i(kit.gauge(0x26F99C, asInt(timer), 0x1E, 0x118));
  kit.colourSave(0x26F9B8, 0, 0xF3);
  kit.colourFade(0x26F9E4, 0xF3, f2i(127.0f - kit.gauge(0x26F9CC, asInt(timer), 0x1E, 0x7F)) & 0xFF);
  const std::uint32_t c0 = kit.colour(0x26F9EC, 0xF3);
  gradientLine(kit, 0x26FA10, 0x140 - half, 0x13A, 0x140, 0x13A, 0, c0, 0xFFFFFF);
  const std::uint32_t c1 = kit.colour(0x26FA18, 0xF3);
  gradientLine(kit, 0x26FA3C, 0x140, 0x13A, half + 0x140, 0x13A, c1, 0, 0xFFFFFF);
  const std::uint32_t c2 = kit.colour(0x26FA44, 0xF3);
  gradientLine(kit, 0x26FA68, 0x140 - half, 0x14C, 0x140, 0x14C, 0, c2, 0xFFFFFF);
  const std::uint32_t c3 = kit.colour(0x26FA70, 0xF3);
  gradientLine(kit, 0x26FA94, 0x140, 0x14C, half + 0x140, 0x14C, c3, 0, 0xFFFFFF);
  kit.colourRestore(0x26FAA0, 0, 0xF3);
  const std::uint32_t title = u1b::bufferText(kit.context().frame, kTextPassword);
  const int titleWidth = kit.textWidth(0x26FAC4, 0x13, title);
  kit.textFaded(0x26FB08, 0x13, 0x140 - titleWidth / 2, 0x13E, title, 0xF8, f2i(127.0f - kit.gauge(0x26FAE0, asInt(timer), 0x1E, 0x7F)) & 0xFF);
  race::send(kit, 0x26FB2C, race::kSendPacket0 + 4 * 3);
  const std::uint32_t code = u1b::bufferText(kit.context().frame, kFormatPassword, {u1b::FormatArg::text(passwordText(kit))});
  const int codeWidth = kit.textWidth(0x26FB58, 0x10, code);
  kit.textFaded(0x26FB9C, 0x10, 0x140 - codeWidth / 2, 0x157, code, 0xFB, f2i(127.0f - kit.gauge(0x26FB74, asInt(timer), 0x1E, 0x7F)) & 0xFF);
  race::send(kit, 0x26FBB0, race::kSendPacket0 + 4 * 1);
}

// ---- State 0xB: the list ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The decision on NEXT (item 3, or item 2 of an unfinished run, which has no REPLAY): the history entry, the places in the two tables and the sector times kept in the record; a place sends the screen to the name entry.
void decideList(MenuKit& kit, const Run& run) {
  const RaceFacts& racef = kit.state().race;
  career::Record& record = kit.record();
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& totalPlace = kit.word(blockIndex(kPlaceWordTotal));
  std::uint32_t& lapPlace = kit.word(blockIndex(kPlaceWordLap));
  const std::uint32_t classWord = static_cast<std::uint32_t>(run.timeClass);
  totalPlace = lapPlace = static_cast<std::uint32_t>(kNoPlace);
  if (run.finished) {
    const int total = career::timeAttackPlaceOf(record, run.timeClass, static_cast<int>(run.kind), career::TimeAttackTable::BestTotal, asInt(racef.raceTime));
    if (total != career::kNoTimeAttackPlace) {
      state = kStateName;
      sub = 0;
      totalPlace = static_cast<std::uint32_t>(total);
    }
    const std::int32_t best = race::bestLapCall(kit, 0x26FD10);
    race::pushHistory(kit, 0x26FD24, race::kHistoryKindTimeAttack, classWord, total != career::kNoTimeAttackPlace ? static_cast<std::uint32_t>(total) : career::kTimeAttackPlaces, static_cast<std::uint32_t>(best));
    const int lap = career::timeAttackPlaceOf(record, run.timeClass, static_cast<int>(run.kind), career::TimeAttackTable::BestLap, race::bestLapCall(kit, 0x26FD2C));
    if (lap != career::kNoTimeAttackPlace) {
      state = kStateName;
      sub = 0;
      lapPlace = static_cast<std::uint32_t>(lap);
    }
    record.time_attack[static_cast<std::size_t>(run.timeClass)].lap_sectors[run.kind] = racef.sectorsRun;   // the race's best-lap sections (seeded from the record, replaced by a lap at or under the best lap)
  } else {
    race::pushHistory(kit, 0x26FE14, race::kHistoryKindTimeAttack, classWord, career::kTimeAttackPlaces, 0);
  }
  if (asInt(totalPlace) == kNoPlace && asInt(lapPlace) == kNoPlace) {
    sub = 0;
    state = kStateChoice;
  }
}

int stepList(MenuKit& kit, const Run& run) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  int result = kResultStay;
  kit.word(word::kTextId) = run.finished ? (selV - 1u > 1u ? 0x17u : selV + 0x18u) : (selV == 1 ? 0x19u : 0x18u);
  if (sub == 0) {
    const int fade = kit.fadeInStep(0x26F7E8);
    if (fade == 1) {
      sub = 1;
      if (run.finished) makePassword(kit, run);
    } else if (fade == 2) {
      selV = 0;
      kit.word(word::kTimer24) = 0;
      kit.word(word::kSelH) = 0;
    }
  }
  if (sub == 1) {
    if (kit.listNav(0x26F918, run.finished ? 4 : 3, 0, 0, 0)) kit.word(word::kCounter) = 0;
    if (run.finished && passwordResult(kit) == 0) drawPasswordPanel(kit);
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(0x26FBDC, 0) != 0)) {
    if (selV == 2 && run.finished) {   // NEXT after a finished run's REPLAY item: leave through the fade
      if (!kit.fadeOutStep(0x26FC10)) {
        sub = selV;
      } else {
        sub = 0;
        result = kResultReplay;
      }
    } else if (selV == 3 || (!run.finished && selV == 2)) {
      decideList(kit, run);
    }
  }
  return result;
}

// ---- State 0xC: the name entry of a new record ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
// The name is taken: the rivals a total record beats, the awards and the entries in the two tables.
void takeRecord(MenuKit& kit, const Run& run) {
  const RaceFacts& racef = kit.state().race;
  career::Record& record = kit.record();
  const std::size_t timeClass = static_cast<std::size_t>(run.timeClass);
  const int kind = static_cast<int>(run.kind);
  const std::int32_t total = asInt(racef.raceTime);
  if (total < asInt(record.time_attack[timeClass].best_total[run.kind][0].value)) {
    record.ta_total_beaten[timeClass][run.kind] = 1;
    if (run.timeClass < 2 && racef.direction == 0) {   // a rival's course beaten: its state rises, and at "available" the count and the mode list's second mode follow
      for (std::size_t i = 0; i < career::kRivalCount; ++i) {
        if (!career::beatRivalCourse(record, run.timeClass, i, racef.course)) continue;
        race::raiseAward(kit, 0x2700A8, 0xF, run.timeClass, static_cast<std::int32_t>(i), 0);
        race::takePoints(kit, 0x2700B0, 2);
        if (career::openRivalChallenge(record, i)) race::raiseAward(kit, 0x2700F4, 0x29, static_cast<std::int32_t>(i), 0, 0);
      }
    }
  }
  const int totalPlace = career::timeAttackPlaceOf(record, run.timeClass, kind, career::TimeAttackTable::BestTotal, total);
  if (totalPlace != career::kNoTimeAttackPlace) {
    race::raiseAward(kit, 0x2701B8, 0xE, run.timeClass, totalPlace, kind);
    career::insertTimeAttackRun(record, run.timeClass, kind, career::TimeAttackTable::BestTotal, totalPlace, total);
  }
  const std::int32_t best = race::bestLapCall(kit, 0x2702B0);
  const int lapPlace = career::timeAttackPlaceOf(record, run.timeClass, kind, career::TimeAttackTable::BestLap, best);
  if (lapPlace != career::kNoTimeAttackPlace) {
    race::raiseAward(kit, 0x27035C, 0xD, run.timeClass, lapPlace, kind);
    career::insertTimeAttackRun(record, run.timeClass, kind, career::TimeAttackTable::BestLap, lapPlace, best);
  }
}

void stepName(MenuKit& kit, const Run& run) {
  if (!kit::ext::results::stepNameEntry(kit, 0x1C, {0x26FE50, 0x26FE90, 0x26FEE0, 0x26FF4C})) return;
  kit.word(word::kSelV) = 0;
  kit.word(word::kSubMode) = 0;
  kit.word(word::kState) = kStateChoice;
  takeRecord(kit, run);
}

// ---- State 0xD: the choice and the tables ------------------------------------------------------------------------------------------------------------------------------------------------------------------------
int stepChoice(MenuKit& kit) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& textId = kit.word(word::kTextId);
  std::uint32_t& timer = kit.word(word::kTimer18);
  int result = kResultStay;
  if (sub == 0) {
    timer = 1;
    selV = 2;
    kit.word(word::kSelH) = 0;
    sub = timer;
  }
  if (0 < asInt(timer)) textId = selV == 0 ? 0x1Du : selV + 0x1F;
  if (sub == 1) {
    if (kit.listNav(0x2704B8, 3, 0, 0, 0)) kit.word(word::kCounter) = 0;
    if (kit.listNav(0x2704D4, 2, 1, 0, 10)) {   // the tables' tab: laps or totals
      timer = static_cast<std::uint32_t>(-0x78);
      textId = kit.word(word::kSelH) + 0x1E;
    }
    timer += 1;
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(0x27051C, 0) != 0)) {
    if (!kit.fadeOutStep(0x27052C)) {
      sub = 2;
    } else {
      sub = 0;
      race::raiseAward(kit, 0x270548, 0x10, 0, 0, 0);
      if (selV == 0) {
        state = kStateList;
        result = kResultRetry;
      } else if (selV == 1) {
        result = kResultLeave;
        state = kStateLeave;
      } else {
        state = kStateConfirm;
      }
    }
  }
  return result;
}

// ---- State 0xF: the YES / NO confirm ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
int stepConfirm(MenuKit& kit) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& textId = kit.word(word::kTextId);
  std::uint32_t& counter = kit.word(word::kCounter);
  int result = kResultStay;
  if (sub == 0) {
    const int fade = kit.fadeInStep(0x2705A8);
    if (fade == 1) {
      sub = 1;
    } else if (fade == 2) {
      selV = 0;
      textId = 0x22;
      counter = 0;
    }
  }
  if (sub == 1) {
    const bool moved = kit.listNav(0x270608, 2, 0, 0, 0);
    if (moved) counter = 0;
    if (moved || counter == 0x78) textId = selV + 0x23;
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(0x270658, 0) != 0)) {
    if (!kit.fadeOutStep(0x270668)) {
      sub = 2;
    } else {
      kit.word(blockIndex(kLeaveWord)) = selV == 0 ? 2 : 0;
      kit.word(word::kState) = 0x10;
      result = kResultLeave;
      selV = 0;
      sub = 0;
    }
  }
  return result;
}

}  // namespace

MenuResult stepResultsTimeAttack(MenuKit& kit, std::size_t row) {
  (void)row;
  const Run run = runOf(kit);
  int result = kResultStay;
  switch (kit.word(word::kState)) {
    case kStateName: stepName(kit, run); break;
    case kStateList: result = stepList(kit, run); break;
    case kStateChoice: result = stepChoice(kit); break;
    case kStateConfirm: result = stepConfirm(kit); break;
    default: break;   // the leave (0xE) and the states after: the page alone
  }
  drawPage(kit);
  MenuResult out;
  out.kind = result == kResultStay ? MenuResultKind::Stay : MenuResultKind::Exit;
  out.code = static_cast<std::uint32_t>(result);
  return out;
}

}  // namespace kamata::ui::menu
