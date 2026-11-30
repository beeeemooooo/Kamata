#include "ui/menu/screens/garage/garage.h"

#include "ui/menu/kit/ext/car_class_page.h"
#include "ui/menu/kit/ext/car_scene_load.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/loading_line.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/turntable.h"
#include "ui/menu/screens/garage/garage_internal.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

using namespace garage;

// ---- Sites (the jal's address plus 8, from the disassembly of 0x27B138; the rows of W15a to W15c reach every one but the demo's and the analog pad's) -------------------------------------------------------------
// State 0, the category list.
constexpr Site kCategoryHint = 0x27B478, kCategoryFadeIn = 0x27B48C, kCategoryLayout = 0x27B4F8, kCategoryNav = 0x27B53C, kCategoryConfirm = 0x27B578, kEmptyCue = 0x27B5C4, kCategoryFadeOut = 0x27B5E0;
constexpr Site kExitLayout = 0x27B604, kExitEnter = 0x27B614, kCategoryCancel = 0x27B674, kCancelFadeOut = 0x27B684, kCancelLayout = 0x27B694, kCancelEnter = 0x27B6A4;
// State 1, the class page.
constexpr Site kClassHintMany = 0x27B6D0, kClassHintFew = 0x27B6E0;
// The loads.
constexpr Site kCarModel = garage::kCarModelSite, kCarFadeIn = 0x27B7E0;
constexpr Site kEngineFile = 0x27B84C, kEngineEntry = 0x27B8E8, kEngineFadeIn = 0x27B924;
constexpr Site kTrophyModel = 0x27B9E4, kTrophyEntry = 0x27BA5C, kMedalModel = 0x27BB58, kMedalEntry = 0x27BC10, kAwardFadeIn = 0x27BC50;
// States 0x10 to 0x13, the views.
constexpr Site kViewHintOne = 0x27BC70, kViewHintMany = 0x27BC80, kViewBank = 0x27BCA4, kViewMusicQuery = 0x27BCAC, kViewMusicStart = 0x27BCC0, kViewFadeIn = 0x27BCD8, kViewNav = 0x27BD10;
constexpr Site kViewCancel = 0x27BE04, kViewFadeOut = 0x27BE14, kBackMusicQueryA = 0x27BE40, kBackBank = 0x27BE50, kBackMusicQueryB = 0x27BE58, kBackMusicStart = 0x27BE68;
constexpr Site kDemoCue = 0x27BEC0, kDemoMusicStop = 0x27BF2C, kDemoBank = 0x27BF38, kDemoMusicQuery = 0x27BF40, kDemoMusicStart = 0x27BF54;
// States 0x14 to 0x1B, the demo (W15d).
constexpr Site kCarMusicStop = 0x27BF9C, kCarBank = 0x27BFA8, kCarBackRamp = 0x27C034, kCarBackFadeIn = 0x27C04C, kEngineMusicReady = 0x27C05C;
constexpr Site kEngineMusicGo = 0x27C134, kEngineMusicPair = 0x27C13C, kEngineBackRamp = 0x27C1E4, kEngineBackFadeIn = 0x27C1FC;
constexpr Site kSpinnerColour = 0x27C19C, kSpinnerText = 0x27C1B4;

// ---- The game's numbers ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kCarouselScreen = 0x15;
constexpr int kCategories = 5, kExitCategory = 4, kTrophyCategory = 2, kMedalCategory = 3;
constexpr std::int32_t kEngineFileFirst = 0x21E;         // an engine's file: 0x21E plus the car's engine number
constexpr std::int32_t kAwardModelFirst = 0x280;         // a trophy's or a medal's model: the resource entry 0x280 plus twice its number
constexpr std::uint32_t kLoadFileFunction = 0x222258;    // the library's file read into the heap: the screen polls it; done when the status byte it writes is 0
constexpr std::uint32_t kVoiceBank = 0x299438;           // the sound bank call the views make (2, 1) before the music
constexpr std::uint32_t kVoiceRamp = 0x299418;           // the demo's way back: the voices' ramp (2, 0x78)
constexpr kit::ext::LoadingLine kLoadingLine{0x32DBE0, 0x334110};   // the demo's copy of "NOW LOADING...%c" and its four characters
constexpr std::uint32_t kDemoPrelude = 4;                // the prelude word the views run under again after the demo
constexpr std::int32_t kDemoBackTicks = -0x78;          // the views' tick count after the demo: the music starts again 0x78 ticks later
constexpr int kEmptySound = 0x235, kStartSound = 2;
constexpr int kViewTrack = 4, kDemoTrack = 3;
constexpr std::uint16_t kPadStart = 0x800;
constexpr std::size_t kLayoutWord = outside_word::kLayoutGarage;   // 0x1E30714: the garage's layout block, an input
constexpr std::size_t kCarouselLayoutWord = outside_word::kLayoutPage;   // 0x1E306E8: the mode carousel's (the status report's page), an input

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
bool owned(career::CarState state) { return static_cast<std::int8_t>(state) > 1; }

