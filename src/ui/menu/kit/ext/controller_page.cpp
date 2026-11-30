// The controller page's machine (docs/behaviour/menus/controller1_setup.md): the screen `0x2BA8E0`, the set-up `0x2BA248`, the step `0x2BA538` and the handlers of the type pages, the entering and the leaving. The
// settings states are in controller_settings.cpp, the drawings in controller_page_draw.cpp. Sites are the return addresses of the original's calls (the trace's `ra`).
#include "ui/menu/kit/ext/controller_page.h"

#include <cstring>

#include "ui/menu/kit/ext/card_menu.h"
#include "ui/menu/kit/ext/controller_page_parts.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/options_list.h"

namespace kamata::ui::menu::controller_page {

namespace detail {

void restart(MenuKit& kit, const Page& p, Site site, int entry) {
  race::Animation a = p.animation(entry);
  race::animationRestart(kit, site, entry, a);
  p.store(entry, a);
}

void cue(MenuKit& kit, Site site, std::int32_t number) { kit.sound(site, SoundFn::Cue, {number, 0xFFFF, 0}); }

// 0x20EBF8: the tables of the presets in the executable (`kind`: the row of the live set-up the preset is written to; each row is 8 bytes) and how many presets each has.
void applyPreset(MenuKit& kit, Site site, std::size_t port, std::uint32_t kind, std::uint32_t value) {
  race::helper(kit, site, 0x20EBF8, {static_cast<std::uint32_t>(port), kind, value});
  struct Table {
    std::uint32_t address;
    std::int32_t count;
  };
  constexpr Table kTables[5] = {{0x2E2698, 6}, {0x2E26C8, 0x12}, {0x2E26C8, 0x12}, {0x2E2758, 6}, {0x2E2788, 8}};
  if (kind > 4) return;   // the original's other kinds read the first table without a bound: no caller makes one
  const SetUp live(kit, port);
  std::int32_t preset = static_cast<std::int32_t>(value);
  if (preset > kTables[kind].count - 1) preset = 0;
  const std::uint32_t source = kTables[kind].address + static_cast<std::uint32_t>(preset) * 8;
  for (std::uint32_t i = 0; i < 8; ++i) {
    std::uint8_t byte = static_cast<std::uint8_t>(kit.exeByte(source + i));
    if (kind == 1) {   // row 1 holds the steering's input, whose codes 0x18 to 0x23 are read three lower
      if (static_cast<std::uint32_t>(byte) - 0x18 < 0xC) byte = static_cast<std::uint8_t>(byte - 0x15);
      live.byte(8 + i) = byte;
    } else {
      live.byte(kind * 8 + i) = byte;
    }
  }
}

void keepSetUp(MenuKit& kit, std::size_t port, const SetUp& live) { std::memcpy(kit.record().pad_config[port].data(), live.data(), kSetUpBytes); }

}  // namespace detail

namespace {

using namespace detail;

// ---- Sites ----
constexpr Site kLeaveHint = 0x2BA914;
constexpr Site kFree[kAnimationEntries] = {0x2BA91C, 0x2BA924, 0x2BA92C, 0x2BA934, 0x2BA93C, 0x2BA944};
constexpr Site kStart[kAnimationEntries] = {0x2BA2AC, 0x2BA2C4, 0x2BA2DC, 0x2BA2F4, 0x2BA30C, 0x2BA324};
constexpr Site kList = 0x2BA55C;
constexpr Site kFadeIn = 0x2BA994;
// The restore of a pulled-out pad (`0x2BA538`): the five presets of the found set-up.
constexpr Site kRestorePreset[5] = {0x2BA710, 0x2BA72C, 0x2BA748, 0x2BA764, 0x2BA780};
constexpr Site kRestoreHint = 0x2BA788;
// A type page's handlers: the opening (text, the text timer, the leader lines, the hint set) and the choice (the timer's text, Right, Left, the decision and cancel cues).
struct TypePageSites {
  Site text, timer, lines, hint;
  Site timerStatus, timerText;
  Site rightText, rightCue, rightArrow, rightLines;
  Site leftText, leftCue, leftArrow, leftLines;
  Site decisionCue, cancelCue;
};
constexpr TypePageSites kDigitalSites = {0x2BCFE8, 0x2BCFF0, 0x2BCFF8, 0x2BD000, 0x2BD02C, 0x2BD05C, 0x2BD0A0, 0x2BD0B0, 0x2BD0B8, 0x2BD0C0,
                                         0x2BD0F8, 0x2BD108, 0x2BD110, 0x2BD118, 0x2BD158, 0x2BD1A8};
constexpr TypePageSites kAnalogSites = {0x2BD434, 0x2BD43C, 0x2BD444, 0x2BD44C, 0x2BD47C, 0x2BD4AC, 0x2BD580, 0x2BD590, 0x2BD598, 0x2BD5A0,
                                        0x2BD5D8, 0x2BD5E8, 0x2BD5F0, 0x2BD5F8, 0x2BD4F4, 0x2BD544};
constexpr Site kLeaveFadeA = 0x2BA1D8, kLeaveFadeB = 0x2BA1F8, kLeave = 0x2BA20C;

// ---- The game's numbers ----
constexpr std::uint32_t kPadRecords = 0x368380, kPadRecordStride = 0x90, kMenuBlock = 0x1E30800;
// The machine's states (the table 0x314900 has 26; the ones the machine itself names).
enum State : std::uint32_t {
  kStateEnter = 0, kStateDigital = 1, kStateAnalog = 3, kStateBackTo4 = 8, kState4 = 4, kStateTypeC = 10, kStateTypeD = 0x13, kStateLeave = 25, kStateCount = 26,
};
// A handler's answer.
constexpr std::uint32_t kNext = 1, kNextState = 2, kBack = 4, kToLeave = 8, kDone = 0x10, kToDigital = 0x100, kToAnalog = 0x200, kToTypeC = 0x400, kToTypeD = 0x800;
constexpr std::uint32_t kStepNotSet = 0, kStepRunning = 1, kStepDone = 2;
constexpr int kOptionsScreen = 5;
constexpr std::uint32_t kOptionsList = 2, kOptionsSubList = 1;
constexpr std::uint32_t kSubOpen = 0, kSubRunning = 1, kSubLeaving = 2;
constexpr std::uint16_t kPadRight = 0x2000, kPadLeft = 0x8000;
struct AnimationSetUp {
  std::int32_t start, low, high, step;
};
constexpr AnimationSetUp kAnimationSetUp[kAnimationEntries] = {{0x1E, 0, 0x1E, -1}, {0x1E, 0, 0x1E, -1}, {0x1E, 0, 0x1E, -1}, {0x78, 0, 0x78, -1}, {0x1E, 0, 0x1E, -1}, {0, 0, 0x1E, 1}};

std::uint32_t asWord(std::int32_t v) { return static_cast<std::uint32_t>(v); }
std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// 0x2BA248
void setUp(MenuKit& kit, const Page& p, std::size_t port) {
  p.w[kState] = 0;
  p.w[kHandler] = 0;
  p.rec(kAlpha) = 0x80;
  p.rec(kShown) = asWord(-1);
  p.rec(kChosen) = 0;
  p.rec(kPadType) = asWord(-1);
  p.rec(kFlags) = 0;
  p.rec(kRestored) = 0;
  p.rec(kPort) = static_cast<std::uint32_t>(port);
  for (std::size_t i = 0; i < kAnimationEntries; ++i) {
    const int entry = kFirstEntry + static_cast<int>(i);
    race::Animation a = p.animation(entry);
    const AnimationSetUp& s = kAnimationSetUp[i];
    race::animationStart(kit, kStart[i], entry, a, s.start, s.low, s.high, s.step);
    p.store(entry, a);
  }
  p.rec(kBlock) = kMenuBlock;
  // The port's live set-up, twice: the copy the page edits and the one it found (zeros where the context lends none: a host without the game's pad set-up).
  const SetUp live(kit, port);
  for (std::size_t i = 0; i < kSetUpBytes / 4; ++i) {
    p.rec(kEdited + i) = live.word(i * 4);
    p.rec(kFound + i) = live.word(i * 4);
  }
  p.rec(kPad) = kPadRecords + static_cast<std::uint32_t>(port) * kPadRecordStride;
  p.rec(kPadType) = kit.pads().pad[port].controllerType;
  kit.hintPort(static_cast<int>(port));
}

// 0x2BA970, 0x2BA9C0: state 0.
std::uint32_t enterState(const Context& c) {
  MenuKit& kit = c.kit;
  if (c.page.w[kHandler] == 0) {
    if (kit.word(word::kSubMode) != kSubOpen || kit.fadeInStep(kFadeIn) != 1) return 0;
    kit.word(word::kSubMode) = kSubRunning;
    return kNext;
  }
  switch (c.pad.controllerType) {
    case 0: return kToDigital;
    case 1: case 2: return kToAnalog;
    case 3: return kToTypeC;
    case 4: return kToTypeD;
    default: return kDone;
  }
}

// A type page's two handlers: 0x2BCFC0 and 0x2BD010 (state 1, the digital pads: six types, the setting at +0x44, texts 0xA and 0xB on, flag bit 0) and 0x2BD3F8 and 0x2BD460 (state 3, the analog pads: three
// types, the setting at +0x4C over 8, texts 0x15 and 0x16 on, flag bit 1). They differ in the order of their checks: the digital page takes Right or Left first, then the decision and the cancel button; the analog page
// the decision, the cancel button, then Right and Left (both in one tick).
struct TypePage {
  const TypePageSites& sites;
  std::uint32_t flag;
  int types;
  std::uint32_t textOpening, textFirst;
  bool analog;
};
constexpr TypePage kDigitalPage{kDigitalSites, kFlagDigital, 6, 0xA, 0xB, false};
constexpr TypePage kAnalogPage{kAnalogSites, kFlagAnalog, 3, 0x15, 0x16, true};

void moveType(const Context& c, const TypePage& t, bool right) {
  const Page& p = c.page;
  const std::int32_t shown = asInt(p.rec(kShown));
  p.rec(kShown) = right ? (shown < t.types - 1 ? asWord(shown + 1) : 0) : (shown < 1 ? asWord(t.types - 1) : asWord(shown - 1));
  kit::ext::card::setTextId(c.kit, right ? t.sites.rightText : t.sites.leftText, p.rec(kShown) + t.textFirst);
  cue(c.kit, right ? t.sites.rightCue : t.sites.leftCue, 0);
  restart(c.kit, p, right ? t.sites.rightArrow : t.sites.leftArrow, right ? kRightArrowEntry : kLeftArrowEntry);
  restart(c.kit, p, right ? t.sites.rightLines : t.sites.leftLines, kLinesEntry);
}

std::uint32_t typeState(const Context& c, const TypePage& t) {
  const Page& p = c.page;
  MenuKit& kit = c.kit;
  if (p.w[kHandler] == 0) {
    p.rec(kFlags) |= t.flag;
    p.rec(kShown) = t.analog ? asWord(asInt(p.rec(kAnalogSetting)) / 8) : p.rec(kDigitalSetting);
    kit::ext::card::setTextId(kit, t.sites.text, t.textOpening);
    restart(kit, p, t.sites.timer, kTimerEntry);
    restart(kit, p, t.sites.lines, kLinesEntry);
    hintSet(kit, t.sites.hint, 1);
    return kNext;
  }
  const MenuPad& pad = c.pad;
  if (status(kit, p, t.sites.timerStatus, kTimerEntry) == 2) kit::ext::card::setTextId(kit, t.sites.timerText, p.rec(kShown) + t.textFirst);
  arrows(kit, p);
  if (!t.analog) {
    if ((pad.pressed & kPadRight) != 0) moveType(c, t, true);
    else if ((pad.pressed & kPadLeft) != 0) moveType(c, t, false);
  }
  if (pad.decision != 0) {
    const std::uint32_t kept = p.rec(kShown);
    p.rec(kShown) = asWord(-1);
    p.rec(kFlags) &= ~t.flag;
    p.rec(t.analog ? kChosen : kDigitalSetting) = kept;
    cue(kit, t.sites.decisionCue, 2);
    return kNextState;
  }
  if (pad.cancel != 0 || kit.pads().pad[0].cancel != 0) {
    p.rec(kShown) = asWord(-1);
    p.rec(kFlags) &= ~t.flag;
    cue(kit, t.sites.cancelCue, 1);
    return kBack;
  }
  if (t.analog) {
    if ((pad.pressed & kPadRight) != 0) moveType(c, t, true);
    if ((pad.pressed & kPadLeft) != 0) moveType(c, t, false);
  }
  return 0;
}
std::uint32_t digitalState(const Context& c) { return typeState(c, kDigitalPage); }
std::uint32_t analogState(const Context& c) { return typeState(c, kAnalogPage); }

// 0x2BA1C0, 0x2BA1E8: state 25, the leaving.
std::uint32_t leaveState(const Context& c) {
  MenuKit& kit = c.kit;
  if (c.page.w[kHandler] == 0) {
    kit.word(word::kSubMode) = kSubLeaving;
    kit.fadeOutStep(kLeaveFadeA);   // its answer is not read: the next handler fades on
    return kNext;
  }
  if (!kit.fadeOutStep(kLeaveFadeB)) return 0;
  kit.enterScreen(kLeave, kOptionsScreen, -1, 0);
  kit.word(word::kSubMode) = kOptionsSubList;
  kit.word(word::kState) = kOptionsList;
  kit.word(word::kSelV) = c.page.rec(kPort);
  return kDone;
}

// The table 0x314900: each state's handlers (a state's pair or triple is one function here, which the handler word tells apart). The states 10 to 24 (the pads of types 3 and 4) are not ported: null.
constexpr StateHandler kStates[kStateCount] = {enterState,     digitalState, saveDigitalState, analogState,   variantState, steeringState, throttleState, brakeState, vibrationState,
                                               saveAnalogState, nullptr,      nullptr,          nullptr,       nullptr,      nullptr,       nullptr,       nullptr,    nullptr,
                                               nullptr,        nullptr,      nullptr,          nullptr,       nullptr,      nullptr,       nullptr,       leaveState};

// The state a handler's answer leads to (0x2BA538's tail), or none (the answer moves to the next handler, finishes the page or does nothing).
bool transition(std::uint32_t state, std::uint32_t answer, std::uint32_t& next) {
  if ((answer & kNextState) != 0) next = state + 1;
  else if ((answer & kBack) != 0) next = (state == kStateDigital || state == kStateAnalog || state == kStateTypeC || state == kStateTypeD) ? kStateLeave : state == kStateBackTo4 ? kState4 : state - 1;
  else if ((answer & kToLeave) != 0) next = kStateLeave;
  else if ((answer & kToDigital) != 0) next = kStateDigital;
  else if ((answer & kToAnalog) != 0) next = kStateAnalog;
  else if ((answer & kToTypeC) != 0) next = kStateTypeC;
  else if ((answer & kToTypeD) != 0) next = kStateTypeD;
  else return false;
  return true;
}

// The pad was pulled out or changed: the set-up the page found goes back to the live one and its five presets are applied again, then the page leaves.
void restoreFound(MenuKit& kit, const Page& p, const SetUp& live) {
  std::memcpy(live.data(), &p.recByte(kFound * 4), kSetUpBytes);
  const std::size_t port = p.port();
  for (std::uint32_t kind = 0; kind < 5; ++kind) applyPreset(kit, kRestorePreset[kind], port, kind, live.word(0x28 + kind * 4));
  hintSet(kit, kRestoreHint, 0);
  p.rec(kRestored) = 1;
}

// 0x2BA538
Outcome machineStep(MenuKit& kit, const Page& p) {
  options::slidingList(kit, asInt(p.rec(kPort)), kList);
  const std::uint32_t state = p.w[kState];
  const MenuPad& own = kit.pads().pad[p.port()];
  // The handler sees port 0's cancel word or-ed into the port's.
  MenuPad pad = own;
  pad.cancel = static_cast<std::uint16_t>(own.cancel | kit.pads().pad[0].cancel);
  const SetUp live(kit, p.port());
  const Context context{kit, p, pad, live};
  if (state >= kStateCount || kStates[state] == nullptr) return {Outcome::Kind::Unported, state};
  const std::uint32_t answer = kStates[state](context);
  leaderLines(kit, p);
  page(kit, p);
  const std::int32_t type = asInt(own.mode) == -1 ? -1 : asInt(own.controllerType);
  if (type != asInt(p.rec(kPadType)) && asInt(p.rec(kPadType)) != -1 && p.rec(kRestored) == 0) {
    restoreFound(kit, p, live);
    p.w[kState] = kStateLeave;
    p.w[kHandler] = 0;
    return {};
  }
  if ((answer & kNext) != 0) {
    p.w[kHandler] += 1;
    return {};
  }
  std::uint32_t next = 0;
  if (transition(state, answer, next)) {
    p.w[kState] = next;
    p.w[kHandler] = 0;
  } else if ((answer & kDone) != 0) {
    p.w[kStep] = kStepDone;
    kit.hintPort(0);
  }
  return {};
}

}  // namespace

// 0x2BA8E0(port)
Outcome step(MenuKit& kit, std::uint32_t* pool, int port) {
  const Page p{pool};
  // The hint strip's step of the animation table (`0x2B6AC0`, in the prelude before the screen): entries 2 to 7 are this pool's (register D1771).
  for (int e = kFirstEntry; e < kFirstEntry + static_cast<int>(kAnimationEntries); ++e) {
    race::Animation a = p.animation(e);
    race::animationAdvance(a);
    p.store(e, a);
  }
  if (p.w[kStep] == kStepNotSet) {
    setUp(kit, p, port == 1 ? 1 : 0);
    p.w[kStep] = kStepRunning;
    return {};
  }
  const Outcome outcome = machineStep(kit, p);
  if (outcome.kind != Outcome::Kind::Running) return outcome;
  if (p.w[kStep] == kStepDone) {
    p.w[kStep] = kStepNotSet;
    hintSet(kit, kLeaveHint, 2);
    for (std::size_t i = 0; i < kAnimationEntries; ++i) {
      const int entry = kFirstEntry + static_cast<int>(i);
      race::Animation a = p.animation(entry);
      race::animationFree(kit, kFree[i], entry, a);
      p.store(entry, a);
    }
  }
  return {};
}

}  // namespace kamata::ui::menu::controller_page
