#include "ui/menu/screens/results_gp_standings/results_gp_standings.h"

#include <algorithm>

#include "career/rules/awards.h"
#include "career/rules/gp_class_clear.h"
#include "career/rules/history.h"
#include "core/convert.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/results_bank.h"
#include "ui/menu/kit/ext/results_history.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/screens/results_gp_round/results_gp_round.h"
#include "ui/menu/screens/results_gp_standings/standings_page.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace race = kit::ext::race;
namespace bank = kit::ext::bank;
namespace runner = kit::ext::runner;

namespace {

constexpr std::uint32_t kStateResult = 0xB, kStateQuitAsk = 0xC, kStateLeave = 0xD, kStateStandings = 0xE, kStatePoints = 0xF, kStateSaveAsk = 0x10, kStateRoundsDone = 0x11;
constexpr std::uint32_t kRoundLimits = 0x3054B8, kHistoryCars = 0x304A48;
constexpr std::uint32_t kRectResults = 0x1D6AC70;   // the results' fills use a rectangle in the game's data (not a stack address)
constexpr int kResultStay = 1, kResultRetry = 2, kResultReplay = 3, kResultLeave = 4, kResultNext = 5;
constexpr Site kSiteReplayFade = 0x26C3F8;
constexpr std::int32_t kStandingsTrack = 0x15;   // the standings' music
constexpr std::uint32_t kNoSuchState = 16, kNoSuchClass = 17;   // the reasons an `Unported` tick names (12 and 13, REPLAY of a finished race and the Grand Prix over, are ported)

std::int32_t f2i(float v) { return core::softFloatToInt32(v); }

// The words of the page, by name: the menu block's.
struct Words {
  std::uint32_t& state;
  std::uint32_t& timer18;
  std::uint32_t& counter;
  std::uint32_t& timer20;
  std::uint32_t& timer24;
  std::uint32_t& sub;
  std::uint32_t& selH;
  std::uint32_t& selV;
  std::uint32_t& textId;
};

// What the states read of the round just raced: the laps, the place, the round, the class, the chances left and the round's place limit.
struct Round {
  std::int32_t modeLaps;
  std::int32_t lapCount;
  bool finished;
  std::int32_t place;
  std::int32_t round;
  std::int32_t classWord;
  std::int32_t chances;
  std::int32_t limit;
};

// A state's tick: the result word, or the reason a branch not walked was reached (nothing proved there).
struct Step {
  int result = kResultStay;
  std::uint32_t notWalked = 0;
};

// The ramps of the sound levels the results move (`0x299418` fade, `0x299438` raise: helper calls of the race side, not compared by the walks' rows).
void rampFade(MenuKit& kit, Site site, int ramp, int frames) { race::helper(kit, site, 0x299418, {static_cast<std::uint32_t>(ramp), static_cast<std::uint32_t>(frames)}); }
void rampRaise(MenuKit& kit, Site site, int ramp, int frames) { race::helper(kit, site, 0x299438, {static_cast<std::uint32_t>(ramp), static_cast<std::uint32_t>(frames)}); }

// 0x27FC88: the best lap of the race (the smallest of its laps' times, 599999 at most). A helper the oracle logs as kind V; the caller makes the helper call.
std::int32_t bestLap(const RaceFacts& race) {
  std::int32_t best = 599999;
  const std::int32_t laps = std::min<std::int32_t>(static_cast<std::int32_t>(race.modeSub) - 1, static_cast<std::int32_t>(race.lapTimes.size()));   // the host lends the count: never past the block
  for (std::int32_t i = 0; i < laps; ++i) best = std::min(best, static_cast<std::int32_t>(race.lapTimes[static_cast<std::size_t>(i)]));
  return best;
}

// The history entry the results push (`0x28B990` with the round's place); the fourth argument is the register's stale value in the game's three-argument calls (the trace shows 0 in round 0 and the round after: it holds the round).
void pushHistory(MenuKit& kit, Site site, std::int32_t place, std::uint32_t detail) {
  career::Record& record = kit.record();
  const std::int32_t combined = record.difficulty * 5 + static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A));
  race::helper(kit, site, 0x28B990, {0, static_cast<std::uint32_t>(combined), static_cast<std::uint32_t>(place), detail});
  career::HistoryPush push;
  push.mode_kind = 0;
  push.mode_code = static_cast<std::uint8_t>(combined);
  push.result = static_cast<std::uint8_t>(place);
  push.detail = detail;
  push.car = static_cast<std::uint8_t>(kit.exeHalf(kHistoryCars + static_cast<std::uint32_t>(static_cast<std::int32_t>(record.selected_car)) * 12));
  push.course = static_cast<std::uint8_t>(kit.state().race.course);
  push.direction = static_cast<std::uint8_t>(kit.state().race.direction);
  push.time_word = career::history_time_word(kit.state().outside[outside_word::kRaceMode], kit.state().race.modeSub, 0, kit.state().race.raceTime);
  career::push_history(record, push);
}