int recordClass(MenuKit& kit) { return static_cast<std::int16_t>(kit.state().outside[outside_word::kRecordClass] & 0xFFFFu); }

// 0x27B138's prologue: the lists, from the record, every tick.
Lists listsOf(MenuKit& kit) {
  const career::Record& record = kit.record();
  Lists out;
  const int carClass = recordClass(kit);
  for (std::uint32_t row = 0; row < kCarRows; ++row) {
    const bool inClass = carClass == 0 ? (row < 18 && row % 3 == 0) : carClass == 1 ? (row < 18 && row % 3 == 1) : carClass == 2 ? row >= 18 : false;
    if (inClass && owned(record.car_state[row])) out.cars[out.carCount++] = row;
    if (owned(record.car_state[row])) out.engines[out.engineCount++] = row;
  }
  bool groups[3] = {false, false, false};
  for (std::uint32_t row = 0; row < kCarRows; ++row) {
    if (!owned(record.car_state[row])) continue;
    if (row < 18 && row % 3 == 0) groups[0] = true;
    if (row < 18 && row % 3 == 1) groups[1] = true;
    if (row >= 18) groups[2] = true;
  }
  out.classes = (groups[0] ? 1u : 0u) + (groups[1] ? 1u : 0u) + (groups[2] ? 1u : 0u);
  for (std::uint32_t i = 0; i < kAwardRows; ++i) {
    if (record.done_flags_a[i] == 1) out.trophies[out.trophyCount++] = i;
    if (record.done_flags_b[i] == 1) out.medals[out.medalCount++] = i;
  }
  return out;
}

// State 0: SELECT CATEGORY.
void stepCategory(MenuKit& kit, Local& local, const Lists& lists) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& selV = kit.word(word::kSelV);
  hintSet(kit, kCategoryHint, 2);
  if (sub == 0) {
    const int faded = kit.fadeInStep(kCategoryFadeIn);
    if (faded == 1) {
      sub = 1;   // 0x220ED0 and 0x220E10 (the camera's matrices, not logged)
      kit.word(word::kSelH) = 0;
    } else if (faded == 2) {
      // 0x2668F0 (the scene's light set) and 0x25A8C0 are library calls the trace does not compare.
      kit.word(word::kWord48) = 0;
      kit.word(word::kWord4C) = 0;
      kit.word(kViewTicks) = 0;
      kit.layoutBlock(kCategoryLayout, kit.state().outside[kLayoutWord]);
      kit.word(word::kTextId) = 1;
    }
  }
  if (sub == 1) {
    if (kit.word(word::kTimer20) == 0x50) kit.word(word::kTextId) = selV + 2;
    if (kit.listNav(kCategoryNav, kCategories, 0, 0, 0)) {
      kit.word(word::kTimer20) = 0;
      kit.word(word::kTextId) = selV + 2;
    }
  }
  if (sub == 2 || (sub == 1 && kit.listConfirm(kCategoryConfirm, 0) != 0)) {
    const int category = asInt(selV);
    if ((category < kTrophyCategory && lists.classes == 0) || (lists.trophyCount == 0 && category == kTrophyCategory) || (lists.medalCount == 0 && category == kMedalCategory)) {
      kit.sound(kEmptyCue, SoundFn::Cue, {kEmptySound, 0xFFFF, 3});   // "This garage is currently empty."
      kit.word(word::kTextId) = 7;
      kit.word(word::kTimer20) = 0;
      return;
    }
    if (!kit.fadeOutStep(kCategoryFadeOut)) {
      sub = 2;
    } else {
      if (category == kExitCategory) {
        kit.layoutBlock(kExitLayout, kit.state().outside[kCarouselLayoutWord]);
        kit.enterScreen(kExitEnter, kCarouselScreen, -1, 1);
        kit.word(word::kSelH) = 2;
      } else {
        kit.word(word::kState) = selV + 1;   // the heap's mark (0x335004 = 0x335000) is the loader's, not modelled
      }
      kit.word(word::kCounter) = 0x14;
      local.loadIndex = 0;
      sub = 0;
    }
  }
  if (sub != 3 && !(sub == 1 && kit.listCancel(kCategoryCancel, 0) != 0)) return;
  if (!kit.fadeOutStep(kCancelFadeOut)) {
    sub = 3;
    return;
  }
  kit.layoutBlock(kCancelLayout, kit.state().outside[kCarouselLayoutWord]);
  kit.enterScreen(kCancelEnter, kCarouselScreen, -1, 1);
  sub = 0;
  kit.word(word::kSelH) = 2;
}

