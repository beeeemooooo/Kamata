// The garage's drawing `0x27C6F0(count)` (docs/behaviour/menus/garage.md 4). The 2D calls are the game's; the selection bar `0x27C248(x, y, width)` is the kit's (kit/ext/selection_bar.h, shared with the factory); the
// 3D parts (the cars, their platforms, the models, the camera) are scene requests (view/menu_scene_kinds.h, the 0x09xx block).
#include <algorithm>
#include <bit>

#include "core/rotation.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/selection_bar.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/garage/garage_internal.h"

namespace kamata::ui::menu::garage {

namespace {

namespace runner = kit::ext::runner;
namespace u1b = kit::ext::u1b;

// ---- Sites (the jal's address plus 8, from the disassembly of 0x27C6F0 and 0x27C248) -----------------------------------------------------------------------------------------------------------------------------------
constexpr Site kTitleColour = 0x27C87C, kTitle = 0x27C89C, kLabelColour = 0x27C8D0, kLabelShadowColour = 0x27C8E0, kLabel = 0x27C8FC, kSelectedWidth = 0x27C928, kHintGauge = 0x27C994, kHint = 0x27C9C0;
constexpr Site kBarWidth = 0x27C9D4;
constexpr Site kEngineTitleColour = 0x27CA6C, kEngineTitle = 0x27CA84, kEngineDemoColour = 0x27CA94, kEngineDemo = 0x27CAAC;
constexpr Site kTrophyTitleColour = 0x27CAD4, kTrophyTitle = 0x27CAEC, kMedalTitleColour = 0x27CB14, kMedalTitle = 0x27CB2C;
constexpr Site kModelSelf = 0x27CBBC, kModelLast = 0x27CC50, kModelNext = 0x27CCF0;
constexpr Site kCarTitleColour = 0x27CD0C, kCarTitle = 0x27CD34, kCarDemoColour = 0x27CD4C, kCarDemo = 0x27CD64;
constexpr Site kPlatformSelf = 0x27CD94, kPlatformLast = 0x27CDDC, kPlatformNext = 0x27CE34, kPlatformColour = 0x266A50;   // the last: inside 0x2669F0
constexpr Site kCarSelf = 0x27CF30, kCarSelfMirror = 0x27D00C, kCarLast = 0x27D17C, kCarLastMirror = 0x27D264, kCarNext = 0x27D3EC, kCarNextMirror = 0x27D4D4;
constexpr Site kLoadingColour = 0x27D5D8, kLoading = 0x27D5F0, kCamera = 0x27DA28;
using kit::ext::runner::kSiteAddition;

// ---- The game's numbers ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleText = 0x32DD20;          // "SELECT CATEGORY"
constexpr std::uint32_t kLabels = 0x30C030;             // CARS, ENGINES, TROPHIES, MEDALS, EXIT: 10 bytes each
constexpr std::uint32_t kLabelBytes = 10;
constexpr std::uint32_t kHints = 0x32DC80;              // "check your cars." and the four others: 32 bytes each (the function copies them onto its stack)
constexpr std::uint32_t kHintBytes = 32;
constexpr std::uint32_t kHintFormat = 0x334118;         // "%s"
constexpr std::uint32_t kLoadingFormat = 0x32DBE0;      // "NOW LOADING...%c"
constexpr std::uint32_t kSpinner = 0x334110;            // the four characters "|\-/"
constexpr std::uint32_t kEngineTitleText = 0x32DD30, kDemoLine = 0x32DD40, kTrophyTitleText = 0x32DD58, kMedalTitleText = 0x32DD68, kCarTitleText = 0x32DD78;
constexpr int kTextColour = 0xFB, kShadowColour = 0xF6, kPlatformColourId = 0x75;
constexpr float kViewZ = -2000.0f;                      // 0xC4FA0000: the z of every car, platform and model, and the camera's offset
constexpr float kCarSpacing = 150.0f, kPlatformSize = 11.0f;
// The views' constants (gp words of the executable, floats): per view the spin's rate and its wrap, the cars' height base, the camera's z per view, the pad's steps.
constexpr std::uint32_t kModelSpin[3][3] = {{0x333750, 0x333754, 0x333758}, {0x33375C, 0x333760, 0x333764}, {0x333768, 0x33376C, 0x333770}};   // self, last, next: rate, limit, wrap
constexpr std::uint32_t kCarSpin[3][4] = {{0x333778, 0x33377C, 0x333780, 0x333774}, {0x333784, 0x33378C, 0x333790, 0x333788}, {0x333794, 0x33379C, 0x3337A0, 0x333798}};   // rate, limit, wrap, base
constexpr std::uint32_t kAnalogSteps[4] = {0x3337A4, 0x3337A8, 0x3337AC, 0x3337B0}, kDigitalSteps[4] = {0x3337B4, 0x3337B8, 0x3337BC, 0x3337C0};
constexpr std::uint32_t kCarCameraZ = 0x3337C4, kModelCameraZ = 0x3337C8;
// The camera's bounds per view (0x10 to 0x13): the most and the least of the zoom word 0x1E30848 and of the tilt word 0x1E3084C (the function's stack immediates).
constexpr float kBounds[4][4] = {{4.4f, -23.6f, 0.06f, -0.9f}, {10.4f, -13.6f, 0.06f, -1.0f}, {30.4f, -13.6f, 0.06f, -1.0f}, {20.4f, -13.6f, 0.1f, -0.6f}};

std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
int truncated(float v) { return static_cast<int>(v); }
std::uint32_t bits(float v) { return std::bit_cast<std::uint32_t>(v); }
float real(std::uint32_t w) { return std::bit_cast<float>(w); }

// The y of a selected row: 0x1C a row, and 0x12 more from the fifth (EXIT) on.
int rowY(int row) { return row * 0x1C + (row / 4) * 0x12 + 0x79; }

// A spin angle: the frame count times the rate times one half, brought below the limit by the wrap.
float spin(MenuKit& kit, std::uint32_t rate, std::uint32_t limit, std::uint32_t wrap) {
  float angle = static_cast<float>(asInt(kit.word(word::kFrame))) * kit.exeReal(rate) * 0.5f;
  while (kit.exeReal(limit) < angle) angle -= kit.exeReal(wrap);
  return angle;
}

// Case 0: SELECT CATEGORY, the five labels with their shadows, the selected one's hint faded in, the bar, and the class screen's backdrop `0x262298(-1, 0)`.
void drawCategory(MenuKit& kit) {
  kit.text(kTitle, 0, 10, 0x46, exeText(kTitleText), kit.colour(kTitleColour, kTextColour));
  for (int i = 0; i < 5; ++i) {
    const std::uint32_t colour = kit.colour(kLabelColour, kTextColour);
    const std::uint32_t shadow = kit.colour(kLabelShadowColour, kShadowColour);
    kit.textShadow(kLabel, 7, 0x58, rowY(i), exeText(kLabels + asWord(i) * kLabelBytes), colour, shadow);
  }
  const int selected = asInt(kit.word(word::kSelV));
  const std::uint32_t label = exeText(kLabels + asWord(selected) * kLabelBytes);
  const int width = kit.textWidth(kSelectedWidth, 7, label);
  const int y = rowY(selected);
  const std::uint32_t hint = u1b::bufferText(kit.context().frame, kHintFormat, {u1b::FormatArg::text(exeText(kHints + asWord(selected) * kHintBytes))});
  const float faded = kit.gauge(kHintGauge, asInt(kit.word(word::kTimer20)) - 0x12, 0x18, 0x7F);
  runner::textFaded(kit, kHint, 5, width + 0x74, y + 1, kShadowColour, truncated(127.0f - faded), hint);
  kit::ext::bar::selectionBar(kit, y, kit.textWidth(kBarWidth, 7, label));
  runner::classBackdrop(kit, -1, 0);
}

// The default case: "NOW LOADING..." with the spinner's character, a step every four frames.
void drawLoading(MenuKit& kit) {
  const int quarter = asInt(kit.word(word::kFrame)) / 4;
  const std::uint32_t spinner = kit.exeByte(kSpinner + asWord(quarter % 4));
  const std::uint32_t text = u1b::bufferText(kit.context().frame, kLoadingFormat, {u1b::FormatArg::number(asInt(spinner))});
  kit.text(kLoading, 0, 0x1AC, 0x13D, text, kit.colour(kLoadingColour, kTextColour));
}

// One model of the views (`0x266E00`): a request with where it stands and how far it has turned.
void modelRequest(MenuKit& kit, Site site, std::uint32_t view, int index, std::uint32_t number, float x, float y, float yaw) {
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::GarageModel), site, {view, asWord(index), number, bits(x), bits(y), bits(kViewZ), bits(yaw)});
}