// The last round of a class passed (`0x26C030`'s decision on NEXT, `career/rules/gp_class_clear`): the win, its award, the car of a first win, and, for the class that is the career's progress, the courses it opens,
// their awards, the chances the places are worth and the progress that moves on. The places are the four halfwords `0x1E2D150` on (the last was just stored).
void completeClass(MenuKit& kit, std::int32_t classWord) {
  career::Record& record = kit.record();
  career::RoundPlaces places{};
  for (std::size_t i = 0; i < places.size(); ++i) places[i] = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D150 + static_cast<std::uint32_t>(i) * 2));
  const bool retried = runner::prefixHalf(kit, 0x1E2D142) != 0;
  const std::int32_t difficulty = record.difficulty;
  career::recordClassWin(record, classWord, places, retried);
  if (classWord == 5) race::raiseAward(kit, 0x26C6AC, 8, 0, 0, 0);
  else race::raiseAward(kit, 0x26C6D4, 7, classWord != 0 ? 1 : 0, difficulty * 5 + classWord, 0);
  const career::NewCar car = career::claimNewCar(record, classWord);
  if (car == career::NewCar::Fourth) race::raiseAward(kit, 0x26C7A0, 0x33, 0, 0, 0);
  else if (car == career::NewCar::Standard) race::raiseAward(kit, 0x26C778, 0x32, 0, 0, 0);
  if (classWord != record.gp_progress) return;
  if (classWord == 0) {
    race::raiseAward(kit, 0x26C7E0, 0x1C, difficulty * 5 + 1, 0, 0);
    race::raiseAward(kit, 0x26C7F4, 0x1D, 0, 0, 0);
    race::raiseAward(kit, 0x26C808, 0x36, 0, 0, 0);
  } else {
    career::unlockCoursesOfClass(record, classWord);
    if (classWord < 4) {
      race::raiseAward(kit, 0x26C8DC, classWord * 2 + 0x1D, difficulty * 5 + classWord + 1, 0, 0);
      race::raiseAward(kit, 0x26C8F8, classWord * 2 + 0x1E, 0, 0, 0);
    } else if (classWord == 4) {
      race::raiseAward(kit, 0x26C920, 0x25, 0, 0, 0);
      race::raiseAward(kit, 0x26C934, 0x26, 0, 0, 0);
      race::raiseAward(kit, 0x26C948, 0x27, 0, 0, 0);
      if (difficulty == 2) race::raiseAward(kit, 0x26C970, 0x28, 0, 0, 0);
    }
  }
  const career::ChanceBonus chances = career::chancesOfClass(classWord, places, retried);
  const Site firstSite = classWord == 2 ? 0x26CA5C : classWord == 4 ? 0x26CA78 : classWord == 5 ? 0x26CA94 : 0x26C9D8;
  race::takePoints(kit, firstSite, chances.first);
  if (chances.has_second) race::takePoints(kit, 0x26CA14, chances.second);
  career::advanceProgress(record);
}

// State 0xB, sub 0: the fade in; at its end the round's records (class 0 keeps them by round, the other classes by the course's kind: the course and 7 for a reverse run).
void listFadeIn(MenuKit& kit, Words& w, const Round& r) {
  const RaceFacts& racef = kit.state().race;
  const int fade = kit.fadeInStep(0x26C1AC);
  if (fade == 1) {
    w.counter = 0x14;
    w.sub = 1;
    const bool byRound = r.classWord == 0;
    career::LapAndTotal& best = byRound ? kit.record().gp_round_best[static_cast<std::size_t>(r.round)] : kit.record().gp_course_best[static_cast<std::size_t>(racef.direction * 7 + racef.course) % career::kCourseKinds];
    if (static_cast<std::int32_t>(racef.raceTime) < static_cast<std::int32_t>(best.best_total)) best.best_total = racef.raceTime;
    race::helper(kit, byRound ? 0x26C220 : 0x26C284, 0x27FC88, {});
    if (bestLap(racef) < static_cast<std::int32_t>(best.best_lap)) {
      race::helper(kit, byRound ? 0x26C238 : 0x26C29C, 0x27FC88, {});
      best.best_lap = static_cast<std::uint32_t>(bestLap(racef));
    }
  } else if (fade == 2) {
    w.selV = 0;
    w.timer20 = 0;
    w.selH = 0;
  }
}