// State 1: the class page.
void stepCarClass(MenuKit& kit, Local& local, const Lists& lists) {
  const int classes = asInt(lists.classes);
  if (classes < 2) hintSet(kit, kClassHintFew, 0xC);
  else hintSet(kit, kClassHintMany, 2);
  kit::ext::car_class::choose(kit, classes);
  kit::ext::car_class::draw(kit, classes);
  kit.word(word::kTextId) = kit.word(word::kSelV) + 9;
  if (kit.word(word::kState) == 2) {   // the class's decision: the scene's and the cars' loads (0x22C298, a library reset of the car slots, is not logged)
    kit.word(word::kState) = kCarSceneLoad;
    local.loadIndex = 0;
  } else if (kit.word(word::kState) == 0) {
    kit.word(word::kSelV) = 0;
  }
}

// State 6: the class's cars, one model a call; then the car view.
void stepCarLoads(MenuKit& kit, Local& local, const Lists& lists) {
  kit.word(word::kTextId) = asWord(recordClass(kit) + 9);
  const std::uint32_t row = lists.cars[local.loadIndex % kCarRows];
  // The function takes three arguments; the oracle logs four, and the fourth register (a3) still holds the load's index there (observed in W15a: 0, then 1). The kit passes the index as that fourth word, which
  // the host's loader answers with one more when the model is made (host/menu_services.cpp).
  const int made = kit.loader(kCarModel, LoaderFn::ModelLoad, {asInt(carModel(kit, row)), -1, -1, asInt(local.loadIndex)});
  if (made != asInt(local.loadIndex) + 1) return;
  local.loadIndex = static_cast<std::uint32_t>(made);
  if (local.loadIndex != lists.carCount) return;
  kit.word(word::kState) = kViewCar;
  kit.fadeInStep(kCarFadeIn);
  local.loadCount = local.loadIndex;
}

// State 2: the engines' files (one read a tick, polled until done), then the resource entry 0x2E9.
void stepEngineLoads(MenuKit& kit, Local& local, const Lists& lists) {
  if (local.loadStep != 0) {
    if (local.loadStep == 1 && resourceLoad(kit, kEngineEntry, 0x2E9, 1, 2) == 1) {
      kit.word(word::kState) = kViewEngine;   // 0x22C440 (the entry's texture) and 0x266810 (the engine's light set) are not logged
      kit.fadeInStep(kEngineFadeIn);
      local.loadStep = 0;
    }
    return;
  }
  const std::uint32_t row = lists.engines[local.loadIndex % kCarRows];
  const std::int32_t file = kEngineFileFirst + asInt(carEngine(kit, row));
  if (kit.loader(kEngineFile, static_cast<LoaderFn>(kLoadFileFunction), {0, file, 0}) != 1) return;
  ++local.loadIndex;   // 0x2224E8 and 0x293018: the file's relocation and its size (the heap's next address), the loader's
  if (local.loadIndex != lists.engineCount) return;
  local.loadCount = local.loadIndex;
  ++local.loadStep;
  local.loadIndex = 0;
}

// States 3 and 4: the trophies' or the medals' models, their relocation (one a tick), then the resource entry 0x2EC.
void stepAwardLoads(MenuKit& kit, Local& local, const std::array<std::uint32_t, kAwardRows>& list, std::uint32_t count, bool trophies) {
  if (local.loadStep == 0) {
    local.loadStep = 1;
    local.loadIndex = 0;
    return;
  }
  if (local.loadStep == 1) {
    const int model = asInt(awardModel(trophies, list[local.loadIndex % kAwardRows]));
    if (resourceLoad(kit, trophies ? kTrophyModel : kMedalModel, model * 2 + kAwardModelFirst, 2, 2) != 1) return;
    ++local.loadIndex;   // the loader's two addresses (0x1E308C8, 0x1E308CC) are kept per model: host values
    if (local.loadIndex != count) return;
    local.loadCount = local.loadIndex;
    ++local.loadStep;
    local.loadIndex = 0;
    return;
  }
  if (local.loadStep == 2) {
    ++local.loadIndex;   // 0x2224E8: the model's relocation (not compared)
    if (local.loadIndex == count) ++local.loadStep;
    return;
  }
  if (local.loadStep != 3 || resourceLoad(kit, trophies ? kTrophyEntry : kMedalEntry, 0x2EC, 1, 2) != 1) return;
  kit.word(word::kState) = trophies ? kViewTrophy : kViewMedal;   // 0x22C440: the entry's texture (not logged)
  local.loadStep = 0;
  kit.fadeInStep(kAwardFadeIn);
}

