#include "ui/menu/screens/results_eat_it/results_eat_it.h"

#include <algorithm>
#include <array>

#include "career/rules/awards.h"
#include "career/rules/challenge_win.h"
#include "career/rules/history.h"
#include "core/convert.h"
#include "ui/menu/kit/ext/award_scene.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/results_bank.h"
#include "ui/menu/kit/ext/results_history.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/results_free_run/results_free_run.h"
#include "ui/menu/screens/results_gp_round/results_gp_round.h"

namespace kamata::ui::menu {

namespace u1b = kit::ext::u1b;
namespace race = kit::ext::race;
namespace runner = kit::ext::runner;
namespace award = kit::ext::award;

namespace {

constexpr std::uint32_t kStateList = 0xB, kStateLoad = 0xC, kStateScene = 0xD, kStateRetire = 0xE, kStateConfirm = 0xF, kStateLeave = 0x10;
constexpr std::uint32_t kRectResults = 0x1D6AC70;
constexpr std::uint32_t kLetterAdvance = 0x309130, kCourseLengths = 0x30527E, kHistoryCars = 0x304A48;
constexpr int kResultStay = 1, kResultRetry = 2, kResultNext = 3, kResultLeave = 4;
constexpr std::int32_t kResultsTrack = 0x15;   // the results' music
// The scene: the award model 9 (resource entry 0x292 and its chain), the awards' environment map 0x2EC, the table of six floats at 0x3336F4 (the camera's distance, one degree, the rate, pi, two pi, the scale).
constexpr std::int32_t kTrophyModel = 9, kAwardModelFirst = 0x280, kAwardsMap = 0x2EC;
constexpr std::uint32_t kSceneTable = 0x3336F4;

std::int32_t f2i(float v) { return core::softFloatToInt32(v); }

using core::consoleQuotient;   // the console's divide (core/convert.h)

// State 0xD's scene (`0x272620`'s last part): the fade from black while the page's counter is under 90 (by the scene's own counter `0x1E30818`, as the game computes it), the trophy turning (t degrees over its
// rate, the counter stepped first) under a camera that rises over the first 120 ticks. Not `award::drawPageTail`: this page has no box, reads the rise before its fade, and its fade is the game's quirk (shown
// while the page's counter `kCounter` is under 90, at an alpha from the scene's counter), which `award::drawFade` (one counter for both) does not make.
void drawWinnerScene(MenuKit& kit) {
  std::uint32_t& timer = kit.word(word::kTimer18);
  const float rise = kit.gauge(0x272E64, 0x78 - static_cast<int>(timer), 0xF0, 0x96);
  if (static_cast<std::int32_t>(kit.word(word::kCounter)) < 0x5A) race::helper(kit, 0x272EAC, 0x21E968, {0, 0, 0, static_cast<std::uint32_t>((0x5A - static_cast<std::int32_t>(timer)) * 0x7F / 0x5A)});
  timer += 1;
  const award::SceneLook look{kSceneTable, kTrophyModel, 0.0f};
  award::drawScene(kit, look, rise, award::turnOf(kit, look, static_cast<int>(timer)), 0x272F84, 0x272FF4);
}

// The place in 3D letters: "Retire" when the place is the unfinished race's or the laps are not all run; otherwise the number (a first place draws it alone first) and its suffix.
void drawPlaceLetters(MenuKit& kit, const RaceFacts& racef, std::int32_t place, bool allLapsRun) {
  if (place == static_cast<std::int32_t>(racef.position) || !allLapsRun) {
    letters3d(kit, 0x272A54, u1b::bufferText(kit.context().frame, 0x333F78), 0xB300, 368.0f, 131.0f, kit.exeReal(0x3336D8), false);
  } else {
    const std::uint32_t number = u1b::bufferText(kit.context().frame, 0x334068);
    const auto advance = [&]() { return static_cast<float>(f2i(kit.exeReal(kLetterAdvance + (kit.exeByte(0x334068) - 0x20u) * 4))); };   // the number text's first character
    if (place == 0) letters3d(kit, 0x272AD0, number, 0xB000, advance() * kit.exeReal(0x3336DC) + 360.0f, 131.0f, kit.exeReal(0x3336E0), false);
    const std::uint32_t suffix = u1b::bufferText(kit.context().frame, place == 0 ? 0x334070 : 0x334078);
    letters3d(kit, 0x272B50, suffix, 0xB300, advance() * kit.exeReal(0x3336E4) + 360.0f, 131.0f, kit.exeReal(0x3336E8), false);
  }
}

// The list page (state 0xB): the two rules, the heading, the place in letters, the total and the three laps.
void drawListPage(MenuKit& kit, const RaceFacts& racef) {
  const std::int32_t place = static_cast<std::int32_t>(racef.finishPosition);
  const std::int32_t modeLaps = static_cast<std::int32_t>(racef.modeSub) - 1;
  const std::int32_t lapCount = static_cast<std::int32_t>(racef.lapCount);
  {
    const std::uint32_t a = kit.colour(0x272908, 0xF3), b = kit.colour(0x272914, 0xF3);
    gradientLine(kit, 0x272938, 200, 0x62, 600, 0x62, a, b, 0xFFFFFF);
  }
  {
    const std::uint32_t a = kit.colour(0x272940, 0xF3), b = kit.colour(0x27294C, 0xF3);
    gradientLine(kit, 0x272970, 200, 0x88, 600, 0x88, a, b, 0xFFFFFF);
  }
  kit.text(0x272998, 0x11, 0x109, 0x78, exeText(0x333F70), kit.colour(0x272980, 0xFB));
  race::send(kit, 0x2729B8, race::kSendPacket0 + 4 * 3);
  drawPlaceLetters(kit, racef, place, modeLaps >= lapCount);
  const std::int32_t length = static_cast<std::int16_t>(kit.exeHalf(kCourseLengths + racef.course * 0x24));
  std::uint32_t total;
  if (lapCount == modeLaps) {
    const std::int32_t seconds = static_cast<std::int32_t>(racef.raceTime) / 1000;
    const float speed = consoleQuotient(static_cast<float>(lapCount * length) * kit.exeReal(0x3336EC), static_cast<float>(racef.raceTime)) / 5280.0f;
    total = u1b::bufferText(kit.context().frame, 0x32CC00, {u1b::FormatArg::number(seconds / 0x3C), u1b::FormatArg::number(seconds % 0x3C), u1b::FormatArg::number(static_cast<std::int32_t>(racef.raceTime) % 1000), u1b::FormatArg::real(speed)});
  } else {
    total = u1b::bufferText(kit.context().frame, 0x32CC30);
  }
  kit.text(0x272C88, 0x12, 0xF6, 0xE2, total, kit.colour(0x272C68, 0xF3));
  for (std::int32_t i = 0; i < 3; ++i) {
    std::uint32_t row;
    if (i < modeLaps) {
      const std::int32_t time = static_cast<std::int32_t>(racef.lapTimes[static_cast<std::size_t>(i)]);
      const std::int32_t seconds = time / 1000;
      const float speed = consoleQuotient(static_cast<float>(length) * kit.exeReal(0x3336F0), static_cast<float>(time)) / 5280.0f;
      row = u1b::bufferText(kit.context().frame, 0x32CC58, {u1b::FormatArg::number(i + 1), u1b::FormatArg::number(seconds / 0x3C), u1b::FormatArg::number(seconds % 0x3C), u1b::FormatArg::number(time % 1000), u1b::FormatArg::real(speed)});
    } else {
      row = u1b::bufferText(kit.context().frame, 0x32CC88, {u1b::FormatArg::number(i + 1)});
    }
    kit.text(0x272DD0, 0x12, 0xF3, i * 0xF + 0xA6, row, kit.colour(0x272DB4, 0xF3));
    race::send(kit, 0x272DEC, race::kSendPacket0 + 4 * 3);
  }
}

// 0x272620: the page.
void drawPage(MenuKit& kit) {
  const RaceFacts& racef = kit.state().race;
  const std::uint32_t state = kit.word(word::kState);
  const std::int32_t place = static_cast<std::int32_t>(racef.finishPosition);

  // The two lists: ids and the labels the game copies into ten-byte slots of its stack (an untouched slot is empty).
  std::array<std::int32_t, 4> ids = {0, -1, -1, -1};
  std::array<std::uint32_t, 4> texts = {stackSlotText(kExeTextEmpty, 0), stackSlotText(kExeTextEmpty, 10), stackSlotText(kExeTextEmpty, 20), stackSlotText(kExeTextEmpty, 30)};
  if (state == kStateScene) {
    texts[0] = stackSlotText(0x333FB8, 0);
  } else if (state == kStateList || state == kStateLoad) {
    texts[0] = stackSlotText(0x334040, 0);
    if (racef.modeSub == 4) {
      texts[2] = stackSlotText(0x333FC0, 20);
      ids[2] = 1;
    }
  } else if (state == kStateRetire) {
    texts[0] = stackSlotText(0x333F60, 0);
    texts[3] = stackSlotText(0x334060, 30);
    ids[3] = 1;
  }
  kit.infoLine(0x2727B0, kit.word(word::kTextId));
  kit.picture();
  classBox(kit, 0x10, 0x2727C8);
  if (state == kStateConfirm) {
    confirmBox(kit, 0x2727E0);
    if (racef.padsHeld == 1) kit.fill(0x27306C, kRectResults, 0, 0, 0x280, 0x1C0, 0x80000000u, 0xFFFFFF, 0);
    return;
  }
  choiceList(kit, ids, texts);
  if (place == 0 && state == kStateScene) {   // the box through a fading colour
    kit.colourSave(0x272814, 0, 0xFB);
    const float shown = kit.gaugeEased(0x272830, static_cast<std::int32_t>(kit.word(word::kTimer18)) - 0xD2, 0x3C, 300, 0x168, 0x7F);
    kit.colourFade(0x272850, 0xFB, static_cast<std::int8_t>(f2i(127.0f - shown) & 0xFF));
    const std::uint32_t boxColour = kit.colour(0x272858, 0xFB);
    race::helper(kit, 0x272874, 0x252CC0, {0x10C, 0xA8, 0xBE, 0, 0, boxColour});
    kit.colourRestore(0x272880, 0, 0xFB);
    race::send(kit, 0x2728E0, race::kSendPacket0);
  } else if (state == kStateRetire) {
    race::helper(kit, 0x2728C0, 0x252CC0, {0x10B, 0x11A, 0xBE, 0, 0, kit.colour(0x2728A4, 0xFB)});
    race::send(kit, 0x2728E0, race::kSendPacket0);
  }
  if (state == kStateList) drawListPage(kit, racef);
  if (state == kStateScene) drawWinnerScene(kit);
  else resultsBackdrop(kit, static_cast<std::int32_t>(racef.course));
  if (racef.padsHeld == 1) kit.fill(0x27306C, kRectResults, 0, 0, 0x280, 0x1C0, 0x80000000u, 0xFFFFFF, 0);
}

// The history entry of a retired run (`0x28B990(5, 0, 1, best lap)`) with the award `0x251240(0x19, 0, 0, 0)`.
void pushRetired(MenuKit& kit, Site historySite, std::uint32_t detail) {
  const RaceFacts& racef = kit.state().race;
  career::Record& record = kit.record();
  race::helper(kit, historySite, 0x28B990, {5, 0, 1, detail});
  career::HistoryPush push;
  push.mode_kind = 5;
  push.mode_code = 0;
  push.result = 1;
  push.detail = detail;
  push.car = static_cast<std::uint8_t>(kit.exeHalf(kHistoryCars + static_cast<std::uint32_t>(static_cast<std::int32_t>(record.selected_car)) * 12));
  push.course = static_cast<std::uint8_t>(racef.course);
  push.direction = static_cast<std::uint8_t>(racef.direction);
  push.time_word = career::history_time_word(kit.state().outside[outside_word::kRaceMode], racef.modeSub, 0, racef.raceTime);
  career::push_history(record, push);
  race::helper(kit, 0x273624, 0x251240, {0x19, 0, 0, 0});
  career::raise_award(record, 0x19, 0, 0, 0);
}

// State 0xB's NEXT of a finished race: the mode's records (the total when lower; the best lap, asked of `0x27FC88` before the compare and again before the store).
void storeBests(MenuKit& kit) {
  const RaceFacts& racef = kit.state().race;
  career::Record& record = kit.record();
  if (static_cast<std::int32_t>(racef.raceTime) < static_cast<std::int32_t>(record.mode5_best_total)) record.mode5_best_total = racef.raceTime;
  const std::int32_t best = race::bestLapCall(kit, 0x273244);
  if (best < static_cast<std::int32_t>(record.mode5_best_lap)) {
    race::helper(kit, 0x27325C, 0x27FC88, {});
    record.mode5_best_lap = static_cast<std::uint32_t>(best);
  }
}

// State 0xC: the scene's loads, one step a tick over the step word `0x334080`, on black: the trophy (award model 9, entry 0x292, and its chain; the loader's two addresses and the relocation `0x2224E8` and the
// lights are host values and library calls), the awards' environment map 0x2EC (its registration `0x22C440` is a library call) and the results' voice bank; then the scene (state 0xD).
void stepSceneLoad(MenuKit& kit) {
  std::uint32_t& step = kit.state().outside[outside_word::kEatItSceneLoad];
  race::helper(kit, 0x2732E4, 0x21E968, {0, 0, 0, 0x80});
  if (step == 0) {
    step = 1;
  } else if (step == 1) {
    if (resourceLoad(kit, 0x273348, kAwardModelFirst + 2 * kTrophyModel, 2, 1) == 1) step = 2;
  } else if (step == 2) {
    if (resourceLoad(kit, 0x2733D4, kAwardsMap, 1, 1) == 1) {
      kit.word(word::kTimer18) = 0;
      step = 3;
    }
  } else if (step == 3 && kit::ext::bank::resultsBankLoad(kit) == 1) {
    kit.word(word::kState) = kStateScene;
    step = 0;
    kit.word(word::kSubMode) = 0;
    kit.word(word::kCounter) = 0;
  }
  kit.word(word::kTextId) = 10;
}

// State 0xD: the trophy's page (OK). Its fade in records the win (the history entry `0x28B990(5, 0, 0, best lap)`, the awards 0x18 and 0x31 around the career's gains) and starts the results' music, the cue 0x2C1
// at its start; OK goes on to the confirm (0xF) with the voice bank released and the music's ramp.
void stepScene(MenuKit& kit) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  if (sub == 0) {
    const int fade = kit.fadeInStep(0x273474);
    if (fade == 1) {
      const std::int32_t best = race::bestLapCall(kit, 0x27349C);
      race::pushHistory(kit, 0x2734B0, 5, 0, 0, static_cast<std::uint32_t>(best));
      race::raiseAward(kit, 0x2734C4, 0x18, 0, 0, 0);
      career::recordEatItWin(kit.record());
      race::raiseAward(kit, 0x273508, 0x31, 0, 0, 0);
      sub = 1;
      if (kit.sound(0x273510, SoundFn::MusicQuery, {}) != kResultsTrack) kit.sound(0x273524, SoundFn::MusicStart, {kResultsTrack, 0});
    } else if (fade == 2) {
      kit.sound(0x27353C, SoundFn::SoundStart, {0x2C1, 0xFFFF, 3});
      kit.word(word::kSelV) = 0;
      kit.word(word::kSelH) = 0;
    }
  }
  if (sub == 1 && kit.listConfirm(0x273560, 0) != 0) {
    sub = 0;
    kit.word(word::kState) = kStateConfirm;
    kit.sound(0x273574, SoundFn::Fn2A0898, {});
    kit::ext::bank::resultsBankRelease(kit, 0x27357C);
    race::helper(kit, 0x273588, 0x299418, {2, 0x78});
  }
}

// State 0xB: the result list (OK, and NEXT of a finished race). Returns the results' answer.
int stepList(MenuKit& kit) {
  const RaceFacts& racef = kit.state().race;
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& textId = kit.word(word::kTextId);
  if (sub == 0) {
    const int fade = kit.fadeInStep(0x273114);
    if (fade == 1) {
      sub = 1;
    } else if (fade == 2) {
      selV = 0;
      textId = 6;
      kit.word(word::kSelH) = 0;
    }
  }
  if (sub == 1 && racef.modeSub == 4 && kit.listNav(0x273188, 2, 0, 0, 0)) {   // the list moves only where the second choice exists (the race word is 4)
    counter = 0;
    textId = selV + 6;
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(0x2731C4, 0) != 0)) {
    if (!kit.fadeOutStep(0x2731D4)) {
      sub = 2;
      return kResultStay;
    }
    if (selV == 1 && racef.modeSub == 4) {   // the second choice of a finished race: the next one
      sub = 0;
      return kResultNext;
    }
    if (selV != 1 && racef.modeSub == 4) storeBests(kit);
    sub = 0;
    if (racef.finishPosition == 0 && racef.modeSub == 4) {
      state = kStateLoad;
    } else {
      race::helper(kit, 0x2732A4, 0x21E968, {0, 0, 0, 0x80});   // the fade's colour
      textId = 0xE;
      state = kStateRetire;
    }
  }
  return kResultStay;
}