// State 0xB, a decision faded out on NEXT or RETRY: RETRY of a round the player did not pass (K8 H4, walk W9c: the retry flag 0x1E2D142, a chance spent, the history entry with the round as its fourth argument:
// `a3` holds it at 0x26C588); NEXT stores the place and enters the next round, or, after the class's last round, completes the class and opens the standings (state 0xE).
int listNextOrRetry(MenuKit& kit, Words& w, const Round& r) {
  if (r.limit < r.place + 1) {
    runner::setPrefixHalf(kit, 0x1E2D142, 1);
    runner::setPrefixHalf(kit, 0x1E2D140, static_cast<std::uint32_t>(r.chances - 1));
    pushHistory(kit, 0x26C590, r.place, static_cast<std::uint32_t>(r.round));
    return kResultRetry;
  }
  pushHistory(kit, 0x26C5C8, r.place, static_cast<std::uint32_t>(r.round));   // (the call passes three arguments: the fourth is a stale register that holds the round)
  runner::setPrefixHalf(kit, 0x1E2D150 + static_cast<std::uint32_t>(r.round) * 2, static_cast<std::uint32_t>(r.place));
  if (r.round == 3 || (r.classWord == 4 && r.round == 0)) {
    completeClass(kit, r.classWord);
    w.state = kStateStandings;
    kit.word(blockIndex(0x1E30850)) = kit.record().gp_progress > 4 && r.classWord != 0 ? 1u : 0u;
    kit.state().outside[outside_word::kGpStandingsLoad] = 0;   // the standings' two step words start at 0 (a load left half way by the host is not carried on)
    kit.state().outside[outside_word::kResultsBankStep] = 0;
    return kResultStay;
  }
  kit.enterScreen(0x26CB34, 0x1B, 5, 1);
  w.state = static_cast<std::uint32_t>(-3);
  runner::setPrefixHalf(kit, 0x1E2D14E, static_cast<std::uint32_t>(r.round + 1));
  w.sub = 0;
  return kResultNext;
}

// The kind the event log's awards 9 and 10 carry: 0 the first class, 1 the others, 2 the last (class 5).
std::int32_t leaveKind(std::int32_t classWord) { return classWord == 5 ? 2 : (classWord != 0 ? 1 : 0); }

// State 0xB, REPLAY of a finished race: the screen goes white over 60 ticks (`0x21E968(255, 255, 255, 127 * t / 60)`, sub-mode 2 keeping the decision), then the answer is 3, the race's replay (the host plays
// it and the results come back), with the cursor back on the first item.
int replayOfFinish(MenuKit& kit, Words& w) {
  w.sub = 2;
  race::helper(kit, kSiteReplayFade, 0x21E968, {0xFF, 0xFF, 0xFF, static_cast<std::uint32_t>(static_cast<std::int32_t>(w.timer18) * 0x7F / 0x3C)});
  const bool done = static_cast<std::int32_t>(w.timer18) >= 0x3C;
  w.timer18 = done ? 0 : w.timer18 + 1;
  if (!done) return kResultStay;
  w.selV = 0;
  return kResultReplay;
}