void viewMusic(MenuKit& kit, Site bank, Site query, Site start) {
  kit.sound(bank, static_cast<SoundFn>(kVoiceBank), {2, 1});
  if (kit.sound(query, SoundFn::MusicQuery, {}) != kViewTrack) kit.sound(start, SoundFn::MusicStart, {kViewTrack, 0});
}

// States 0x10 to 0x13: an engine, a car, a trophy or a medal, Left and Right along the list. Start on a car or an engine enters the demo.
void stepView(MenuKit& kit, Local& local, const Lists& lists) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& sub = kit.word(word::kSubMode);
  std::uint32_t& music = kit.word(kViewTicks);
  if (local.loadCount == 1) hintSet(kit, kViewHintOne, 0xE);
  else hintSet(kit, kViewHintMany, 0xD);
  music += 1;
  if (music == 1) viewMusic(kit, kViewBank, kViewMusicQuery, kViewMusicStart);
  if (sub == 0 && kit.fadeInStep(kViewFadeIn) == 1) sub = 1;
  if (sub == 1) {
    if (kit.listNav(kViewNav, asInt(local.loadCount), 3, 0, 3)) kit.word(word::kTimer20) = 0;
    const std::uint32_t at = kit.word(word::kSelH) % kCarRows;
    std::uint32_t& textId = kit.word(word::kTextId);
    if (state == kViewCar) textId = carModel(kit, lists.cars[at]) + 0xC;
    else if (state == kViewEngine) textId = lists.engines[at] + 0x23;
    else if (state == kViewTrophy) textId = lists.trophies[at % kAwardRows] + asWord(kit.record().difficulty) * 8 + 0x41;
    else if (state == kViewMedal) textId = lists.medals[at % kAwardRows] + 0x59;
  }
  if (sub == 3 || (sub == 1 && kit.listCancel(kViewCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kViewFadeOut)) {
      sub = 3;
    } else {
      state = kCategory;
      sub = 0;
      kit.word(word::kSelH) = 0;
      kit.word(word::kSelV) = 0;
      local.loadOwned = 0;
      if (asInt(music) < 0 && kit.sound(kBackMusicQueryA, SoundFn::MusicQuery, {}) != kViewTrack) viewMusic(kit, kBackBank, kBackMusicQueryB, kBackMusicStart);
    }
  }
  if (sub != 2) {
    if (sub != 1 || state - kViewEngine > 1) return;
    if ((kit.pads().pad[0].pressed & kPadStart) == 0) return;
  }
  // Start on an engine or a car: the demo (states 0x14 to 0x1B).
  kit.sound(kDemoCue, SoundFn::Cue, {kStartSound, 0xFFFF, 3});
  const std::uint32_t at = kit.word(word::kSelH) % kCarRows;
  if (state == kViewCar) {
    state = kDemoCarLoad;
    kit.word(word::kCounter) = asWord(-2);
    kit.record().selected_car = static_cast<std::int16_t>(lists.cars[at]);
  } else {
    state = kDemoEngineWait;
    kit.word(word::kCounter) = asWord(-1);
    kit.record().selected_car = static_cast<std::int16_t>(lists.engines[at]);
    kit.sound(kDemoMusicStop, SoundFn::MusicStop, {});
    kit.sound(kDemoBank, static_cast<SoundFn>(kVoiceBank), {2, 1});
    if (kit.sound(kDemoMusicQuery, SoundFn::MusicQuery, {}) != kDemoTrack) kit.sound(kDemoMusicStart, SoundFn::MusicStart, {kDemoTrack, 1});
  }
}

// The demo's waiting line (states 0x14, 0x18 and 0x19 share the code).
void loadingLine(MenuKit& kit) { kit::ext::loadingLine(kit, kLoadingLine, kSpinnerColour, kSpinnerText); }