// Cases 0x10, 0x12, 0x13: the title, the model at the selection and, while the list slides, the one it left.
void drawModels(MenuKit& kit, const Lists& lists, int count) {
  const std::uint32_t state = kit.word(word::kState);
  kit.word(word::kTimer20) += 1;
  float y = 0.0f, spacing = 100.0f;
  if (state == kViewTrophy) {
    kit.text(kTrophyTitle, 7, 0x18, 0x52, exeText(kTrophyTitleText), kit.colour(kTrophyTitleColour, kTextColour));
    y = 3.0f;
  } else if (state == kViewEngine) {
    kit.text(kEngineTitle, 7, 0x18, 0x52, exeText(kEngineTitleText), kit.colour(kEngineTitleColour, kTextColour));
    kit.text(kEngineDemo, 5, 0x18, 99, exeText(kDemoLine), kit.colour(kEngineDemoColour, kTextColour));
    y = -18.0f;
    spacing = 240.0f;
  } else {
    kit.text(kMedalTitle, 7, 0x18, 0x52, exeText(kMedalTitleText), kit.colour(kMedalTitleColour, kTextColour));
    y = -36.0f;
  }
  const int selected = asInt(kit.word(word::kSelH)), last = asInt(kit.word(word::kSelHPrev));
  const auto number = [&](int index) -> std::uint32_t {
    const std::uint32_t at = asWord(index) % kCarRows;
    if (state == kViewEngine) return carEngine(kit, lists.engines[at]);
    return state == kViewTrophy ? awardModel(true, lists.trophies[at % kAwardRows]) : awardModel(false, lists.medals[at % kAwardRows]);
  };
  modelRequest(kit, kModelSelf, state, selected, number(selected), static_cast<float>(selected) * spacing + 0.0f, y, spin(kit, kModelSpin[0][0], kModelSpin[0][1], kModelSpin[0][2]));
  if (selected == last + 1 && selected > 0)
    modelRequest(kit, kModelLast, state, selected - 1, number(selected - 1), static_cast<float>(last) * spacing + 0.0f, y, spin(kit, kModelSpin[1][0], kModelSpin[1][1], kModelSpin[1][2]));
  if (selected == last - 1 && last < count)
    modelRequest(kit, kModelNext, state, selected + 1, number(selected + 1), static_cast<float>(last) * spacing + 0.0f, y, spin(kit, kModelSpin[2][0], kModelSpin[2][1], kModelSpin[2][2]));
}