// State 0xB: the list (NEXT or RETRY, REPLAY, QUIT GP), its information line, the fade in and the decision.
Step stepList(MenuKit& kit, Words& w, const Round& r) {
  const std::int32_t selV = static_cast<std::int32_t>(w.selV);
  if (r.place < r.limit) {
    w.textId = 0x37;
    if (selV != 0) w.textId = static_cast<std::uint32_t>(selV + 0x38);
  } else if (r.chances < 1) {
    w.textId = 0x54;
    if (selV != 0) w.textId = static_cast<std::uint32_t>(selV + 0x38);
  } else {
    w.textId = static_cast<std::uint32_t>((r.modeLaps < r.lapCount ? selV << 1 : selV) + 0x38);
  }
  if (w.sub == 0) listFadeIn(kit, w, r);
  std::int32_t items = 0;
  if (w.sub == 1) {
    w.timer18 = 0;
    w.timer20 = 0;
    items = 3;
    if (r.limit < r.place + 1 && r.chances < 1) items = 2;
    items -= r.modeLaps < r.lapCount ? 1 : 0;
    if ((r.round == 3 || r.classWord == 4) && r.place == 0) items -= 1;
    if (kit.listNav(0x26C360, items, 0, 0, 0)) w.counter = 0;
  }
  if (!(w.sub == 2 || (w.sub == 1 && kit.listConfirm(0x26C390, 0) != 0))) return {};
  const std::int32_t choice = static_cast<std::int32_t>(w.selV);
  if (choice == 1 && r.finished) return {replayOfFinish(kit, w)};   // REPLAY of a finished race (the white fade and the playback)
  if (r.limit < r.place + 1 && choice == 0 && r.chances < 1) {   // the Grand Prix is over (no chances left): the event log (award 10), the history and the leave page (state 0xD)
    const std::int32_t combined = kit.record().difficulty * 5 + r.classWord;
    w.state = kStateLeave;
    w.timer24 = 0;
    w.sub = 0;
    race::raiseAward(kit, 0x26C4B8, 10, leaveKind(r.classWord), combined, 0);
    pushHistory(kit, 0x26C4DC, r.place, static_cast<std::uint32_t>(r.round));
    return {};
  }
  if (choice == items - 1) {   // QUIT GP: the question
    w.sub = 0;
    w.state = kStateQuitAsk;
    return {};
  }
  if (!kit.fadeOutStep(0x26C50C)) {
    w.sub = 2;
    return {};
  }
  w.sub = 0;
  if (choice != 0) return {};
  return {listNextOrRetry(kit, w, r)};
}

// State 0xC: QUIT GP? (NO first); YES pushes the history and leaves (0xD), NO goes back to the list.
void stepQuitAsk(MenuKit& kit, Words& w, const Round& r) {
  if (w.sub == 0) {
    w.textId = 0x3B;
    w.sub = 1;
    w.counter = 0;
    w.timer24 = 0;
    w.selH = 0;
    w.selV = 1;
  }
  if (w.sub == 1) {
    w.timer20 = 0x12;
    const bool moved = kit.listNav(0x26CBB8, 2, 0, 0, 0);
    if (moved || w.counter == 0x78) {
      if (moved) w.counter = 0;
      w.textId = w.selV + 0x3C;
    }
  }
  if (w.sub == 1 && kit.listConfirm(0x26CC00, 0) != 0) {
    if (w.selV == 0) {
      pushHistory(kit, 0x26CC44, r.place, runner::prefixHalf(kit, 0x1E2D14E));
      w.state = kStateLeave;
    } else {
      w.counter = 0;
      w.state = kStateResult;
      w.selV = 0;
    }
  }
}

// State 0xD: the leave, 460 ticks (a decision cuts it) of the shared leave page, the fade out, then the event log (award 9) and the results' end (result 4).
int stepLeave(MenuKit& kit, Words& w, std::int32_t classWord) {
  int result = kResultStay;
  if (0x1CC < static_cast<std::int32_t>(w.timer24) || w.sub == 2 || (w.sub == 1 && kit.listConfirm(0x26CC94, 0) != 0)) {
    if (!kit.fadeOutStep(0x26CCA4)) {
      w.sub = 2;
    } else {
      const std::int32_t kind = leaveKind(classWord);
      const std::int32_t combined = kit.record().difficulty * 5 + classWord;
      race::helper(kit, 0x26CCE4, 0x251240, {9, static_cast<std::uint32_t>(kind), static_cast<std::uint32_t>(combined), 0});
      career::raise_award(kit.record(), 9, kind, combined, 0);
      result = kResultLeave;
      w.state = kStateRoundsDone;
      kit.word(blockIndex(0x1E30870)) = 1;
      runner::setPrefixHalf(kit, 0x1E2D14E, 0);
      w.counter = 0;
      w.sub = 0;
      kit.word(word::kPrelude) = kPreludeNone;
      kit.word(blockIndex(0x1E30850)) = 0;
    }
  }
  w.timer24 += 1;
  race::leaveText(kit, 0x26CD3C, static_cast<int>(w.timer24), kit.state().outside[outside_word::kRaceLetters], 0x1FFFDD0);
  const int t = static_cast<int>(w.timer24);
  const int dim = f2i(kit.gauge(0x26CD88, t, 0x3C, 0x80));
  const int height = f2i(kit.gauge(0x26CDBC, t, 0x78, 0xA4));
  kit.fill(0x26CDE0, kRectResults, 0, 0, 0x280, height, static_cast<std::uint32_t>(dim << 24), 0xFFFFFF, 0);
  const int low = f2i(kit.gauge(0x26CDFC, t, 0x78, -0xA4));
  kit.fill(0x26CE20, kRectResults, 0, 0x1C0, 0x280, low, static_cast<std::uint32_t>(dim << 24), 0xFFFFFF, 0);
  const float washA = kit.gauge(0x26CE40, t, 0xB4, 0x80);
  const float washB = kit.gauge(0x26CE54, t, 0xB4, 0x20);
  kit.fill(0x26CE88, kRectResults, 0, 0, 0x280, 0x1C0, static_cast<std::uint32_t>(f2i(washA) * 0x1000000 + f2i(washB) * 0x10000), 0xFFFFFF, 1);
  return result;
}