// States 0x16 and 0x1B: back to a view (the views' music again in 0x78 ticks, the prelude 4, the view's fade in).
void demoBack(MenuKit& kit, Site ramp, Site fadeIn, std::uint32_t view) {
  kit.word(kViewTicks) = asWord(kDemoBackTicks);
  kit.sound(ramp, static_cast<SoundFn>(kVoiceRamp), {2, 0x78});
  kit.word(word::kPrelude) = kDemoPrelude;
  kit.word(word::kState) = view;
  kit.word(word::kSubMode) = 0;
  kit.fadeInStep(fadeIn);
}

// States 0x14 to 0x1B, the demo: the kit's turntable shows the car (its model loaded in 0x14, turning in 0x15) or the engine (the music waited for in 0x18, the model loaded in 0x19, shown in 0x1A).
void stepDemo(MenuKit& kit, Local& local) {
  namespace tt = kit::ext::turntable;
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& counter = kit.word(word::kCounter);
  switch (state) {
    case kDemoCarLoad:
      tt::drive(kit, local.turntable);
      if (asInt(counter) == -1) {
        kit.word(word::kFlag) = 1;
        ++state;
        counter = 0;
        kit.word(word::kPrelude) = kPreludeNone;
        // 0x27E738: the turntable's light set (a library call; the scene's, not compared)
        kit.sound(kCarMusicStop, SoundFn::MusicStop, {});
        kit.sound(kCarBank, static_cast<SoundFn>(kVoiceBank), {2, 1});
      }
      loadingLine(kit);
      break;
    case kDemoCarTurning:
      tt::drive(kit, local.turntable);
      if (kit.word(word::kFlag) == 2) ++state;
      break;
    case kDemoCarBack: demoBack(kit, kCarBackRamp, kCarBackFadeIn, kViewCar); break;
    case kDemoEngineWait:
      if (kit.sound(kEngineMusicReady, SoundFn::MusicReady, {}) == 1) state = kDemoEngineLoad;
      loadingLine(kit);
      break;
    case kDemoEngineLoad:
      tt::drive(kit, local.turntable);
      if (counter == 0) {
        // 0x22A0C0 and 0x22A0C8 install the engine's two models (the garage's own loads' handles 0x1E30728 and 0x1E30918 at the selection: host values, library calls the scene's, not compared).
        kit.word(word::kFlag) = 2;
        ++state;
        kit.word(word::kPrelude) = kPreludeNone;
        kit.sound(kEngineMusicGo, SoundFn::MusicFadeStop, {});
        kit.sound(kEngineMusicPair, SoundFn::MusicPair, {1});
      }
      loadingLine(kit);
      break;
    case kDemoEngineLeaving: tt::drive(kit, local.turntable); break;
    case kDemoEngineBack: demoBack(kit, kEngineBackRamp, kEngineBackFadeIn, kViewEngine); break;
    default: break;   // 0x17: no state of the game
  }
}

}  // namespace

MenuResult stepGarage(MenuKit& kit, std::size_t row) {
  Local local = readPool<Local>(kit.state(), row);
  const Lists lists = listsOf(kit);
  const std::uint32_t state = kit.word(word::kState);
  switch (state) {
    case kCategory: stepCategory(kit, local, lists); break;
    case kCarClass: stepCarClass(kit, local, lists); break;
    case kEngineLoads: stepEngineLoads(kit, local, lists); break;
    case kTrophyLoads: stepAwardLoads(kit, local, lists.trophies, lists.trophyCount, true); break;
    case kMedalLoads: stepAwardLoads(kit, local, lists.medals, lists.medalCount, false); break;
    case kCarSceneLoad:
      kit.word(word::kTextId) = asWord(recordClass(kit) + 9);
      if (carSceneLoad(kit, local.sceneStep) == 1) kit.word(word::kState) += 1;
      break;
    case kCarLoads: stepCarLoads(kit, local, lists); break;
    case kViewEngine:
    case kViewCar:
    case kViewTrophy:
    case kViewMedal: stepView(kit, local, lists); break;
    default:
      if (state >= kDemoCarLoad && state <= kDemoEngineBack) stepDemo(kit, local);
      break;
  }
  // The tail (0x27C204): the timer, and the drawing in every state but the demo's two (0x15, 0x1A), also on the tick that enters another screen.
  kit.word(word::kTimer20) += 1;
  const std::uint32_t after = kit.word(word::kState);
  if (after != kDemoCarTurning && after != kDemoEngineLeaving) drawGarage(kit, local, lists, asInt(local.loadCount));
  writePool(kit.state(), row, local);
  return MenuResult{};
}

}  // namespace kamata::ui::menu