// One car of the car view and its reflection (`0x201540` lit by `0x266650`, then mirrored and lit by `0x266730`).
void carRequests(MenuKit& kit, const Lists& lists, int slot, std::size_t which, Site self, Site mirror) {
  const float x = static_cast<float>(slot) * kCarSpacing;
  const float yaw = spin(kit, kCarSpin[which][0], kCarSpin[which][1], kCarSpin[which][2]);
  const float base = kit.exeReal(kCarSpin[which][3]);
  const std::uint32_t row = lists.cars[asWord(slot) % kCarRows];
  for (std::uint32_t reflection = 0; reflection < 2; ++reflection)
    runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::GarageCar), reflection == 0 ? self : mirror, {asWord(slot), row, reflection, bits(x), bits(base), bits(yaw), bits(kViewZ)});
}

// The cars the host loads for the car view (an addition of ours, no call of the game's, as the car select's list set: K8 R1, D1460), from the scene's load on, so that the host loads them while the game's own
// NOW LOADING runs: the class's cars by slot (six at most: D1857) painted in the player's team colours. The course group is 0: the garage has no course (D1858). K8 G2: the engine view's plan names no car
// (`cars` 0): the host's set then holds the engines its `GarageModel` requests name.
void carPlan(MenuKit& kit, const Lists& lists, std::uint32_t cars) {
  std::uint32_t words[8] = {std::min<std::uint32_t>(cars, view::car_set_word::kMost), 0};
  for (std::size_t i = 0; i < cars && i < view::car_set_word::kMost; ++i) words[view::car_set_word::kFirstRow + i] = lists.cars[i];
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::CarListSet), kSiteAddition, {words[0], words[1], words[2], words[3], words[4], words[5], words[6], words[7]});
  runner::teamPaint(kit, kSiteAddition);
}

void platform(MenuKit& kit, Site site, int slot) {
  kit.colour(kPlatformColour, kPlatformColourId);
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::GaragePlatform), site, {bits(static_cast<float>(slot) * kCarSpacing), bits(kViewZ), bits(kPlatformSize), asWord(slot)});
}

// Case 0x11: the titles, the platforms and the cars (the selection's and, while the list slides, the one it left).
void drawCars(MenuKit& kit, const Lists& lists, int count) {
  kit.text(kCarTitle, 7, 0x18, 0x52, exeText(kCarTitleText), kit.colour(kCarTitleColour, kTextColour));
  kit.text(kCarDemo, 5, 0x18, 99, exeText(kDemoLine), kit.colour(kCarDemoColour, kTextColour));
  const int selected = asInt(kit.word(word::kSelH)), last = asInt(kit.word(word::kSelHPrev));
  const bool fromLeft = selected == last + 1 && selected > 0, fromRight = selected == last - 1 && last < count;
  platform(kit, kPlatformSelf, selected);
  if (fromLeft) platform(kit, kPlatformLast, last);
  if (fromRight) platform(kit, kPlatformNext, last);
  carRequests(kit, lists, selected, 0, kCarSelf, kCarSelfMirror);
  if (fromLeft) carRequests(kit, lists, selected - 1, 1, kCarLast, kCarLastMirror);
  if (fromRight) carRequests(kit, lists, selected + 1, 2, kCarNext, kCarNextMirror);
}