// State 0xE: the standings' loads, one step a tick (the step word gp - 0x66C0). Step 0 starts (the game also stores a pointer of its own at gp - 0x5870); step 1 loads the class's trophy model (an answer of 2,
// "started", copies the loader's two addresses into 0x1E30728 and 0x1E30918: host values outside the compared block); its end relocates the model and sets the scene's lights and camera (`0x2224E8`, `0x25A8C0`,
// `0x2668F0`, `0x220E10`, `0x220ED0`: library calls the trace does not log); step 2 loads the awards' texture entry 0x2EC (its end: `0x22C440`, unlogged, and the bank set `0x299F18`, library calls only) and stops
// the race's voices; step 3 waits for the results' voice bank, then the points page (state 0xF) opens. The screen is black (`0x21E968`).
void stepStandingsLoad(MenuKit& kit, Words& w, std::int32_t classWord) {
  std::uint32_t& step = kit.state().outside[outside_word::kGpStandingsLoad];
  if (step == 0) {
    step = 1;
  } else if (step == 1) {
    if (resourceLoad(kit, 0x26CF4C, gp_standings::trophyModel(classWord) * 2 + gp_standings::kAwardModelFirst, 2, 1) == 1) step = 2;
  } else if (step == 2) {
    if (resourceLoad(kit, 0x26CFE0, 0x2EC, 1, 1) == 1) {
      step = 3;
      bank::voicesStop(kit, 0x26D024);
    }
  } else if (step == 3 && bank::resultsBankLoad(kit) == 1) {
    step = 0;
    w.sub = 0;
    w.state += 1;
    w.counter = 0;
  }
  race::helper(kit, 0x26D06C, 0x21E968, {0, 0, 0, 0x80});
}

// State 0xF: the points page. Its fade in starts the cue 0x2C1 and, at its end, the standings' music (0x15); a decision fades out (the music's ramp too) and records the class as done; the page then asks SAVE? (state
// 0x10), or, with the career's progress past the last class (`0x1E30850`), leaves the results at once.
int stepPointsPage(MenuKit& kit, Words& w, std::int32_t classWord) {
  if (w.sub == 0) {
    const int fade = kit.fadeInStep(0x26D08C);
    if (fade == 1) {
      w.sub = 1;
      if (kit.sound(0x26D0B4, SoundFn::MusicQuery, {}) != kStandingsTrack) kit.sound(0x26D0C8, SoundFn::MusicStart, {kStandingsTrack, 0});
    } else if (fade == 2) {
      kit.sound(0x26D0DC, SoundFn::SoundStart, {0x2C1, 0xFFFF, 3});
      w.counter = 0;
    }
  }
  if (!(w.sub == 2 || (w.sub == 1 && kit.listConfirm(0x26D104, 0) != 0))) return kResultStay;
  if (!kit.fadeOutStep(0x26D114)) {
    if (w.sub == 1) rampFade(kit, 0x26D1AC, 2, 0x78);   // the music's ramp fades over the page's fade
    w.sub = 2;
    return kResultStay;
  }
  kit.record().done_flags_a[static_cast<std::size_t>(classWord)] = 1;
  w.sub = 0;
  kit.sound(0x26D144, SoundFn::Fn2A0898, {});
  bank::resultsBankRelease(kit, 0x26D14C);
  if (kit.word(blockIndex(0x1E30850)) != 1) {
    w.state = kStateSaveAsk;
    return kResultStay;
  }
  kit.sound(0x26D164, SoundFn::MusicStop, {});
  rampRaise(kit, 0x26D178, 2, 1);
  kit.word(blockIndex(0x1E30870)) = 0;
  w.state = kStateRoundsDone;
  w.selV = 0;
  return kResultLeave;
}