// State 0xE: the retired run's page (the history entry and award on its fade in). Returns the results' answer.
int stepRetire(MenuKit& kit) {
  const RaceFacts& racef = kit.state().race;
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& textId = kit.word(word::kTextId);
  int result = kResultStay;
  if (sub == 0) {
    const int fade = kit.fadeInStep(0x2735A8);
    if (fade == 1) {
      if (racef.modeSub == 4) {
        race::helper(kit, 0x2735E4, 0x27FC88, {});
        pushRetired(kit, 0x2735F8, 0);
      } else {
        pushRetired(kit, 0x273610, 0);
      }
      sub = 1;
    } else if (fade == 2) {
      selV = 1;
      textId = 0xE;
      kit.word(word::kSelH) = 0;
    }
  }
  if (sub == 1 && kit.listNav(0x27366C, 2, 0, 0, 0)) {
    counter = 0;
    textId = selV + 0xF;
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(0x2736A8, 0) != 0)) {
    if (!kit.fadeOutStep(0x2736B8)) {
      sub = 2;
    } else {
      if (selV == 0) {
        result = kResultRetry;
      } else if (selV == 1) {
        state = kStateConfirm;
      }
      sub = 0;
    }
  }
  return result;
}

// State 0xF: the confirm question. Returns the results' answer.
int stepConfirm(MenuKit& kit) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& textId = kit.word(word::kTextId);
  int result = kResultStay;
  if (sub == 0) {
    const int fade = kit.fadeInStep(0x273708);
    if (fade == 1) {
      sub = 1;
    } else if (fade == 2) {
      selV = 0;
      textId = 0x12;
      counter = 0;
    }
  }
  if (sub == 1) {
    const bool moved = kit.listNav(0x273768, 2, 0, 0, 0);
    if (moved || counter == 0x78) {
      if (moved) counter = 0;
      textId = selV + 0x13;
    }
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(0x2737B8, 0) != 0)) {
    if (!kit.fadeOutStep(0x2737C8)) {
      sub = 2;
    } else {
      race::helper(kit, 0x2737D8, 0x2A13A0, {});
      race::helper(kit, 0x2737E4, 0x299438, {2, 1});
      kit.word(blockIndex(0x1E30870)) = selV == 0 ? 2 : 0;
      state = kStateLeave;
      result = kResultLeave;
      selV = 0;
      sub = 0;
    }
  }
  return result;
}

}  // namespace

MenuResult stepResultsEatIt(MenuKit& kit, std::size_t row) {
  (void)row;
  int result = kResultStay;

  switch (kit.word(word::kState)) {
    case kStateList:
      result = stepList(kit);
      break;
    case kStateRetire:
      result = stepRetire(kit);
      break;
    case kStateConfirm:
      result = stepConfirm(kit);
      break;
    case kStateLoad:
      stepSceneLoad(kit);
      break;
    case kStateScene:
      stepScene(kit);
      break;
    default:
      return MenuResult{};
  }
  drawPage(kit);
  MenuResult out;
  out.kind = result == kResultStay ? MenuResultKind::Stay : MenuResultKind::Exit;
  out.code = static_cast<std::uint32_t>(result);
  return out;
}

}  // namespace kamata::ui::menu