// The tail (0x27D5F4): the pad moves the camera in the views (0x1E30848 its distance, 0x1E3084C its tilt, within the view's bounds), the camera's x eases toward the selection, and the camera is set.
void camera(MenuKit& kit, Local& local, float spacing) {
  const std::uint32_t state = kit.word(word::kState);
  float zoom = real(kit.word(word::kWord48)), tilt = real(kit.word(word::kWord4C));
  const std::uint32_t view = state - kViewEngine;
  if (view < 4) {
    const float* bound = kBounds[view];
    const MenuPad& pad = kit.pads().pad[0];
    if (pad.mode == 5) {   // an analog pad: L1 and R1 the distance, the stick's y the tilt
      if ((pad.held & 4) != 0) zoom = zoom < bound[0] ? zoom + kit.exeReal(kAnalogSteps[0]) : zoom + 0.0f;
      if ((pad.held & 8) != 0) zoom = bound[1] < zoom ? zoom - kit.exeReal(kAnalogSteps[1]) : zoom - 0.0f;
      if (pad.stick > 0xA0) tilt = tilt < bound[2] ? tilt + kit.exeReal(kAnalogSteps[2]) : tilt + 0.0f;
      if (pad.stick < 0x60) tilt = bound[3] < tilt ? tilt - kit.exeReal(kAnalogSteps[3]) : tilt - 0.0f;
    } else {   // L1 and L2 the distance, R1 and R2 the tilt
      if ((pad.held & 4) != 0) zoom = zoom < bound[0] ? zoom + kit.exeReal(kDigitalSteps[0]) : zoom + 0.0f;
      if ((pad.held & 1) != 0) zoom = bound[1] < zoom ? zoom - kit.exeReal(kDigitalSteps[1]) : zoom - 0.0f;
      if ((pad.held & 8) != 0) tilt = bound[3] < tilt ? tilt - kit.exeReal(kDigitalSteps[2]) : tilt - 0.0f;
      if ((pad.held & 2) != 0) tilt = tilt < bound[2] ? tilt + kit.exeReal(kDigitalSteps[3]) : tilt + 0.0f;
    }
    kit.word(word::kWord48) = bits(zoom);
    kit.word(word::kWord4C) = bits(tilt);
  }
  const float pitch = tilt + 0.0f;
  const bool cars = state == kViewCar;
  const core::Mat4 turn = core::rotateRows(core::rotationX(pitch), core::identity());
  const core::Vec4 eye = core::transform(turn, core::Vec4{0.0f, cars ? -8.0f : -18.0f, zoom + kit.exeReal(cars ? kCarCameraZ : kModelCameraZ), 1.0f});
  float eased = real(local.easedX);
  eased = eased + (static_cast<float>(asInt(kit.word(word::kSelH))) * spacing - eased) * 0.125f;
  local.easedX = bits(eased);
  if (view < 4) runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::CarCamera), kCamera, {bits(0.0f), bits(pitch), bits(eye.x + eased), bits(eye.y), bits(eye.z + kViewZ), 0});
}

// The camera's x per list item (0x27C6F0's `fVar18`): 150 for the cars (and the car demo's states 0x14 to 0x16), 240 for the engines (and the engine demo's 0x18 to 0x1B), else 100.
float spacingOf(std::uint32_t state) {
  if (state == kViewCar || state - kDemoCarLoad < 3) return kCarSpacing;
  if (state == kViewEngine || state - kDemoEngineWait < 4) return 240.0f;
  return 100.0f;
}

}  // namespace

void drawGarage(MenuKit& kit, Local& local, const Lists& lists, int count) {
  const std::uint32_t state = kit.word(word::kState);
  switch (state) {
    case kCategory: drawCategory(kit); break;
    case kCarClass: break;
    case kViewEngine:
    case kViewTrophy:
    case kViewMedal: drawModels(kit, lists, count); break;
    case kViewCar: drawCars(kit, lists, count); break;
    default: drawLoading(kit); break;
  }
  if (state == kCarSceneLoad || state == kCarLoads || state == kViewCar) carPlan(kit, lists, lists.carCount);
  if (state == kEngineLoads || state == kViewEngine) carPlan(kit, lists, 0);
  camera(kit, local, spacingOf(state));
}

}  // namespace kamata::ui::menu::garage