// State 0x10: SAVE? (the confirm box over the round page, drawn by `0x26B3B0`). Its fade in sets the question (0x3F); YES or NO moves the line (0x40 + the choice), and the line comes back every 120 ticks; a decision
// fades out, stops the music and leaves the results: to the save (0x1E30870 2) on YES, else on (0).
int stepSaveAsk(MenuKit& kit, Words& w) {
  if (w.sub == 0) {
    const int fade = kit.fadeInStep(0x26D208);
    if (fade == 1) {
      w.sub = 1;
    } else if (fade == 2) {
      w.selV = 0;
      w.textId = 0x3F;
      w.counter = 0;
    }
  }
  if (w.sub == 1) {
    const bool moved = kit.listNav(0x26D268, 2, 0, 0, 0);
    if (moved) w.counter = 0;
    if (moved || w.counter == 0x78) w.textId = w.selV + 0x40;
  }
  if (!(w.sub == 2 || (w.sub == 1 && kit.listConfirm(0x26D2B8, 0) != 0))) return kResultStay;
  if (!kit.fadeOutStep(0x26D2C8)) {
    w.sub = 2;
    return kResultStay;
  }
  kit.sound(0x26D2D8, SoundFn::MusicStop, {});
  rampRaise(kit, 0x26D2E4, 2, 1);
  kit.word(blockIndex(0x1E30870)) = w.selV == 0 ? 2u : 0u;
  w.state = kStateRoundsDone;
  w.selV = 0;
  w.sub = 0;
  return kResultLeave;
}

MenuResult resultOf(int result) {
  MenuResult out;
  out.kind = result == kResultStay ? MenuResultKind::Stay : MenuResultKind::Exit;
  out.code = static_cast<std::uint32_t>(result);
  return out;
}

}  // namespace

MenuResult stepResultsGpStandings(MenuKit& kit, std::size_t row) {
  (void)row;   // the handler keeps no pool: the menu block and two outside words hold its state
  const RaceFacts& racef = kit.state().race;
  Words w{kit.word(word::kState), kit.word(word::kTimer18), kit.word(word::kCounter), kit.word(word::kTimer20), kit.word(word::kTimer24), kit.word(word::kSubMode), kit.word(word::kSelH), kit.word(word::kSelV), kit.word(word::kTextId)};
  Round r{};
  r.modeLaps = static_cast<std::int32_t>(racef.modeSub) - 1;
  r.lapCount = static_cast<std::int32_t>(racef.lapCount);
  r.finished = r.lapCount == r.modeLaps;
  r.place = static_cast<std::int32_t>(r.finished ? racef.finishPosition : racef.position);
  r.round = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14E));
  r.classWord = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A));
  r.chances = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D140));
  if (r.classWord < 0 || r.classWord >= gp_standings::kClasses) return unportedScreen(255, 255, w.state, kNoSuchClass);   // a class word the game never writes
  r.limit = static_cast<std::int32_t>(kit.exeWord(kRoundLimits + static_cast<std::uint32_t>(r.round) * 4 + static_cast<std::uint32_t>(r.classWord) * 0x10));

  int result = kResultStay;
  switch (w.state) {
    case kStateResult: {
      const Step step = stepList(kit, w, r);
      if (step.notWalked != 0) return unportedScreen(255, 255, w.state, step.notWalked);
      result = step.result;
      break;
    }
    case kStateQuitAsk: stepQuitAsk(kit, w, r); break;
    case kStateLeave: result = stepLeave(kit, w, r.classWord); break;
    case kStateStandings: stepStandingsLoad(kit, w, r.classWord); return MenuResult{};
    case kStatePoints: {
      result = stepPointsPage(kit, w, r.classWord);
      gp_standings::drawPointsPage(kit, r.classWord);   // 0x26B030, then the scene's library calls (0x25A8C0, 0x2668F0, 0x220E10, 0x220ED0: not logged)
      return resultOf(result);
    }
    case kStateSaveAsk: result = stepSaveAsk(kit, w); break;
    case kStateRoundsDone: return MenuResult{};   // the game's switch has no case 0x11: nothing is drawn (the caller has left on the tick that set it)
    default: return unportedScreen(255, 255, w.state, kNoSuchState);   // a state the handler never takes
  }
  if (const int reason = drawResultsRound(kit); reason != 0) return unportedScreen(255, 255, w.state, static_cast<std::uint32_t>(reason));
  return resultOf(result);
}

}  // namespace kamata::ui::menu
