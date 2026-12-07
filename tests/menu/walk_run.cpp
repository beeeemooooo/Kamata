#include "menu/walk_run.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include <span>

#include "career/codec.h"
#include "career/record_layout.h"
#include "career/recording_save_store.h"
#include "career/rules/distance.h"
#include "menu/store_feed.h"
#include "ui/menu/kit/ext/controller_page.h"
#include "ui/menu/kit/ext/ending_state.h"
#include "ui/menu/kit/ext/vs_names.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/machine/menu_machine.h"
#include "ui/menu/screens/factory/factory.h"
#include "ui/menu/screens/garage/garage.h"
#include "ui/menu/screens/load_game/load_game.h"
#include "ui/menu/screens/music_player/music_player.h"
#include "ui/menu/screens/options_menu/options_menu.h"
#include "ui/menu/screens/pause_game/pause_game.h"
#include "ui/menu/screens/replay_offer/replay_offer.h"
#include "ui/menu/screens/screen_position/screen_position.h"
#include "ui/menu/screens/sound_setup/sound_setup.h"
#include "view/menu_calls.h"

namespace kamata::menutest {

namespace {

using namespace kamata::ui::menu;
using view::MenuPrimitive;

// The oracle's writer reads at most this many bytes behind a text pointer (a string stops after its zero): a longer text has no terminator in the trace (docs/formats/MENU_TRACE.md, "Pointer reads").
constexpr std::size_t kTraceTextCap = 64;

// Cuts a text the kit made to what the trace can hold: a trace string without a terminator is a text of kTraceTextCap bytes or more.
void capToTrace(std::string& ours, const std::vector<std::uint8_t>& pointed) {
  if (!pointed.empty() && pointed.back() != 0 && ours.size() > pointed.size()) ours.resize(pointed.size());
}

std::string hex(std::uint32_t v) {
  char b[16];
  std::snprintf(b, sizeof b, "%08X", v);
  return b;
}

// ---- The trace's functions, by address, as the kit's primitives -----------------------------------------------------------------------------------------------------------------------------------------------------
struct PrimitiveAddress {
  std::uint32_t address;
  MenuPrimitive primitive;
};
constexpr PrimitiveAddress kPrimitives[] = {
    {0x258048, MenuPrimitive::ColourFetch}, {0x2583F0, MenuPrimitive::Gauge},        {0x250458, MenuPrimitive::Text},          {0x257F00, MenuPrimitive::ColourFade},
    {0x24C0D8, MenuPrimitive::Sprite},      {0x250788, MenuPrimitive::TextWidth},    {0x257EB0, MenuPrimitive::ColourSave},    {0x257FE0, MenuPrimitive::ColourRestore},
    {0x259920, MenuPrimitive::GradientLine},{0x250720, MenuPrimitive::TextShadow},   {0x276A18, MenuPrimitive::TextFaded},     {0x2585D8, MenuPrimitive::GaugeEased},
    {0x259E30, MenuPrimitive::FadeOutStep}, {0x250848, MenuPrimitive::LayoutBlock},  {0x2599F0, MenuPrimitive::Fill},          {0x259420, MenuPrimitive::Letters3d},
    {0x259EF0, MenuPrimitive::FadeInStep},  {0x24C398, MenuPrimitive::SpriteWidth},  {0x274810, MenuPrimitive::Unnamed274810}, {0x276920, MenuPrimitive::Unnamed276920},
    {0x251230, MenuPrimitive::TextId},      {0x2C09A8, MenuPrimitive::HintSet},      {0x24D388, MenuPrimitive::EnterScreen},   {0x24D3C0, MenuPrimitive::ListConfirm},
    {0x24D410, MenuPrimitive::ListCancel},  {0x24D460, MenuPrimitive::ListNav},      {0x274120, MenuPrimitive::ResourceLoad},
    // logged since trace version 2: the drawing version 1 did not show
    {0x258080, MenuPrimitive::DrawState},   {0x275DB0, MenuPrimitive::LinePacket},   {0x275AA8, MenuPrimitive::DotLattice},
    // logged since k8-w1-v6 (K8 K5): the information box's typed line and its glyphs
    {0x250F28, MenuPrimitive::InfoLine},    {0x2508A8, MenuPrimitive::InfoGlyph},
};
static_assert(sizeof(kPrimitives) / sizeof(kPrimitives[0]) == view::kMenuPrimitiveCount + 3);   // the compared range plus the three logged since version 2 (the two of K5 are in the compared range)

// Whether the oracle logs the primitive (version 2): then it is compared. DirectPacket is the one the trace cannot show.
bool oracleLogs(MenuPrimitive primitive) {
  for (const PrimitiveAddress& p : kPrimitives)
    if (p.primitive == primitive) return true;
  return false;
}

bool primitiveOf(std::uint32_t address, MenuPrimitive& out) {
  for (const PrimitiveAddress& p : kPrimitives)
    if (p.address == address) {
      out = p.primitive;
      return true;
    }
  return false;
}

// The position of the string argument of the primitives that take one, or -1.
int textArgument(MenuPrimitive p) {
  switch (p) {
    case MenuPrimitive::Text:
    case MenuPrimitive::TextShadow: return 3;
    case MenuPrimitive::Letters3d: return 0;
    case MenuPrimitive::TextWidth: return 1;
    default: return -1;
  }
}

// What the oracle made in one tick, as the kit's calls: the primitives in order with their ints, the sound calls the menu code made, and the draws.
struct ExpectedCall {
  MenuPrimitive primitive = MenuPrimitive::ColourFetch;
  std::uint32_t site = 0;
  std::vector<std::uint32_t> ints;
  std::vector<std::uint8_t> pointed;   // what the call's first pointer read saw (a fill's rectangle, a string); version 2
  bool hasPointed = false;
};
struct ExpectedSound {
  std::uint32_t function = 0;
  std::uint32_t site = 0;
  std::vector<std::uint32_t> ints;
  std::int32_t v0 = 0;   // what the call returned (version 2)
  std::vector<std::uint32_t> draws;   // the sites of the library's random draws the call made (the bank set's)
};
// A call of the loader's functions the menus poll (`LoaderFn`): the recording services answer the kit's poll from it.
struct ExpectedPoll {
  std::uint32_t function = 0;
  std::uint32_t site = 0;
  bool hasReturn = false;
  std::int32_t v0 = 0;
  std::vector<std::uint32_t> ints;
};
// A call of the game's memory-card wrappers with what it returned (the wrappers `0x2A87A8` and the rest of the card library, a second wrapper of kind S in the traces since k8-w1-v7).
struct ExpectedCard {
  std::uint32_t function = 0;
  std::uint32_t site = 0;
  std::vector<std::uint32_t> ints;
  std::int32_t v0 = 0;
};
// A call of a function the screen draws through `kit::ext::race::helper` (a row's `helpers` line): the trace's kind W or V record with its arguments.
struct ExpectedHelper {
  std::uint32_t function = 0;
  std::uint32_t site = 0;
  std::vector<std::uint32_t> ints, floats;
};
struct ExpectedTick {
  bool hasDistance = false;           // the tick holds the race's distance step `0x24D008` (kind V, after the scope): its argument
  std::int32_t distance = 0;
  std::uint32_t raceSlots = 0;        // the colour slots the race's own calls saved after the scope (bit per slot): the end-of-tick compare of the slots leaves them out
  bool inScope = true;               // a scoped row (`scope`): the tick holds a call of the scope's function; the other ticks are the race's alone
  std::vector<ExpectedHelper> helpers;
  std::vector<ExpectedCall> calls;
  std::vector<ExpectedCard> cards;
  std::vector<ExpectedSound> sounds;
  std::vector<ExpectedPoll> polls;       // every call of the loader functions (for the answers)
  std::vector<ExpectedPoll> menuPolls;   // the polls the menu code made, which the kit's `loader` calls must equal (function, site, arguments)
  std::vector<std::uint32_t> drawSites;
  std::vector<std::uint32_t> drawStates;   // the library generator's state before each draw (same order as `drawSites`): the recording services answer a draw with what the library returned
  std::string error;   // the tick holds something the comparison cannot map
};

// The sound library's own code: a call made from inside it is the library's, not the menu's (the music start calls `0x2A1010`).
constexpr std::uint32_t kSoundLibraryFirst = 0x296000;
constexpr std::uint32_t kSoundLibraryLast = 0x2A2000;
constexpr std::uint32_t kVoiceRequest = 0x2963F0;
constexpr std::uint32_t kHintStripFirst = 0x2C09B8, kHintStripEnd = 0x2C0D98;   // the hint strip's code (`0x2C09B8` up to the next function): its animation calls are the kit strip's (K8 U4b)
constexpr std::uint32_t kStackFirst = 0x01F00000;   // the guest stack: a text argument that points at a copy on it
constexpr std::uint32_t kStackLast = 0x02000000;
constexpr std::uint32_t kFormatBuffer = 0x1E2F550;   // the game's shared sprintf buffer: text argument of every formatted string (U1a, request docs/status/k8/requests/u1a-formatted-text.md)
constexpr std::size_t kComparedBlockWords = 50;   // 0x1E30800 to 0x1E308C7
constexpr std::uint32_t kRecordName = 0x1E2D160;   // the career record's long name in RAM: the profile strip's 3D letters take it by address
constexpr std::uint32_t kRecordShortName = 0x1E2D174;   // the driver's name (the name entry draws it in 3D letters by address)
constexpr std::uint32_t kSaveBuffer = 0x1E40E40, kSaveBufferSize = 0x69E0;   // the card's data file in RAM: a name drawn from a slot of it is a pointer into it
constexpr std::uint32_t kGlyphAdvanceTable = 0x309134, kProfileScale = 0x33370C;
constexpr std::uint32_t kStreamEchoSite = 0x00FFF000;   // the oracle's workload patch (`0x29A508`) calls `0x2A07C8` with this return address wherever the game starts or ends the stream wait

// The card library's wrappers (the trace's kind C, and kind S for the second record that carries the return value).
bool isCardWrapper(std::uint32_t address) {
  switch (address) {
    case 0x2A87A8: case 0x2A89A8: case 0x2A8BF8: case 0x2A8F40: case 0x2A9030: case 0x2A92E0: case 0x2A9838: case 0x2ABC18: case 0x2A95A0: case 0x2A94B8: case 0x2A99F8: case 0x2AAA60: return true;
    default: return false;
  }
}

// The status report's polls: the card-ready query, the voice's file load (`0x2A00D8`), the file polls and the library load of the car's model (traces made for W7 log them as kind W: their arguments, not their answers).
bool isStatusPoll(std::uint32_t address) { return address == 0x297FE0 || address == 0x2A00D8 || address == 0x293950 || address == 0x274240; }

// K8 G1: the garage's engine reads `0x222258(status, file, heap)`, polled from the garage's dispatcher case `0x27B138` itself (other callers, the library's loads and the car select's course data, are not this
// poll): a file poll like `0x2937C0`, busy while the next poll at the site asks for the same file, the file number compared (the W15 traces log it as kind W).
constexpr std::uint32_t kRaceAnimationFirst = 0x1DABF38, kRaceAnimationLast = 0x1DABF4C;   // the race's animation table words: the race steps them once after the pause's scope ends
constexpr std::size_t kStripWordsBeforeAnimation = 11;   // the strip's words before the animation flags (the strip record's 11 words; the animation is the table's entry 0)
constexpr std::uint32_t kGarageFileRead = 0x222258;
constexpr std::uint32_t kGarageFirst = 0x27B138, kGarageEnd = 0x27C248;
bool isGarageFileRead(std::uint32_t address, std::uint32_t site) { return address == kGarageFileRead && site >= kGarageFirst && site < kGarageEnd; }

// K8 ending: the menus' loader `0x24C838(mode)` the Grand Prix runner's leave polls once a tick from `0x282924` until it is done (every other call of it, from the entry handler and the runner's next round, is not
// polled by the kit): a poll like the status report's, its argument compared, busy while the next tick polls the same site.
constexpr std::uint32_t kMenusLoad = 0x24C838, kMenusLoadSite = 0x282924, kMenusLoaderFirst = 0x24C838, kMenusLoaderEnd = 0x24D1D8;   // the loader's code runs to the entry handler `0x24D1D8`
constexpr std::uint32_t kLoaderHelperFirst = 0x257E28, kLoaderHelperEnd = 0x257E80;                                        // the resource load helper `0x257E28` the loader (and the race's) calls
bool isMenusLoadPoll(std::uint32_t address, std::uint32_t site) { return address == kMenusLoad && site == kMenusLoadSite; }

// The functions a `MenuServices::loader` poll stands for.
bool isLoaderPoll(std::uint32_t address) {
  if (isStatusPoll(address)) return true;
  switch (static_cast<LoaderFn>(address)) {
    case LoaderFn::ResourceLoad:
    case LoaderFn::FileLoad:
    case LoaderFn::JobsWait:
    case LoaderFn::LoadDone: return true;
    default: return false;   // StreamWait: the echo below
  }
}

bool insideSoundLibrary(std::uint32_t site) { return site >= kSoundLibraryFirst && site < kSoundLibraryLast; }

// A sound call at `site` the walk compares: one from outside the sound library, or from one of the library sites the row's screen stands for (`library-sound`, walk_table.h).
bool comparedSoundSite(std::uint32_t site, const std::vector<std::uint32_t>& librarySounds) {
  return !insideSoundLibrary(site) || std::find(librarySounds.begin(), librarySounds.end(), site) != librarySounds.end();
}

// Which of the trace's sound calls the menu code made: not another thread's, not made from inside the sound library (but at the row's `library-sound` sites), and not the voice request that the cue tail-calls with
// the cue's own return address.
class SoundFilter {
 public:
  explicit SoundFilter(const std::vector<std::uint32_t>& librarySounds) : librarySounds_(librarySounds) {}
  bool keep(const TraceCall& call, std::uint32_t address) {
    if ((call.flags & 1) != 0) return false;
    const bool tail = address == kVoiceRequest && havePrevious_ && previousSite_ == call.returnAddress;
    havePrevious_ = true;
    previousSite_ = call.returnAddress;
    return !tail && comparedSoundSite(call.returnAddress, librarySounds_);
  }

 private:
  const std::vector<std::uint32_t>& librarySounds_;
  bool havePrevious_ = false;
  std::uint32_t previousSite_ = 0;
};

// `menusReload`: the row covers the menus' reload after the ending (`menus-reload`, walk_table.h); only then are the loader's own calls left out.
// The race loader's own work after the screen's poll (`race-load`): what it keeps is a call returning into the screen's code or at a kept site.
bool keptAfterRaceLoad(const WalkRow::RaceLoad& raceLoad, std::uint32_t site) {
  return (site >= raceLoad.first && site < raceLoad.end) || std::find(raceLoad.keepSites.begin(), raceLoad.keepSites.end(), site) != raceLoad.keepSites.end();
}

ExpectedTick expectedOf(const MenuTrace& trace, const TraceTick& tick, const WalkFile& walk, const std::vector<std::uint32_t>& pollSites, bool menusReload, const WalkRow::Scope& scope = {},
                        const std::vector<std::uint32_t>& helperAddresses = {}, const std::vector<std::uint32_t>& librarySounds = {}, const WalkRow::RaceLoad& raceLoad = {}) {
  ExpectedTick out;
  std::map<std::size_t, int> kept;   // per oracle-extra rule: the calls kept so far this tick
  SoundFilter sounds(librarySounds);
  bool afterMenusLoad = false;   // the tick's menus' loader poll has been seen
  bool afterRaceLoad = false;    // the tick's race loader poll has been seen (`race-load`)
  int lastSound = -1;   // the kept sound call the following library draws belong to, until a primitive call comes
  const bool scoped = scope.entry != 0;
  bool active = !scoped, ended = false;   // a scoped row keeps only the events from the scope function's entry to the epilog's kick, and the epilog's own calls after it
  out.inScope = !scoped;
  for (const TraceEvent& event : tick.events) {
    if (scoped && !event.isDraw) {   // the race's distance step, wherever the tick holds it
      const TraceCall& step = tick.calls[event.index];
      if (trace.functions()[step.function].address == 0x24D008 && !step.ints.empty()) {
        out.hasDistance = true;
        out.distance = static_cast<std::int32_t>(step.ints[0]);
      }
    }
    if (scoped) {
      if (!event.isDraw) {
        const TraceCall& marker = tick.calls[event.index];
        const std::uint32_t address = trace.functions()[marker.function].address;
        if (address == scope.entry && (marker.flags & 1) == 0) {
          active = true;
          ended = false;
          out.inScope = true;
          continue;
        }
        if (active && address == scope.endFunction && marker.returnAddress == scope.endSite) {
          active = false;
          ended = true;
          continue;
        }
        if (!active && ended && std::find(scope.tailSites.begin(), scope.tailSites.end(), marker.returnAddress) == scope.tailSites.end()) {
          // The race's own HUD saves colour entries into the kit's slots after the scope (a Free Run's lap and time text); the slot is the race's, not the screen's.
          if (trace.functions()[marker.function].name == "colour_copy_a" && !marker.ints.empty() && marker.ints[0] < kColourSlots) out.raceSlots |= 1u << marker.ints[0];
          continue;
        }
        if (!active && !ended) continue;
      } else if (!active) {
        continue;
      }
    }
    if (afterRaceLoad && (event.isDraw || !keptAfterRaceLoad(raceLoad, tick.calls[event.index].returnAddress))) continue;   // the loader's own work (`race-load`)
    if (event.isDraw) {
      const std::uint32_t site = tick.draws[event.index].returnAddress;
      out.drawSites.push_back(site);
      out.drawStates.push_back(tick.draws[event.index].stateBefore);
      // A draw the sound library makes right after a sound call (the bank set's, inside the call) belongs to that call: the recording services make it with the call.
      if (lastSound >= 0 && site >= kSoundLibraryFirst && site < kSoundLibraryLast) out.sounds[static_cast<std::size_t>(lastSound)].draws.push_back(site);
      continue;
    }
    const TraceCall& call = tick.calls[event.index];
    const TraceFunction& fn = trace.functions()[call.function];
    if ((call.flags & 1) != 0) continue;   // another thread's
    // D1773, a `race-load` row only: the screen's poll of the race loader, whose logged `v0` is not its answer (the poll is busy while the next tick polls the same site).
    if (raceLoad.on() && fn.address == static_cast<std::uint32_t>(LoaderFn::RaceLoad) && call.returnAddress == raceLoad.site) {
      const ExpectedPoll poll{fn.address, call.returnAddress, false, 0, {}};
      out.polls.push_back(poll);
      out.menuPolls.push_back(poll);
      afterRaceLoad = true;
      continue;
    }
    // K8 ending, a `menus-reload` row only: what the menus' loader `0x24C838` does inside (its music stop, its resource loads and file reads) is the host's load, not the screen's: the kit stands for it by the one poll.
    if (menusReload && ((call.returnAddress >= kMenusLoaderFirst && call.returnAddress < kMenusLoaderEnd) || (afterMenusLoad && call.returnAddress >= kLoaderHelperFirst && call.returnAddress < kLoaderHelperEnd))) continue;
    // And what the library does for it: the loader's reseed and voice bank load (`0x2A00D8` from the sound library's code) after its poll.
    if (menusReload && afterMenusLoad && call.returnAddress >= kSoundLibraryFirst && call.returnAddress < kSoundLibraryLast) continue;
    if (isMenusLoadPoll(fn.address, call.returnAddress)) afterMenusLoad = true;
    if ((fn.kind == 'W' || fn.kind == 'V') && std::find(helperAddresses.begin(), helperAddresses.end(), fn.address) != helperAddresses.end()) {
      // A helper the 3D-letters primitive `0x259420` calls for each glyph (from its own code, 0x259420 to its return at 0x25967C) is the primitive's, which the row compares as one call, not a helper call of the screen.
      // K8 U4b: so is the animation table's use by the hint strip `0x2C09B8` (its entry 0, from its own code up to `0x2C0D98`): the kit's strip models it and compares it as its state, not as helper calls.
      const bool strips = call.returnAddress >= kHintStripFirst && call.returnAddress < kHintStripEnd;
      if ((call.returnAddress < 0x259420 || call.returnAddress >= 0x259680) && !strips) out.helpers.push_back(ExpectedHelper{fn.address, call.returnAddress, call.ints, call.floats});
      continue;
    }
    // K8 U4: the sound driver's option calls (`SoundFn::OptionLevel`, `OptionStereo`), logged as kind V since W2, are sound calls of the screen where the row does not name them as helpers (the pause still draws them
    // as helpers).
    if ((fn.kind == 'W' || fn.kind == 'V') && (fn.address == static_cast<std::uint32_t>(SoundFn::OptionLevel) || fn.address == static_cast<std::uint32_t>(SoundFn::OptionStereo))) {
      if (sounds.keep(call, fn.address)) {
        out.sounds.push_back(ExpectedSound{fn.address, call.returnAddress, call.ints, static_cast<std::int32_t>(call.v0), {}});
        lastSound = static_cast<int>(out.sounds.size()) - 1;
      }
      continue;
    }
    const bool garageRead = isGarageFileRead(fn.address, call.returnAddress);
    const bool menusLoad = isMenusLoadPoll(fn.address, call.returnAddress);
    if (isLoaderPoll(fn.address) || garageRead || menusLoad) out.polls.push_back(ExpectedPoll{fn.address, call.returnAddress, call.hasReturn, static_cast<std::int32_t>(call.v0), call.ints});
    // The polls the menu code itself makes: the resource load, the file read polled from the screen's code (not the loader's own reads inside 0x274120), and the stream wait's start and end.
    // A file poll from the game's library (below 0x230000, or the voice's from 0x29FF78) is the library's own unless the row names its site (`polls`): a screen that stands for a library routine makes those polls itself.
    const bool modelled = std::find(pollSites.begin(), pollSites.end(), call.returnAddress) != pollSites.end();
    const bool insideResourceLoad = (call.returnAddress >= 0x274120 && call.returnAddress < 0x274400) || (call.returnAddress < 0x230000 && !modelled) || (call.returnAddress >= 0x29F000 && call.returnAddress < kSoundLibraryLast);
    if (fn.address == static_cast<std::uint32_t>(LoaderFn::ResourceLoad) || (fn.address == static_cast<std::uint32_t>(LoaderFn::FileLoad) && !insideResourceLoad) || isStatusPoll(fn.address) || garageRead || menusLoad)
      out.menuPolls.push_back(ExpectedPoll{fn.address, call.returnAddress, call.hasReturn, static_cast<std::int32_t>(call.v0), call.ints});
    else if (fn.address == 0x29A630 || fn.address == 0x29A670 || (fn.address == 0x29A508 && (call.returnAddress < 0x29A500 || call.returnAddress >= 0x29A700)))   // the stream wait's starts; and a direct call of the wait itself (the voice load's), not the starts' own
      out.menuPolls.push_back(ExpectedPoll{static_cast<std::uint32_t>(LoaderFn::StreamWait), call.returnAddress, false, 0, {}});
    if (fn.kind == 'P') {
      MenuPrimitive primitive;
      if (!primitiveOf(fn.address, primitive)) {
        out.error = "the trace logs a primitive (" + fn.name + " at " + hex(fn.address) + ") that the kit has no enumerator for";
        return out;
      }
      bool drop = false;
      for (std::size_t r = 0; r < walk.extras.size(); ++r) {
        const OracleExtra& extra = walk.extras[r];
        if (extra.function == fn.name && extra.site == call.returnAddress && kept[r]++ >= extra.keep) drop = true;
      }
      if (drop) continue;
      ExpectedCall expected{primitive, call.returnAddress, call.ints, {}, !call.pointed.empty()};
      if (!call.pointed.empty()) expected.pointed = call.pointed[0];
      out.calls.push_back(std::move(expected));
    } else if (fn.kind == 'S' && isCardWrapper(fn.address)) {
      // A card wrapper logged as a second wrapper of kind S, so that its return value is in the trace (k8-w1-v7 and later; the kind C record of the same call has none).
      out.cards.push_back(ExpectedCard{fn.address, call.returnAddress, call.ints, static_cast<std::int32_t>(call.v0)});
    } else if (fn.kind == 'S') {
      if (sounds.keep(call, fn.address)) {
        out.sounds.push_back(ExpectedSound{fn.address, call.returnAddress, call.ints, static_cast<std::int32_t>(call.v0), {}});
        lastSound = static_cast<int>(out.sounds.size()) - 1;
      }
    }
    if (fn.kind == 'P') lastSound = -1;
  }
  return out;
}

// ---- The tables the kit reads, from the executable --------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kGaugeTable = 0x32B9F8;
constexpr std::uint32_t kGaugeDivider = 0x333410;
constexpr std::uint32_t kAdvanceTable = 0x306D70;   // 0x60 bytes a font (font % 12), indexed by the character
constexpr std::uint32_t kNarrowTable = 0x3072D0;    // a short a font: the width of a character in the narrow mode

class ExeMetrics : public TextMetrics {
 public:
  explicit ExeMetrics(const ExeImage& exe) : exe_(exe) {}
  std::int32_t width(std::uint32_t font, std::uint32_t textRef) const override {
    std::string text;
    if ((textRef & 0xC0000000u) == 0x40000000u && pool != nullptr) {
      text = evaluate(textRef & 0x3FFFFFFFu);   // a format record of the frame's text pool (U1b, request u1b-formatted-text)
    } else if ((textRef & 0xC0000000u) == 0xC0000000u) {
      text = label(textRef);   // a label the game builds on its stack: read from the function's code
    } else if ((textRef & 0xC0000000u) == 0x80000000u) {   // a stack copy (`stackCopyOfExeText`, or `stackSlotText` at a known slot): the executable's text it was copied from (the address is below 4 MB)
      text = exeString(textRef & 0x3FFFFFu);
    } else if ((textRef & 0xC0000000u) != 0) {   // anything else tagged: the text is not known here
      ++unresolved_;
      return 0;
    } else {
      text = exeString(textRef);
    }
    const std::uint32_t row = font % 12;
    std::int32_t total = 0;
    bool narrow = false;
    for (const char ch : text) {
      const std::uint8_t c = static_cast<std::uint8_t>(ch);
      if (c == 7) narrow = !narrow;
      else if (narrow) total += -4 + exe_.u16(kNarrowTable + row * 2);
      else total += static_cast<std::int8_t>(exe_.u8(kAdvanceTable + row * 0x60 + c));
    }
    return total;
  }

  // The text of an inline label word (view::text_ref::inlineLiteral): the labels the function builds on its stack from constants, read from the executable's code (`readInlineLabels`); slot s is the s-th label.
  std::string label(std::uint32_t word) const {
    const std::uint32_t function = word & 0x3FFFFFu, slot = (word >> 22) & 0xFFu;
    // A slot of 0x80 and up (`inlineLabel(entry, 0x80 + s)`) is a text the code builds in the game's shared buffer from the address `entry` on (the card screens' messages); below it, a label on the stack.
    const bool buffer = slot >= 0x80;
    auto& cache = buffer ? bufferLabels_ : labels_;
    auto found = cache.find(function);
    if (found == cache.end()) found = cache.emplace(function, buffer ? readBufferLabels(exe_, function) : readInlineLabels(exe_, function)).first;
    const std::uint32_t index = buffer ? slot - 0x80 : slot;
    return index >= 1 && index <= found->second.size() ? found->second[index - 1] : std::string();
  }

  // Where an inline label (a stack label, slot below 0x80) starts on the function's stack: two labels drawn from one function lie that far apart on the guest's stack (K8 U4: the sound page's labels are 6 bytes apart).
  // -1 when the slot is beyond the runs.
  std::int64_t labelOffset(std::uint32_t word) const {
    const std::uint32_t function = word & 0x3FFFFFu, slot = (word >> 22) & 0xFFu;
    auto found = labelOffsets_.find(function);
    if (found == labelOffsets_.end()) found = labelOffsets_.emplace(function, readInlineLabelOffsets(exe_, function)).first;
    return slot >= 1 && slot <= found->second.size() ? static_cast<std::int64_t>(found->second[slot - 1]) : -1;
  }

  // A text word of the pool's records: a pool text, an inline label or an executable text.
  std::string part(std::uint32_t word) const {
    if ((word & 0xC0000000u) == 0x40000000u) return evaluate(word & 0x3FFFFFFFu);
    if ((word & 0xC0000000u) == 0xC0000000u) return label(word);
    return exeString(word & 0x3FFFFFFFu);
  }

  std::string exeString(std::uint32_t at) const {
    std::string s;
    for (std::uint8_t c = exe_.u8(at); c != 0 && s.size() < 256; c = exe_.u8(++at)) s.push_back(static_cast<char>(c));
    return s;
  }

  // The pool record `kit::ext::u1b::bufferText` writes: 0x01, format address (u32), argument count, then a tag ('s' text word, 'd' integer) and a u32 each. Evaluated with the format's own conversions.
  std::string evaluate(std::uint32_t offset) const {
    const std::vector<char>& p = *pool;
    const auto u32 = [&](std::size_t at) { return static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[at])) | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[at + 1])) << 8) | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[at + 2])) << 16) | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[at + 3])) << 24); };
    if (offset + 2 <= p.size() && p[offset] == 2) {   // a join record (`joinText`, kit/text_ref.h): the parts concatenated, each an executable text or another pool word
      std::string joined;
      const std::size_t parts = static_cast<std::uint8_t>(p[offset + 1]);
      for (std::size_t i = 0; i < parts && offset + 2 + (i + 1) * 4 <= p.size(); ++i) {
        joined += part(u32(offset + 2 + i * 4));
      }
      return joined;
    }
    if (offset + 6 <= p.size() && p[offset] == 3) {   // a cut record (`cutText`): the first n characters of a text
      std::string cut = part(u32(offset + 2));
      cut.resize(std::min<std::size_t>(cut.size(), static_cast<std::uint8_t>(p[offset + 1])));
      return cut;
    }
    if (offset < p.size() && p[offset] != 1) return std::string(p.data() + offset);   // a plain string (runtimeText), not a format record
    if (offset + 6 > p.size()) return {};
    const std::string format = exeString(u32(offset + 1));
    const std::size_t count = static_cast<std::uint8_t>(p[offset + 5]);
    std::size_t arg = 0;
    std::string out;
    for (std::size_t i = 0; i < format.size(); ++i) {
      if (format[i] != '%' || i + 1 >= format.size()) {
        out.push_back(format[i]);
        continue;
      }
      std::string spec = "%";
      while (++i < format.size() && (format[i] == '0' || format[i] == '.' || (format[i] >= '1' && format[i] <= '9'))) spec.push_back(format[i]);
      const char conversion = i < format.size() ? format[i] : 's';
      if (conversion == '%') {   // pt-select: a literal percent sign (the factory's RGB values, `%d%%`)
        out.push_back('%');
        continue;
      }
      if (arg >= count) break;
      const std::size_t at = offset + 6 + arg * 5;
      if (at + 5 > p.size() || (conversion == 's') != (p[at] == 's') || (conversion == 'f') != (p[at] == 'f')) return "<unevaluable format record>";   // tag and conversion must agree
      const std::uint32_t value = u32(at + 1);
      ++arg;
      if (conversion == 'f') {   // a float argument (`FormatArg::real`): the game passes it to `sprintf` as a double
        float real;
        std::memcpy(&real, &value, sizeof real);
        char buffer[48];
        spec.push_back('f');
        std::snprintf(buffer, sizeof buffer, spec.c_str(), static_cast<double>(real));
        out += buffer;
      } else if (conversion == 's') {
        out += part(value);   // a text word of the pool (a name), an inline label or an executable text
      } else if (conversion == 'c') {
        out.push_back(static_cast<char>(value));
      } else {
        char buffer[32];
        spec.push_back('d');
        std::snprintf(buffer, sizeof buffer, spec.c_str(), static_cast<int>(value));
        out += buffer;
      }
    }
    return out;
  }

  const std::vector<char>* pool = nullptr;

  int unresolved() const { return unresolved_; }

 private:
  const ExeImage& exe_;
  mutable int unresolved_ = 0;
  mutable std::map<std::uint32_t, std::vector<std::string>> labels_;
  mutable std::map<std::uint32_t, std::vector<std::string>> bufferLabels_;
  mutable std::map<std::uint32_t, std::vector<std::uint32_t>> labelOffsets_;
};

// ---- The recording services ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
struct RecordedSound {
  Site site = 0;
  std::uint32_t function = 0;
  std::vector<std::int32_t> args;
};

struct RecordedPoll {
  std::uint32_t function = 0;
  Site site = 0;
  std::vector<std::int32_t> args;
};

class RecordingServices : public MenuServices {
 public:
  std::int32_t sound(Site site, SoundFn fn, std::span<const std::int32_t> args) override {
    apply(fn, args);
    // A call at a library site the row does not compare (`library-sound`) is not recorded, as the trace's side leaves it out.
    if (librarySounds == nullptr || comparedSoundSite(site, *librarySounds)) {
      sounds.push_back(RecordedSound{site, static_cast<std::uint32_t>(fn), std::vector<std::int32_t>(args.begin(), args.end())});
      // The random draws the call makes inside the sound library (the bank set's), from the trace's draw events that follow the same call.
      if (current && sounds.size() <= current->sounds.size() && current->sounds[sounds.size() - 1].function == static_cast<std::uint32_t>(fn))
        for (const std::uint32_t at : current->sounds[sounds.size() - 1].draws) drawSites.push_back(at);
    }
    if (fn == SoundFn::MusicQuery) return track;
    if ((fn == SoundFn::Fn2A1340 || fn == SoundFn::Playing) && current) {   // the music-ready and the cue-playing queries answer what the trace's call returned
      std::size_t seen = 0;
      std::size_t& answered = readyCalls[static_cast<std::uint32_t>(fn)];
      for (const ExpectedSound& s : current->sounds)
        if (s.function == static_cast<std::uint32_t>(fn) && seen++ == answered) {
          ++answered;
          return s.v0;
        }
    }
    return 0;
  }
  // A poll of the loader: the answer the trace holds at the same tick and site (`v0` where the oracle logs it), else the walk's recorded length: not done while the next tick polls the same function at the same site.
  // The stream wait is the oracle's patch: its trampoline echoes a sound call with a fixed return address, which the menu trace keeps.
  std::int32_t loader(Site site, LoaderFn fn, std::span<const std::int32_t> args) override {
    polls.push_back(RecordedPoll{static_cast<std::uint32_t>(fn), site, std::vector<std::int32_t>(args.begin(), args.end())});
    if (fn == LoaderFn::StreamWait) {
      sounds.push_back(RecordedSound{kStreamEchoSite, static_cast<std::uint32_t>(SoundFn::Fn2A07C8), {}});
      return 1;
    }
    if (!current) return 1;
    const std::uint32_t function = static_cast<std::uint32_t>(fn);
    const std::uint64_t key = (static_cast<std::uint64_t>(function) << 32) | site;
    std::size_t nth = pollCount[key]++, seen = 0;
    for (const ExpectedPoll& p : current->polls)
      if (p.function == function && p.site == site && seen++ == nth && p.hasReturn) return p.v0;
    // A file poll is busy while the next poll at this site (the rest of this tick, then the next tick) asks for the same file (the second argument); done when it asks for another file or there is none: a read that
    // ends and the next one that starts in the same tick, or the tick after, are told apart (the car select's back-to-back model and engine reads).
    if ((fn == LoaderFn::FileLoad || isGarageFileRead(function, site)) && args.size() > 1) {
      const ExpectedPoll* following = nullptr;
      std::size_t index = 0;
      for (const ExpectedPoll& p : current->polls)
        if (p.function == function && p.site == site && index++ > nth) {
          following = &p;
          break;
        }
      if (following == nullptr && next)
        for (const ExpectedPoll& p : next->polls)
          if (p.function == function && p.site == site) {
            following = &p;
            break;
          }
      return following != nullptr && following->ints.size() > 1 && static_cast<std::int32_t>(following->ints[1]) == args[1] ? 0 : 1;
    }
    // The card-ready query `0x297FE0` answers 1 while the card is busy and 0 when it is ready (the opposite of the loads): busy while the next tick asks again.
    const bool busyQuery = function == 0x297FE0;
    if (next)
      for (const ExpectedPoll& p : next->polls)
        if (p.function == function && p.site == site) return busyQuery ? 1 : 0;
    return busyQuery ? 0 : 1;
  }
  // A draw is answered with what the library returned for it: its generator is `s = s * 0x41C64E6D + 0x3039`, the result `s & 0x7FFFFFFF` (docs/formats/MENU_TRACE.md), from the state the trace records before the draw
  // (the draw at the same place in the tick's order). A draw the trace does not hold at that place answers 0 and the count compare fails the tick.
  std::uint32_t random(Site site) override {
    const std::size_t at = drawSites.size();
    drawSites.push_back(site);
    if (current == nullptr || at >= current->drawStates.size()) return 0;
    return (current->drawStates[at] * 0x41C64E6Du + 0x3039u) & 0x7FFFFFFFu;
  }
  // The music's state, as the calls leave it.
  void apply(SoundFn fn, std::span<const std::int32_t> args) {
    if (fn == SoundFn::MusicStart && !args.empty()) track = args[0];
    if (fn == SoundFn::MusicStop) track = -1;
  }
  std::vector<RecordedSound> sounds;
  std::vector<RecordedPoll> polls;
  const std::vector<std::uint32_t>* librarySounds = nullptr;   // the row's `library-sound` sites
  std::vector<Site> drawSites;
  std::int32_t track = -1;
  // The tick being run and the one after it (for the answers), and this tick's counters.
  const ExpectedTick* current = nullptr;
  const ExpectedTick* next = nullptr;
  std::map<std::uint32_t, std::size_t> readyCalls;   // per answered query function: how many of this tick's calls have been answered
  std::map<std::uint64_t, std::size_t> pollCount;
};

// ---- The kit's own state from the trace's blocks (version 2) -----------------------------------------------------------------------------------------------------------------------------------------------------
// The colour table (behind a pointer word), its save slots and the two fade counters are blocks of the trace: the entry state is read from them and the kit's state is compared with them at every tick.
constexpr std::uint32_t kColourTableBlock = 0x334BBC;
constexpr std::uint32_t kColourSlotBlock = 0x1D6AC00, kColourSlotsMoreBlock = 0x1D6AC20;
constexpr std::uint32_t kFadeBlock = 0x333D8C;   // the leaving fade's counter, then the entering fade's
constexpr std::uint32_t kStripBlock = 0x1DAC310;   // the button-hint strip's record (the word at 0x3349B0 points here)
constexpr std::uint32_t kAnimBlock = 0x1DABEC0;    // the animation table; entry 0 is the strip's
constexpr std::uint32_t kInfoBlock = 0x1E30960;      // the information line's glyph buffer and state words (k8-w1-v6)
constexpr std::uint32_t kInfoMirrorBlock = 0x333D40;   // the halfword the line compares its page with
constexpr std::uint32_t kTextBankPointer = 0x335014;   // the word that holds the text bank's address; the indirect block of the same address is the bank
constexpr std::uint32_t kHintSpriteTable = 0x316B00;
constexpr std::uint32_t kFlowHandlerWord = 0x334E04;
constexpr std::uint32_t kRecordBlock = 0x1E2D100;   // the save record's RAM block: 0x60 bytes of words below the slot, then the slot (0x2340 bytes)
constexpr std::size_t kRecordPrefixBytes = 0x60;
// The game's own generator (`0x211AA0`): the block holds the hardware-counter word that `0x211A68` seeds it from (+0) and the generator's state (+4), as of a tick's end (k8-w1-v5 and later). The state starts from
// the trace and is compared every tick; the counter word is the input of the tick (the value the oracle's counter held when the screen reseeded).
constexpr std::uint32_t kGeneratorBlock = 0x334A80;
// Words of the game that the menus read and that are not in the menu block: inputs of the machine (`MenuState::outside`), taken from the tick's end in the traces that hold them (W7 and later: blocks of 4 bytes).
// The status report's: the turntable's frame count (gp - 0x5824, `outside_word::kTurntableFrames`) and the layout blocks `0x1E30710` and `0x1E306E8` (`kLayoutIntro`, `kLayoutPage`).
struct OutsideInput {
  std::uint32_t block;
  std::size_t index;
};
constexpr OutsideInput kOutsideInputs[] = {{0x334E4C, outside_word::kTurntableFrames}, {0x1E30710, outside_word::kLayoutIntro}, {0x1E306E8, outside_word::kLayoutPage},
                                         {0x1E3070C, outside_word::kLayoutCarSelect}, {0x1E306EC, outside_word::kLayoutRunner}, {0x1E3071C, load_game::kOutsideLayout},
                                         {0x1DBFCE0, pause_game::kOutsideMode}, {0x1DC015C, pause_game::kOutsidePort}, {0x1DC0B80, pause_game::kOutsideTouch},
                                         {0x1E30B08, pause_game::kOutsideLetters}, {0x1E30708, outside_word::kLayoutOptions}, {0x1E30714, outside_word::kLayoutGarage}, {0x1E30704, outside_word::kLayoutVs},
                                         {0x1E30720, outside_word::kLayoutRecords}, {0x1E30718, outside_word::kLayoutFactory},
                                         {0x1E306F0, outside_word::kLayoutDuel}, {0x1E306F4, outside_word::kLayoutTimeAttack}, {0x1E306F8, outside_word::kLayoutFreeRun},
                                         {0x1E306FC, outside_word::kLayoutTrial99}, {0x1E30700, outside_word::kLayoutEatIt}};

// The words a screen keeps that the trace holds in blocks (since k8-w1-v7), for a row that starts inside the screen: the block's address, the word's offset in it and the `outside` index of the seed.
struct SeedInput {
  std::uint32_t block;
  std::size_t offset;
  std::size_t index;
};
constexpr SeedInput kSeedInputs[] = {
    {0x1DE0E10, 0x18, outside_word::kSeedCarCameraZ}, {0x1DE0E10, 0x04, outside_word::kSeedCarCameraYaw}, {0x334BD0, 0, outside_word::kSeedCarSmooth},    {0x333F34, 0, outside_word::kSeedCarListSel},
    {0x333F34, 8, outside_word::kSeedCarColourSel},   {0x333D98, 0, outside_word::kSeedCarPulse},         {0x333D98, 4, outside_word::kSeedCarPulseFalling}, {0x333EF0, 0, outside_word::kSeedCarGearPulse},
};

std::uint32_t le32(const std::vector<std::uint8_t>& b, std::size_t at);
std::uint16_t le16(const std::vector<std::uint8_t>& block, std::size_t at);

// The KitState at a tick's end, from the blocks.
bool kitStateOf(const MenuTrace& trace, const TraceTick& tick, KitState& out, std::string& error) {
  const int colours = trace.blockIndex(kColourTableBlock), slots = trace.blockIndex(kColourSlotBlock), fades = trace.blockIndex(kFadeBlock);
  if (colours < 0 || slots < 0 || fades < 0) {
    error = "the trace does not hold the colour table, its slots and the fade counters (a version 2 trace is needed)";
    return false;
  }
  const auto& table = tick.blocks[static_cast<std::size_t>(colours)];
  const auto& slotBytes = tick.blocks[static_cast<std::size_t>(slots)];
  const auto& fadeBytes = tick.blocks[static_cast<std::size_t>(fades)];
  for (std::size_t i = 0; i < kColourEntries && (i + 1) * 4 <= table.size(); ++i) out.colours[i] = le32(table, i * 4);
  for (std::size_t i = 0; i < kColourSlots && (i + 1) * 4 <= slotBytes.size(); ++i) out.slots[i] = le32(slotBytes, i * 4);
  // Slots 8 to 10 are a block of their own in the traces since k8-w1-v7 (`1D6AC20:C`: the older traces' slot block holds eight).
  if (const int more = trace.blockIndex(kColourSlotsMoreBlock); more >= 0) {
    const auto& moreBytes = tick.blocks[static_cast<std::size_t>(more)];
    for (std::size_t i = 0; 8 + i < kColourSlots && (i + 1) * 4 <= moreBytes.size(); ++i) out.slots[8 + i] = le32(moreBytes, i * 4);
  }
  out.fadeOut = static_cast<std::int32_t>(le32(fadeBytes, 0));
  out.fadeIn = static_cast<std::int32_t>(le32(fadeBytes, 4));
  // The button-hint strip: the strip record (11 words) and entry 0 of the animation table (6 words), blocks of trace version 3 (k8-w1-v3).
  const int strip = trace.blockIndex(kStripBlock), anim = trace.blockIndex(kAnimBlock);
  if (strip < 0 || anim < 0) {
    error = "the trace does not hold the hint strip's blocks 0x1DAC310 and 0x1DABEC0 (k8-w1-v3 or later is needed)";
    return false;
  }
  const auto& s = tick.blocks[static_cast<std::size_t>(strip)];
  const auto& a = tick.blocks[static_cast<std::size_t>(anim)];
  if (s.size() < 0x2C || a.size() < 0x18) {
    error = "the hint strip's blocks are too short";
    return false;
  }
  HintStrip& h = out.strip;
  h.shown = le32(s, 0x00);
  h.lastWanted = le32(s, 0x04);
  h.wanted = le32(s, 0x08);
  h.port = le32(s, 0x0C);
  h.wantedPort = le32(s, 0x10);
  h.controllerFlag = le32(s, 0x14);
  h.tint = le32(s, 0x18);
  h.lineColour = le32(s, 0x1C);
  h.row = le32(s, 0x20);
  h.rowAddress = le32(s, 0x24);
  h.font = le32(s, 0x28);
  h.animFlags = le32(a, 0x00);
  h.animPosition = static_cast<std::int32_t>(le32(a, 0x04));
  h.animStart = static_cast<std::int32_t>(le32(a, 0x08));
  h.animStep = static_cast<std::int32_t>(le32(a, 0x0C));
  h.animMin = static_cast<std::int32_t>(le32(a, 0x10));
  h.animMax = static_cast<std::int32_t>(le32(a, 0x14));
  // The information line: the glyph buffer and its state words (block 0x1E30960, 0x190 bytes) and the halfword at 0x333D40 (k8-w1-v6 and later).
  const int info = trace.blockIndex(kInfoBlock), mirror = trace.blockIndex(kInfoMirrorBlock);
  if (info < 0 || mirror < 0) {
    error = "the trace does not hold the information line's blocks 0x1E30960 and 0x333D40 (k8-w1-v6 or later is needed)";
    return false;
  }
  const auto& ib = tick.blocks[static_cast<std::size_t>(info)];
  if (ib.size() < 0x184) {
    error = "the information line's block is too short";
    return false;
  }
  InfoLine& n = out.info;
  for (std::size_t i = 0; i < kInfoBufferLength; ++i) n.glyphs[i] = le16(ib, 0x28 + i * 2);
  n.cursor = le32(ib, 0x168);
  n.typed = le16(ib, 0x16C);
  n.entry = le16(ib, 0x16E);
  n.state = le16(ib, 0x170);
  n.speed = le16(ib, 0x172);
  n.lineOffset = le16(ib, 0x174);
  n.pageEnd = le16(ib, 0x176);
  n.lastId = le16(ib, 0x178);
  n.x = le16(ib, 0x17A);
  n.y = le16(ib, 0x17C);
  n.reserved = le16(ib, 0x17E);
  n.colour = le32(ib, 0x180);
  n.mirror = le16(tick.blocks[static_cast<std::size_t>(mirror)], 0);
  return true;
}

// The information line's first differing word, named, or an empty string.
std::string infoDifference(const InfoLine& ours, const InfoLine& theirs) {
  for (std::size_t i = 0; i < kInfoBufferLength; ++i)
    if (ours.glyphs[i] != theirs.glyphs[i]) return "information line glyph " + std::to_string(i) + ": kit " + hex(ours.glyphs[i]) + ", oracle " + hex(theirs.glyphs[i]);
  struct Word {
    const char* name;
    std::uint32_t ours, theirs;
  };
  const Word words[] = {{"cursor", ours.cursor, theirs.cursor}, {"typed", ours.typed, theirs.typed}, {"entry", ours.entry, theirs.entry}, {"state", ours.state, theirs.state}, {"speed", ours.speed, theirs.speed},
                        {"line offset", ours.lineOffset, theirs.lineOffset}, {"page end", ours.pageEnd, theirs.pageEnd}, {"last id", ours.lastId, theirs.lastId}, {"x", ours.x, theirs.x}, {"y", ours.y, theirs.y},
                        {"reserved", ours.reserved, theirs.reserved}, {"colour", ours.colour, theirs.colour}, {"mirror", ours.mirror, theirs.mirror}};
  for (const Word& w : words)
    if (w.ours != w.theirs) return std::string("information line ") + w.name + ": kit " + hex(w.ours) + ", oracle " + hex(w.theirs);
  return {};
}

// The text bank behind the information line, from the trace: the pointer word `0x335014` gives the bank's address in the guest and the indirect block behind it holds the file (a count, then a pointer to each text).
class TraceTextBank : public TextBank {
 public:
  void set(const std::vector<std::uint8_t>* pointerBlock, const std::vector<std::uint8_t>* bank) {
    base_ = pointerBlock != nullptr && pointerBlock->size() >= 4 ? le32(*pointerBlock, 0) : 0;
    bank_ = bank;
  }
  std::uint32_t count() const override { return bank_ != nullptr ? le16(*bank_, 2) : 0; }
  std::uint16_t half(std::uint32_t id, std::uint32_t index) const override {
    if (bank_ == nullptr || (static_cast<std::uint64_t>(id) * 4 + 8) > bank_->size()) return 0;
    const std::uint32_t pointer = le32(*bank_, id * 4 + 4);
    const std::uint64_t offset = static_cast<std::uint64_t>(pointer) - base_ + static_cast<std::uint64_t>(index) * 2;
    return pointer >= base_ && offset + 2 <= bank_->size() ? le16(*bank_, static_cast<std::size_t>(offset)) : 0;
  }

 private:
  std::uint32_t base_ = 0;
  const std::vector<std::uint8_t>* bank_ = nullptr;
};

// The strip's words in the game's order with their names, for the comparison.
struct StripWord {
  const char* name;
  std::uint32_t value;
};
std::array<StripWord, 17> stripWords(const HintStrip& h) {
  return {{{"shown set", h.shown}, {"last wanted", h.lastWanted}, {"wanted", h.wanted}, {"port", h.port}, {"wanted port", h.wantedPort}, {"controller flag", h.controllerFlag}, {"tint", h.tint},
           {"line colour", h.lineColour}, {"row", h.row}, {"row address", h.rowAddress}, {"font", h.font}, {"animation flags", h.animFlags}, {"animation position", static_cast<std::uint32_t>(h.animPosition)},
           {"animation start", static_cast<std::uint32_t>(h.animStart)}, {"animation step", static_cast<std::uint32_t>(h.animStep)}, {"animation min", static_cast<std::uint32_t>(h.animMin)},
           {"animation max", static_cast<std::uint32_t>(h.animMax)}}};
}

// ---- The pad's words from the trace's block ------------------------------------------------------------------------------------------------------------------------------------------------------------------------
std::uint16_t le16(const std::vector<std::uint8_t>& block, std::size_t at) { return at + 2 <= block.size() ? static_cast<std::uint16_t>(block[at] | (block[at + 1] << 8)) : 0; }

// `steerBlock`: the block 0x334D40 (the pad step's steering bytes, two a port), where the trace holds it (K8 U4d: the controller pages' steering bar).
MenuPads padsOf(const std::vector<std::uint8_t>& block, const std::vector<std::uint8_t>* steerBlock = nullptr) {
  MenuPads pads;
  for (std::size_t p = 0; p < 2; ++p) {
    const std::size_t base = p * 0x90;
    MenuPad& pad = pads.pad[p];
    pad.held = le16(block, base + 0x1C);
    pad.previous = le16(block, base + 0x1E);
    pad.pressed = le16(block, base + 0x20);
    pad.released = le16(block, base + 0x22);
    pad.repeat = le16(block, base + 0x24);
    pad.counter = le16(block, base + 0x26);
    pad.decision = le16(block, base + 0x44);
    pad.cancel = le16(block, base + 0x46);
    pad.decisionB = le16(block, base + 0x48);
    pad.cancelB = le16(block, base + 0x4A);
    pad.mode = le32(block, base + 0x10);
    pad.stick = static_cast<std::uint8_t>(le16(block, base + 0x28) & 0xFF);
    pad.controllerType =le16(block, base + 0x14) | (static_cast<std::uint32_t>(le16(block, base + 0x16)) << 16);
    pad.id = le32(block, base + 0x0C);
    pad.pressureA = base + 0x8C < block.size() ? block[base + 0x8C] : 0;
    pad.pressureB = base + 0x8D < block.size() ? block[base + 0x8D] : 0;
    if (steerBlock != nullptr && p * 2 < steerBlock->size()) pad.steer = static_cast<std::int8_t>((*steerBlock)[p * 2]);
  }
  return pads;
}

std::uint32_t le32(const std::vector<std::uint8_t>& b, std::size_t at) {
  return static_cast<std::uint32_t>(b[at]) | (static_cast<std::uint32_t>(b[at + 1]) << 8) | (static_cast<std::uint32_t>(b[at + 2]) << 16) | (static_cast<std::uint32_t>(b[at + 3]) << 24);
}

std::string callText(const std::vector<std::uint32_t>& ints, std::size_t n) {
  std::string s;
  for (std::size_t i = 0; i < n && i < ints.size(); ++i) s += (i ? " " : "") + hex(ints[i]);
  return s;
}

std::string callText(const view::MenuCall& c) {
  std::string s;
  for (std::size_t i = 0; i < c.intCount; ++i) s += (i ? " " : "") + hex(c.ints[i]);
  return s;
}

// ---- The record: the slot of the save block in RAM as `career::Record` and back, through the career layer's own layout (`record_layout.h`) --------------------------------------------------------------------------
// The harness reads the slot's bytes into a Record at the row's entry and writes the Record back each tick to compare every byte with the trace's block; no field is compared by name, so a field the screen forgot
// shows as the first differing offset.
struct SlotReader {
  const std::uint8_t* data;
  std::size_t pos = 0;
  void expect(std::size_t) {}
  template <class T>
  void scalar(T& v) {
    std::uint32_t acc = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) acc |= static_cast<std::uint32_t>(data[pos + i]) << (8 * i);
    pos += sizeof(T);
    v = static_cast<T>(acc);
  }
};
struct SlotWriter {
  std::uint8_t* data;
  std::size_t pos = 0;
  void expect(std::size_t) {}
  template <class T>
  void scalar(T& v) {
    const std::uint32_t acc = static_cast<std::uint32_t>(v);
    for (std::size_t i = 0; i < sizeof(T); ++i) data[pos + i] = static_cast<std::uint8_t>(acc >> (8 * i));
    pos += sizeof(T);
  }
};

career::Record recordOf(const std::vector<std::uint8_t>& block) {
  career::Record record{};
  if (block.size() >= kRecordPrefixBytes + career::kSlotSize) {
    SlotReader reader{block.data() + kRecordPrefixBytes};
    career::walk_slot(reader, record);
  }
  return record;
}

std::vector<std::uint8_t> bytesOf(const career::Record& record) {
  std::vector<std::uint8_t> bytes(career::kSlotSize, 0);
  career::Record copy = record;
  SlotWriter writer{bytes.data()};
  career::walk_slot(writer, copy);
  return bytes;
}

// The 3D letters' pose (request r-letters-pose). The oracle's per-tick block `*0x335030` is the pose record (`0x368500`): +0x10 x, +0x14 y, +0x18 scale, which the caller writes before `0x259420` and the routine moves on
// (x by each advance). So at a tick's end the record holds the pose of the tick's LAST letters call, advanced: y and scale as the call found them, x at the string's end. The check: for the last letters call of the tick
// the record's y and scale equal the kit call's `extra[1]` and `extra[2]`, and x equals the kit's `extra[0]` (plus the centring `0x2596B8` when `extra[3]` says the caller adds it) advanced by the game's own loop over
// the string the trace read. Not checkable and so skipped: a tick whose kit frame holds scene requests (the 3D scenes' code reuses the record after the letters: the runner's and the select car's), a tick whose
// record's scale is not above zero, a font other than 0 or a layout nibble other than 0 (the routine's other branches), and the calls before the last of a tick (a tick's end holds only one pose).
std::string lettersPoseDifference(const MenuTrace& trace, const ExeImage& exe, const TraceTick& tick, const std::vector<const view::MenuCall*>& made) {
  constexpr std::uint32_t kPoseBlock = 0x335030, kLetters = 0x259420, kAdvance = 0x309130;
  int block = trace.indirectBlockIndex(kPoseBlock);
  if (block < 0) block = trace.blockIndex(kPoseBlock);
  if (block < 0) return {};
  const TraceCall* last = nullptr;
  for (const TraceCall& c : tick.calls)
    if (c.function < trace.functions().size() && trace.functions()[c.function].address == kLetters) last = &c;
  const view::MenuCall* ours = nullptr;
  for (const view::MenuCall* m : made)
    if (m->primitive == MenuPrimitive::Letters3d) ours = m;
  if (last == nullptr || ours == nullptr || last->ints.size() < 2 || last->pointed.empty()) return {};
  const std::vector<std::uint8_t>& record = tick.blocks[static_cast<std::size_t>(block)];
  if (record.size() < 0x1C) return {};
  auto real = [](std::uint32_t bits) { float f; std::memcpy(&f, &bits, sizeof f); return f; };
  const std::uint32_t theirScale = le32(record, 0x18);
  if (!(real(theirScale) > 0.0f)) return {};
  const std::uint32_t mode = last->ints[1];
  if ((mode >> 16) != 0 || (mode & 0xF) != 0) return {};
  const std::vector<std::uint8_t>& bytes = last->pointed[0];
  std::vector<std::uint8_t> s(bytes.begin(), bytes.end());
  if (s.empty() || s.back() != 0) return {};   // a string the trace cut at its cap
  const float scale = real(ours->extra[2]);
  auto advanceOf = [&](std::int32_t index) { return exe.f32(kAdvance + static_cast<std::uint32_t>(index) * 4u); };   // the table's word for the character index c - 0x20
  float x = real(ours->extra[0]);
  if (ours->extra[3] != 0 && s[0] != 0) {   // `0x2596B8(string, 0)`: minus half the width, each character after the first and then the terminator
    float sum = 0.0f;
    for (std::size_t i = 1; i < s.size(); ++i) {
      const std::int32_t index = static_cast<std::int32_t>(static_cast<std::int8_t>(static_cast<std::uint8_t>(s[i] - 0x21)));
      sum = sum + (advanceOf(index + 1) + 90.0f) * scale * 0.0625f;
      if (s[i] == 0) break;
    }
    x = x + (-sum * 0.5f);
  }
  for (std::size_t i = 0; i + 1 < s.size() && s[i + 1] != 0; ++i) {   // `0x259420`'s loop: each pair of neighbours moves the cursor on
    const std::int32_t a = static_cast<std::int8_t>(s[i]) - 0x20, b = static_cast<std::int8_t>(s[i + 1]) - 0x20;
    x = x + (advanceOf(a) + advanceOf(b) + 180.0f) * scale * 0.03125f;
  }
  const std::uint32_t theirX = le32(record, 0x10), theirY = le32(record, 0x14);
  auto describe = [&](const char* what, std::uint32_t ours32, std::uint32_t theirs32) {
    return std::string("3D letters' pose ") + what + ": kit " + std::to_string(real(ours32)) + " (" + hex(ours32) + "), oracle " + std::to_string(real(theirs32)) + " (" + hex(theirs32) + ") for the string '" +
           std::string(s.begin(), s.end() - 1) + "' at site " + hex(ours->site);
  };
  if (ours->extra[2] != theirScale) return describe("scale", ours->extra[2], theirScale);
  if (ours->extra[1] != theirY) return describe("y", ours->extra[1], theirY);
  // x is a sum of products over the string: the game's floating point unit (the R5900) truncates where the host's rounds, so the sums differ in the last places (the plain-float decision of the project, D 2026-11-02); y and
  // the scale are single values and compared bit for bit.
  const float theirXReal = real(theirX);
  const float tolerance = 1e-5f * std::max(1.0f, std::fabs(theirXReal));
  if (!(std::fabs(x - theirXReal) <= tolerance)) {
    std::uint32_t xBits;
    std::memcpy(&xBits, &x, sizeof xBits);
    return describe("x at the string's end", xBits, theirX);
  }
  return {};
}


// What one tick of a row's run holds for its checks: the row's locals by reference and the values the checks hand on (a check is a function of this record; each returns false with `result.message` set).
using TraceWordFn = std::function<void(const TraceTick&, std::uint32_t, std::uint32_t&)>;
struct TickCheck {
  RowResult& result;
  const std::string& at;
  const TraceTick& tick;
  const ExpectedTick& want;
  const MenuTrace& trace;
  const ExeImage& exe;
  const RunOptions& options;
  view::MenuCallFrame& frame;
  RecordingServices& services;
  ExeMetrics& metrics;
  MenuState& state;
  const std::vector<TraceTick>& ticks;
  const std::vector<ExpectedTick>& expected;
  const std::size_t& t;
  career::Record& record;
  const bool& scoped;
  const std::span<const std::uint32_t>& poolMirror;
  const std::size_t& poolRow;
  const MirroredPool& mirror;
  const int& menuBlock;
  const int& generatorBlock;
  const std::uint32_t& raceAroundSeed;
  core::LivePadSetups& livePads;
  const int& livePadBlock;
  const int& recordBlock;
  const bool& optionCallsLogged;
  std::string& error;
  const MenuTrace::Before& before;
  const int& handlerWord;
  const int& padBlock;
  const int& steerBlock;
  TraceTextBank& textBank;
  const int& bankPointerBlock;
  const int& bankBlock;
  CallRecorder& recorder;
  const TraceWordFn& traceWord;
  MenuResult stepped{};
  std::vector<const view::MenuCall*> made{};
  bool lineReset{};
};

void seedTick(TickCheck& tk) {
  auto& result = tk.result;
  const auto& tick = tk.tick;
  const auto& want = tk.want;
  const auto& trace = tk.trace;
  const auto& options = tk.options;
  auto& frame = tk.frame;
  auto& services = tk.services;
  auto& metrics = tk.metrics;
  auto& state = tk.state;
  const auto& ticks = tk.ticks;
  const auto& expected = tk.expected;
  const auto& t = tk.t;
  auto& record = tk.record;
  const auto& generatorBlock = tk.generatorBlock;
  auto& livePads = tk.livePads;
  const auto& livePadBlock = tk.livePadBlock;
  const auto& before = tk.before;
  const auto& handlerWord = tk.handlerWord;
  auto& textBank = tk.textBank;
  const auto& bankPointerBlock = tk.bankPointerBlock;
  const auto& bankBlock = tk.bankBlock;
  auto& recorder = tk.recorder;
  frame.clear();
  metrics.pool = &frame.textPool;
  recorder.reset();
  services.sounds.clear();
  services.polls.clear();
  services.drawSites.clear();
  services.current = &want;
  services.next = t + 1 < expected.size() ? &expected[t + 1] : nullptr;
  services.readyCalls.clear();
  services.pollCount.clear();
  // The flow's handler word is an input of the menus: its value at the end of the tick before.
  if (handlerWord >= 0) state.outside[outside_word::kFlowHandler] = (t == 0 ? before.entry : ticks[t - 1]).words[static_cast<std::size_t>(handlerWord)];
  if (generatorBlock >= 0) state.outside[kit::ext::runner::kGameRngSeedWord] = le32(tick.blocks[static_cast<std::size_t>(generatorBlock)], 0);
  for (const OutsideInput& input : kOutsideInputs) {
    const int block = trace.blockIndex(input.block);
    if (block >= 0) state.outside[input.index] = le32(tick.blocks[static_cast<std::size_t>(block)], 0);
  }
  // The race's words the race-side screens read (K8 U2b: `RaceFacts`), at the tick's end; a word whose block the trace lacks stays 0.
  {
    const auto direct = [&](std::uint32_t address, std::size_t offset, std::uint32_t& out) {
      const int block = trace.blockIndex(address);
      if (block >= 0 && tick.blocks[static_cast<std::size_t>(block)].size() >= offset + 4) out = le32(tick.blocks[static_cast<std::size_t>(block)], offset);
    };
    const auto behind = [&](std::uint32_t pointer, std::size_t offset, std::uint32_t& out) {
      const int block = trace.indirectBlockIndex(pointer);
      if (block >= 0 && tick.blocks[static_cast<std::size_t>(block)].size() >= offset + 4) out = le32(tick.blocks[static_cast<std::size_t>(block)], offset);
    };
    // A word inside a direct block of the trace (the block starts earlier: the race's words 0x1DC0A00 and 0x1DC0A0C lie in the block 0x1DC09EC).
    const auto inside = [&](std::uint32_t address, std::uint32_t& out, const TraceTick& from) {
      const auto& infos = trace.blockInfo();
      for (std::size_t i = 0; i < infos.size(); ++i) {
        if (infos[i].indirect || address < infos[i].address || address + 4 > infos[i].address + infos[i].length) continue;
        const std::size_t offset = address - infos[i].address;
        if (from.blocks[i].size() >= offset + 4) out = le32(from.blocks[i], offset);
        return;
      }
    };
    RaceFacts& race = state.race;
    behind(0x1DBFD18, 0x1FC, race.playerFigure);
    // The pause word is the pause's own output (it writes 2 on the tick it ends, after its draws): the screens read the tick before's.
    inside(0x1DC0150, race.padsHeld, t == 0 ? before.entry : ticks[t - 1]);
    inside(0x1DC0A0C, race.distance, tick);
    inside(0x1DBFCEC, race.opponent, tick);
    inside(0x1DC0A00, race.modeSub2, tick);
    inside(0x1DC0B6C, race.player, tick);
    direct(0x1DBFD0C, 0, race.lapCount);
    behind(0x1DBFD18, 0x204, race.lapRecordCount);
    behind(0x1DC0A28, 0x204, race.altRecordCount);
    behind(0x1DC0A28, 0xC64, race.playerRank);   // K8 RP: the overlay's rank (the second player's lap word and the replay camera's view are not traced: they stay 0)
    direct(0x1DBFCF0, 0, race.direction);
    direct(0x1DBFCF0, 8, race.course);
    direct(0x1DC098C, 0, race.raceTime);
    direct(0x1DC09FC, 0, race.modeSub);
    for (std::size_t i = 0; i < race.sectorsRun.size(); ++i) {
      direct(0x1DC0998, i * 4, race.sectorsRun[i]);
      direct(0x1DC04B4, i * 4, race.sectorsShown[i]);
    }
    direct(0x1DBFD14, 0, race.position);
    direct(0x1DC09F0, 4, race.finishPosition);   // the block 0x1DC09F0 holds 0x1DC09F4 at +4
    for (std::size_t i = 0; i < race.lapTimes.size(); ++i) behind(0x1DC09EC, i * 4, race.lapTimes[i]);
    if (options.perturbation == Perturbation::RaceWord) race.lapCount += 1;   // the negative control: a race word the retire page reads, changed on every tick
    if (options.perturbation == Perturbation::LapTime && race.lapCount > 0 && race.modeSub > 1) {   // K8 R8: the first lap's time, on a race with a lap run (the lap rows read it)
      race.lapTimes[0] += 1;
      result.lapTimeApplied = true;
    }
  }
  // The entry seeds of a row that starts inside a screen: the game's words the screen keeps, at the tick before the row (traces since k8-w1-v7). Set at the row's first tick only.
  state.outside[outside_word::kSeedValid] = 0;
  if (t == 0) {
    bool all = true;
    for (const SeedInput& seed : kSeedInputs) {
      const int block = trace.blockIndex(seed.block);
      if (block < 0) {
        all = false;
        break;
      }
      state.outside[seed.index] = le32(before.entry.blocks[static_cast<std::size_t>(block)], seed.offset);
    }
    if (all) state.outside[outside_word::kSeedValid] = 1;
  }
  // The record's negative control again after the first tick: the menus' first tick rebuilds the record, which erases a change made at the entry (the main menu's rows).
  if (t == 1 && options.perturbation == Perturbation::Record) ++record.race_count;
  if (livePadBlock >= 0) {
    const std::vector<std::uint8_t>& live = (t == 0 ? before.entry : ticks[t - 1]).blocks[static_cast<std::size_t>(livePadBlock)];
    for (std::size_t i = 0; i < livePads.size() && i < live.size(); ++i) livePads[i] = live[i];
  }
  // The text bank as the tick before left it: the bank changes only when a screen calls `0x250848` (the layout block), which the screens do after the prelude has drawn the information line.
  {
    const TraceTick& previous = t == 0 ? before.entry : ticks[t - 1];
    textBank.set(&previous.blocks[static_cast<std::size_t>(bankPointerBlock)], &previous.blocks[static_cast<std::size_t>(bankBlock)]);
  }
}

bool compareCalls(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& want = tk.want;
  const auto& exe = tk.exe;
  auto& frame = tk.frame;
  auto& metrics = tk.metrics;
  auto& made = tk.made;
  struct StackText {
    bool set = false;
    std::uint32_t address = 0;
    std::uint32_t source = 0;
    std::uint32_t site = 0;   // the call site that set the anchor
  };
  std::array<StackText, 2> stackTexts{};
  std::map<std::uint32_t, StackText> slotLists;   // K8 U5: per-site anchors of stack slot texts, made only when the shared anchor fails at a site other than its own

  // The primitive calls.
  for (const view::MenuCall& c : frame.calls)
    if (oracleLogs(c.primitive)) made.push_back(&c);
  const std::size_t shared = made.size() < want.calls.size() ? made.size() : want.calls.size();
  for (std::size_t i = 0; i < shared; ++i) {
    const view::MenuCall& got = *made[i];
    const ExpectedCall& exp = want.calls[i];
    std::string why;
    if (got.primitive != exp.primitive) why = "primitive " + std::to_string(static_cast<int>(got.primitive)) + " against " + std::to_string(static_cast<int>(exp.primitive));
    else if (got.site != exp.site) why = "site";
    else {
      const int textArg = textArgument(got.primitive);
      for (std::size_t a = 0; a < got.intCount; ++a) {
        const std::uint32_t theirs = a < exp.ints.size() ? exp.ints[a] : 0;
        bool equal = got.ints[a] == theirs;
        if (static_cast<int>(a) == textArg) {
          const std::uint32_t word = got.ints[a];
          if (theirs == kFormatBuffer || theirs == kRecordName || theirs == kRecordShortName || (theirs >= kSaveBuffer && theirs < kSaveBuffer + kSaveBufferSize) ||
              (theirs >= 0x1E2D100 && theirs < 0x1E2F4A0)) {
            equal = true;   // text the game formats (sprintf) into its shared buffer, the record's name, a name inside the card's data buffer or in the record's tables (the rankings): the address says nothing, the string is compared below
          } else if (!view::text_ref::isStackBacked(word)) {
            equal = word == theirs;
          } else if (theirs < kStackFirst || theirs >= kStackLast) {
            equal = false;
          } else {
            // Which text is drawn: the stack addresses of the tick's texts of one kind keep the distance their sources have (the welcome text's entries are 56 bytes apart, the labels' slots 12).
            const bool literal = (word & 0x40000000u) != 0;
            const std::uint32_t slotField = literal ? 0u : (word >> 22) & 0xFFu;   // a stack copy at a known slot (`stackSlotText`): its offset in the list
            // A stack label lies where the function's code stores it (`labelOffset`; 12 bytes a slot where the reader finds no run).
            const std::int64_t labelAt = literal ? metrics.labelOffset(word) : -1;
            const std::uint32_t source = literal ? (labelAt >= 0 ? static_cast<std::uint32_t>(labelAt) : ((word >> 22) & 0xFFu) * 12u) : slotField != 0 ? slotField - 1 : (word & 0x3FFFFFFFu);
            StackText& first = stackTexts[literal ? 1 : 0];
            if (!first.set) first = StackText{true, theirs, source, got.site};
            equal = theirs - first.address == source - first.source;
            // K8 U5: a slot of a list (`stackSlotText`) that the shared anchor does not place, drawn by another site than the anchor's, anchors on its own site: two functions' lists in one tick lie in
            // different frames (the factory's header at 0x28D1B4 and its car page's width at 0x28DB7C). A list drawn by the anchor's own site (the results' choice lists, U2b) keeps the shared anchor.
            if (!equal && !literal && slotField != 0 && got.site != first.site) {
              StackText& own = slotLists[got.site];
              if (!own.set) own = StackText{true, theirs, source, got.site};
              equal = theirs - own.address == source - own.source;
            }
          }
        }
        if (!equal) {
          why = "argument " + std::to_string(a) + (static_cast<int>(a) == textArg && view::text_ref::isStackBacked(got.ints[a]) ? " (a stack text: oracle " + hex(theirs) + ", first of its kind " + hex(stackTexts[(got.ints[a] & 0x40000000u) != 0 ? 1 : 0].address) +
                                                                                                                                  (slotLists.count(got.site) != 0 ? ", of its site " + hex(slotLists[got.site].address) : std::string()) + ")" : std::string());
          break;
        }
      }
      // Version 2: the values behind the pointers. A fill's rectangle is the call's `extra`; a text argument's string is what the oracle read there.
      if (why.empty() && got.primitive == MenuPrimitive::Fill && exp.hasPointed) {
        for (std::size_t k = 0; k < 4 && why.empty(); ++k)
          if (exp.pointed.size() < 16 || got.extra[k] != le32(exp.pointed, k * 4)) why = "the fill's rectangle (word " + std::to_string(k) + ")";
      }
      if (why.empty() && textArg >= 0 && exp.hasPointed && got.intCount > static_cast<std::size_t>(textArg)) {
        const std::uint32_t word = got.ints[static_cast<std::size_t>(textArg)];
        std::string theirs(exp.pointed.begin(), exp.pointed.end());
        if (!theirs.empty() && theirs.back() == '\0') theirs.pop_back();
        if ((word & 0xC0000000u) == 0xC0000000u) {
          // A label the game builds on its stack from constants in a function's code: read from that code in the executable (`readInlineLabels`), compared with what the oracle read behind the pointer.
          std::string ours = metrics.label(word);
          capToTrace(ours, exp.pointed);
          if (ours != theirs) why = "the text of an inline label (function " + hex(word & 0x3FFFFFu) + " slot " + std::to_string((word >> 22) & 0xFF) + ": kit '" + ours + "', oracle '" + theirs + "')";
        } else if ((word & 0xC0000000u) != 0x40000000u) {
          std::string ours;
          const std::uint32_t textMask = (word & 0xC0000000u) == 0x80000000u && ((word >> 22) & 0xFFu) != 0 ? 0x3FFFFFu : 0x3FFFFFFFu;
          for (std::uint32_t cursor = word & textMask; ours.size() < kTraceTextCap; ++cursor) {
            const std::uint8_t c = exe.u8(cursor);
            if (c == 0) break;
            ours.push_back(static_cast<char>(c));
          }
          if (ours != theirs) why = "the text drawn (kit '" + ours + "', oracle '" + theirs + "')";
        } else {
          std::string ours = metrics.evaluate(word & 0x3FFFFFFFu);   // a format record of the pool
          capToTrace(ours, exp.pointed);
          if (ours != theirs) why = "the formatted text drawn (kit '" + ours + "', oracle '" + theirs + "')";
        }
      }
    }
    if (!why.empty()) {
      result.message = at + "call " + std::to_string(i) + " (" + why + ") at site " + hex(exp.site) + ": kit " + std::to_string(static_cast<int>(got.primitive)) + " [" + callText(got) + "] at " + hex(got.site) + ", oracle " +
                       std::to_string(static_cast<int>(exp.primitive)) + " [" + callText(exp.ints, got.intCount) + "]";
      {   // the texts, when the call has one, so that a difference in a coordinate can be read with its string
        const int shown = textArgument(got.primitive);
        if (shown >= 0 && exp.hasPointed && got.intCount > static_cast<std::size_t>(shown)) {
          const std::uint32_t word = got.ints[static_cast<std::size_t>(shown)];
          std::string theirs(exp.pointed.begin(), exp.pointed.end());
          if (!theirs.empty() && theirs.back() == '\0') theirs.pop_back();
          std::string ours = (word & 0xC0000000u) == 0x40000000u ? metrics.evaluate(word & 0x3FFFFFFFu) : (word & 0xC0000000u) == 0xC0000000u ? metrics.label(word) : std::string("(executable text)");
          result.message += "; text: kit '" + ours + "', oracle '" + theirs + "'";
        }
      }
      return false;
    }
    ++result.callsCompared;
  }
  if (made.size() != want.calls.size()) {
    const bool kitShort = made.size() < want.calls.size();
    const std::size_t i = shared;
    result.message = at + "the kit made " + std::to_string(made.size()) + " primitive calls, the oracle " + std::to_string(want.calls.size()) + "; first extra call " + std::to_string(i) + (kitShort ? " is the oracle's: primitive " +
                     std::to_string(static_cast<int>(want.calls[i].primitive)) + " at " + hex(want.calls[i].site) + " [" + callText(want.calls[i].ints, want.calls[i].ints.size() < 6 ? want.calls[i].ints.size() : 6) + "]"
                                                                : " is the kit's: primitive " + std::to_string(static_cast<int>(made[i]->primitive)) + " at " + hex(made[i]->site) + " [" + callText(*made[i]) + "]");
    return false;
  }
  return true;
}

bool compareSounds(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& want = tk.want;
  auto& services = tk.services;
  const auto& optionCallsLogged = tk.optionCallsLogged;
  // The sound calls. K8 U4: a trace made before W2 does not log the sound driver's option calls (`SoundFn::OptionLevel`, `OptionStereo`): the kit's are left out of the comparison there.
  if (!optionCallsLogged)
    std::erase_if(services.sounds, [](const RecordedSound& s) { return s.function == static_cast<std::uint32_t>(SoundFn::OptionLevel) || s.function == static_cast<std::uint32_t>(SoundFn::OptionStereo); });
  if (services.sounds.size() != want.sounds.size()) {
    result.message = at + "the kit made " + std::to_string(services.sounds.size()) + " sound calls, the oracle " + std::to_string(want.sounds.size());
    return false;
  }
  for (std::size_t i = 0; i < want.sounds.size(); ++i) {
    const RecordedSound& got = services.sounds[i];
    const ExpectedSound& exp = want.sounds[i];
    bool equal = got.function == exp.function && got.site == exp.site;
    for (std::size_t a = 0; equal && a < got.args.size(); ++a) equal = a < exp.ints.size() && static_cast<std::uint32_t>(got.args[a]) == exp.ints[a];
    if (!equal) {
      result.message = at + "sound call " + std::to_string(i) + ": kit " + hex(got.function) + " at " + hex(got.site) + ", oracle " + hex(exp.function) + " at " + hex(exp.site);
      return false;
    }
    ++result.soundsCompared;
  }
  return true;
}

bool compareHelperCalls(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& want = tk.want;
  const auto& options = tk.options;
  auto& frame = tk.frame;
  const auto& ticks = tk.ticks;
  const auto& expected = tk.expected;
  const auto& t = tk.t;
  const auto& scoped = tk.scoped;
  auto& stepped = tk.stepped;
  // A race-side row: the screen's result equals the scope function's return value, and the helpers it drew through (`kit::ext::race::helper`, a direct packet whose ints[0] is the helper's address) are the
  // trace's records of the row's `helpers` addresses: function, site, the integer and float arguments, in order.
  // K8 U4: a dispatcher row with a `helpers` line compares its helper calls the same way (the options' sound page draws its bars and sets the driver's levels through helpers).
  if (scoped || !options.helpers.empty()) {
    // The screen ends (a typed `Exit`) on the tick after which the trace holds no scope; the last tick of the row has no next tick to tell.
    if (scoped && t + 1 < ticks.size()) {
      const bool leaves = !expected[t + 1].inScope;
      if (leaves != (stepped.kind == MenuResultKind::Exit)) {
        result.message = at + (leaves ? "the trace's scope ends here (the race goes on alone), the screen returned code " + std::to_string(stepped.code) + " and does not leave" : "the screen leaves (code " + std::to_string(stepped.code) + ") and the trace's scope goes on");
        return false;
      }
    }
    std::vector<const view::MenuCall*> ours;
    for (const view::MenuCall& c : frame.calls)
      if (c.primitive == MenuPrimitive::DirectPacket && c.intCount > 0 && std::find(options.helpers.begin(), options.helpers.end(), c.ints[0]) != options.helpers.end() &&
          !(c.site >= kHintStripFirst && c.site < kHintStripEnd))   // the hint strip's helper calls are the strip's own state, as on the oracle's side
        ours.push_back(&c);
    for (std::size_t i = 0; i < ours.size() || i < want.helpers.size(); ++i) {
      if (i >= ours.size() || i >= want.helpers.size()) {
        result.message = at + "the kit made " + std::to_string(ours.size()) + " helper calls, the oracle " + std::to_string(want.helpers.size()) + "; first extra: " +
                         (i >= ours.size() ? "the oracle's " + hex(want.helpers[i].function) + " at " + hex(want.helpers[i].site) : "the kit's " + hex(ours[i]->ints[0]) + " at " + hex(ours[i]->site));
        return false;
      }
      const view::MenuCall& got = *ours[i];
      const ExpectedHelper& exp = want.helpers[i];
      std::string why;
      if (got.ints[0] != exp.function) why = "function";
      else if (got.site != exp.site) why = "site";
      for (std::size_t a = 1; why.empty() && a < got.intCount; ++a)
        if (got.ints[a] != (a - 1 < exp.ints.size() ? exp.ints[a - 1] : 0u)) why = "argument " + std::to_string(a - 1);
      for (std::size_t a = 0; why.empty() && a < got.floatCount; ++a)
        if (got.floats[a] != (a < exp.floats.size() ? exp.floats[a] : 0u)) why = "float argument " + std::to_string(a);
      if (!why.empty()) {
        std::string args = "kit [";
        for (std::size_t a = 1; a < got.intCount; ++a) args += (a > 1 ? " " : "") + hex(got.ints[a]);
        args += "] oracle [" + callText(exp.ints, got.intCount > 0 ? got.intCount - 1 : 0) + "]";
        result.message = at + "helper call " + std::to_string(i) + " (" + why + ") of " + hex(exp.function) + " at " + hex(exp.site) + ": kit " + hex(got.ints[0]) + " at " + hex(got.site) + ", " + args;
        return false;
      }
      ++result.helperCallsCompared;
    }
  }
  return true;
}

bool compareCardCalls(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& tick = tk.tick;
  const auto& want = tk.want;
  const auto& trace = tk.trace;
  const auto& options = tk.options;
  auto& frame = tk.frame;
  // The card wrappers (rows with a `card` line): the calls the kit made through `kit::ext::card` (a direct packet whose kind is the wrapper's address, the value the model returned in `extra[0]`) against the trace's
  // second wrapper records of kind S: function, call site and the returned value (not the save-screen scene's: its result is a packet address). The card record's type, result and entry count (`extra[1]` to `extra[3]`)
  // as the tick's last call left them equal the trace's block `0x1E40840` at the tick's end.
  if (!options.cardFile.empty() || options.cardEmpty) {
    std::vector<const view::MenuCall*> ours;
    for (const view::MenuCall& c : frame.calls)
      if (c.primitive == MenuPrimitive::DirectPacket && c.intCount > 0 && isCardWrapper(c.ints[0])) ours.push_back(&c);
    if (ours.size() != want.cards.size()) {
      result.message = at + "the kit made " + std::to_string(ours.size()) + " card calls, the oracle " + std::to_string(want.cards.size());
      return false;
    }
    for (std::size_t i = 0; i < ours.size(); ++i) {
      const view::MenuCall& got = *ours[i];
      const ExpectedCard& exp = want.cards[i];
      std::string why;
      if (got.ints[0] != exp.function) why = "function";
      else if (got.site != exp.site) why = "site";
      else if (exp.function != 0x2AAA60 && static_cast<std::int32_t>(got.extra[0]) != exp.v0) why = "returned value";
      if (!why.empty()) {
        result.message = at + "card call " + std::to_string(i) + " (" + why + "): kit " + hex(got.ints[0]) + " at " + hex(got.site) + " returned " + hex(got.extra[0]) + ", oracle " + hex(exp.function) + " at " + hex(exp.site) +
                         " returned " + hex(static_cast<std::uint32_t>(exp.v0));
        return false;
      }
      ++result.cardCallsCompared;
    }
    // D2009: the record compared is the port's (`0x1E40840 + 0x300 port`) that the tick's last wrapper call on a record was given (its first argument in the trace); a tick's calls are all on one port. A tick
    // whose calls take no record (the save-slot scene, the save side's slot save `0x2ABC18`, whose first argument is the slot) compares port 0's: the save side has no other port.
    constexpr std::uint32_t kRecordPort0 = 0x1E40840, kRecordPort1 = 0x1E40B40;
    std::uint32_t record = kRecordPort0;
    for (std::size_t i = want.cards.size(); i-- > 0;)
      if (!want.cards[i].ints.empty() && (want.cards[i].ints[0] == kRecordPort0 || want.cards[i].ints[0] == kRecordPort1)) {
        record = want.cards[i].ints[0];
        break;
      }
    const int cardBlock = trace.blockIndex(record);
    if (cardBlock < 0 || tick.blocks[static_cast<std::size_t>(cardBlock)].size() < 0x18) {
      result.message = at + "a card row needs the trace's block " + hex(record) + " (at least 0x18 bytes): the card record is not compared without it";
      return false;
    }
    if (!ours.empty()) {
      const std::vector<std::uint8_t>& block = tick.blocks[static_cast<std::size_t>(cardBlock)];
      const view::MenuCall& last = *ours.back();
      const struct { const char* name; std::size_t offset; std::uint32_t ours; } fields[] = {{"type", 0x08, last.extra[1]}, {"result", 0x10, last.extra[2]}, {"entry count", 0x14, last.extra[3]}};
      for (const auto& field : fields)
        if (field.offset + 4 <= block.size() && le32(block, field.offset) != field.ours) {
          result.message = at + "card record " + field.name + " (RAM " + hex(record + static_cast<std::uint32_t>(field.offset)) + "): kit " + hex(field.ours) + ", oracle " + hex(le32(block, field.offset));
          return false;
        }
    }
  }
  return true;
}

bool compareLoaderPolls(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& want = tk.want;
  const auto& trace = tk.trace;
  const auto& options = tk.options;
  auto& services = tk.services;
  // The loader's polls: the kit's calls of `MenuServices::loader` against the polls the menu code made in the trace (function, site, and the arguments the oracle logs for the resource load and the file read).
  // A status poll the trace does not log (`isStatusPoll`: only traces made for W7 log them) is left out only where the row declares it (`unlogged-poll <function>@<site>`, walk_table.h): the oracle's game made it
  // too, unseen (k8-end-c, tick 20505: on its first tick in state 1, its wait count 0, below 0x12D, the report calls the card-ready query `0x297FE0` from `0x24F988` [read @ 0x24F968 to 0x24F988], and its state
  // word shows the answer: ready). Its answer is still checked through the screen's words. Any other unlogged kit poll stays in the list and fails the count or the order below. The skipped ones are counted.
  std::vector<const RecordedPoll*> kitPolls;
  for (const RecordedPoll& p : services.polls) {
    // A stream wait the kit makes from inside the library's own range (`0x29A5F8`, which the music player's hand-off calls) is the library's: the trace logs no poll for it (the expected side leaves it out the same way),
    // only the patch's echo, which the services' stream wait already recorded as a sound.
    if (p.function == static_cast<std::uint32_t>(LoaderFn::StreamWait) && p.site >= 0x29A500 && p.site < 0x29A700) continue;
    bool declared = false;
    if (isStatusPoll(p.function) && trace.functionAt(p.function) < 0)
      for (const WalkRow::UnloggedPoll& u : options.unloggedPolls) declared = declared || (u.function == p.function && u.site == p.site);
    if (declared) ++result.statusPollsUnlogged;
    else kitPolls.push_back(&p);
  }
  if (kitPolls.size() != want.menuPolls.size()) {
    result.message = at + "the kit made " + std::to_string(kitPolls.size()) + " loader polls, the oracle " + std::to_string(want.menuPolls.size());
    for (const RecordedPoll* p : kitPolls) result.message += "; kit " + hex(p->function) + " at " + hex(p->site);
    for (const ExpectedPoll& p : want.menuPolls) result.message += "; oracle " + hex(p.function) + " at " + hex(p.site);
    return false;
  }
  for (std::size_t i = 0; i < want.menuPolls.size(); ++i) {
    const RecordedPoll& got = *kitPolls[i];
    const ExpectedPoll& exp = want.menuPolls[i];
    bool equal = got.function == exp.function && got.site == exp.site;
    if (equal && exp.function == static_cast<std::uint32_t>(LoaderFn::ResourceLoad))
      for (std::size_t a = 0; equal && a < 3; ++a) equal = a < got.args.size() && a < exp.ints.size() && static_cast<std::uint32_t>(got.args[a]) == exp.ints[a];
    if (equal && (isStatusPoll(exp.function) || exp.function == kMenusLoad)) {   // every logged argument, and the kit must pass as many; of the file poll `0x293950(buffer, name)` the stack buffer is skipped
      equal = got.args.size() == exp.ints.size();
      for (std::size_t a = exp.function == 0x293950 ? 1 : 0; equal && a < exp.ints.size(); ++a) equal = static_cast<std::uint32_t>(got.args[a]) == exp.ints[a];
    }
    if (equal && (exp.function == static_cast<std::uint32_t>(LoaderFn::FileLoad) || exp.function == kGarageFileRead)) equal = got.args.size() > 1 && exp.ints.size() > 1 && static_cast<std::uint32_t>(got.args[1]) == exp.ints[1];   // the file number
    if (!equal) {
      result.message = at + "loader poll " + std::to_string(i) + ": kit " + hex(got.function) + " at " + hex(got.site) + ", oracle " + hex(exp.function) + " at " + hex(exp.site);
      return false;
    }
  }

  // The library's draws.
  if (services.drawSites.size() != want.drawSites.size()) {
    result.message = at + "the kit drew " + std::to_string(services.drawSites.size()) + " random numbers, the oracle " + std::to_string(want.drawSites.size());
    return false;
  }
  result.drawsCompared += want.drawSites.size();
  return true;
}

bool compareMenuBlock(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& tick = tk.tick;
  const auto& want = tk.want;
  const auto& options = tk.options;
  auto& state = tk.state;
  const auto& menuBlock = tk.menuBlock;
  // The menu block: every word below the pointer words the loader fills (`0x1E308C8` on).
  const std::vector<std::uint8_t>& theirBlock = tick.blocks[static_cast<std::size_t>(menuBlock)];
  // K8 ending, a `menus-reload` row only: while the menus' loader runs (the runner's poll of `0x24C838`) it works on the menus' words inside its busy polls: it stores its heap address in the round models'
  // table `0x1E30880`, resets the information line, and its own card query writes the card status `0x1E30830` (3, then 0 again on the done tick). The kit applies the loader's whole effect on the done poll
  // (`MenuKit::loaderResets`: the models' word then holds the loader's handle), which is compared like any other tick; a busy poll skips each of those words from the tick the row names for it on.
  const bool loaderPolled = std::any_of(want.menuPolls.begin(), want.menuPolls.end(), [](const ExpectedPoll& p) { return p.function == kMenusLoad; });
  const WalkRow::MenusReload& reload = options.menusReload;
  const bool loaderBusy = reload.on() && loaderPolled && state.block[blockIndex(0x1E30880)] != pointer_word::kLoaderHandle;
  const bool modelsMoved = loaderBusy && tick.counter >= reload.models, lineReset = loaderBusy && tick.counter >= reload.line, cardQueried = loaderBusy && tick.counter >= reload.card;
  // D1773, a `race-load` row: the race loader stores its heap address in the same table word (`k8-w3-c1` 2133, a host value; the row's `race-load-writes`); it is the only block word it writes.
  const bool raceLoadPolled = std::any_of(want.menuPolls.begin(), want.menuPolls.end(), [](const ExpectedPoll& p) { return p.function == static_cast<std::uint32_t>(LoaderFn::RaceLoad); });
  const bool raceLoading = options.raceLoad.modelsFrom != 0 && tick.counter >= options.raceLoad.modelsFrom && raceLoadPolled;
  // And it loads the layout block `0x250848` (`k8-w3-c1` 2142, the row's third tick), which resets the information line, as the menus' loader does.
  const bool raceLineReset = options.raceLoad.lineFrom != 0 && tick.counter >= options.raceLoad.lineFrom && raceLoadPolled;
  for (std::size_t i = 0; i < kComparedBlockWords; ++i) {
    if ((modelsMoved || raceLoading) && i == blockIndex(0x1E30880)) continue;   // the models' table, until the kit's poll answers done; or the race loader's heap
    if (cardQueried && i == blockIndex(0x1E30830)) continue;   // the card status the loader's own card query writes
    const std::uint32_t theirs = le32(theirBlock, i * 4);
    // The loader's addresses are host values: the words of `pointer_word` are compared as set or not set (`0x1E30880` only in a `menus-reload` row: elsewhere the kit never holds the loader's handle there).
    // A word the kit holds exactly (a value the row started with and the screen left) is compared exactly; a word the screen set to the handle must be set in the trace too.
    const bool asPointer = pointer_word::isPointerWord(i) && (i != blockIndex(0x1E30880) || reload.on());
    const bool different = asPointer && state.block[i] == pointer_word::kLoaderHandle ? theirs == 0 : state.block[i] != theirs;
    if (different) {
      result.message = at + "menu block word " + hex(kMenuBlockAddress + static_cast<std::uint32_t>(i) * 4) + ": kit " + hex(state.block[i]) + ", oracle " + hex(theirs);
      return false;
    }
    ++result.wordsCompared;
  }
  tk.lineReset = lineReset || raceLineReset;
  return true;
}

bool compareScreenWords(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& tick = tk.tick;
  auto& state = tk.state;
  const auto& scoped = tk.scoped;
  const auto& poolMirror = tk.poolMirror;
  const auto& poolRow = tk.poolRow;
  const auto& traceWord = tk.traceWord;
  auto& stepped = tk.stepped;
  // The screen's own words (a scoped row): the pool's mirrored words against the trace's blocks at the tick's end.
  for (std::size_t i = 0; i < poolMirror.size(); ++i) {
    std::uint32_t theirs = 0;
    traceWord(tick, poolMirror[i], theirs);
    // The tick the pause ends on: the race, no longer paused, steps its animation table once after the scope, so the animation words (0x1DABF38 to 0x1DABF4C) are the race's then.
    const bool racesAnimation = scoped && stepped.kind == MenuResultKind::Exit && poolMirror[i] >= kRaceAnimationFirst && poolMirror[i] <= kRaceAnimationLast;
    // A loader address (the heap mark): the kit stores `kLoaderHandle` where the game stores the mark, compared as set (as the menu block's pointer words).
    const bool loaderWord = std::find(tk.mirror.loaderWords.begin(), tk.mirror.loaderWords.end(), poolMirror[i]) != tk.mirror.loaderWords.end();
    const bool different = loaderWord && state.screen[poolRow][i] == pointer_word::kLoaderHandle ? theirs == 0 : state.screen[poolRow][i] != theirs;
    if (!racesAnimation && different) {
      result.message = at + "the screen's word " + hex(poolMirror[i]) + ": kit " + hex(state.screen[poolRow][i]) + ", oracle " + hex(theirs);
      return false;
    }
    ++result.wordsCompared;
  }
  return true;
}

bool compareLivePads(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& tick = tk.tick;
  const auto& mirror = tk.mirror;
  auto& livePads = tk.livePads;
  const auto& livePadBlock = tk.livePadBlock;
  // K8 U4d: the controller pages edit the pads' live set-up (0x1DBFAF0, 0xB8 bytes) in place: what the page left in the host's copy is the trace's block at the tick's end. Every byte is compared, so
  // the writes of the presets (`0x20EBF8`) and of the settings the pages keep are proved. The record (`record on`) holds the saved copy.
  if (livePadBlock >= 0 && mirror.screen.rfind("controller", 0) == 0) {
    const std::vector<std::uint8_t>& after = tick.blocks[static_cast<std::size_t>(livePadBlock)];
    for (std::size_t i = 0; i < livePads.size() && i < after.size(); ++i) {
      if (livePads[i] != after[i]) {
        result.message = at + "the pad set-up's byte +" + hex(static_cast<std::uint32_t>(i)) + " (0x1DBFAF0): kit " + hex(livePads[i]) + ", oracle " + hex(after[i]);
        return false;
      }
    }
    ++result.wordsCompared;
  }
  return true;
}

bool compareLettersPose(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& tick = tk.tick;
  const auto& trace = tk.trace;
  const auto& exe = tk.exe;
  auto& frame = tk.frame;
  auto& made = tk.made;
  // The 3D letters' pose of the tick's last letters call.
  {
    const std::string why = frame.scenes.empty() ? lettersPoseDifference(trace, exe, tick, made) : std::string();
    if (!why.empty()) {
      result.message = at + why;
      return false;
    }
  }
  return true;
}

bool compareGenerator(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& tick = tk.tick;
  const auto& options = tk.options;
  auto& state = tk.state;
  const auto& generatorBlock = tk.generatorBlock;
  const auto& raceAroundSeed = tk.raceAroundSeed;
  // The game's generator. `race-around on`: the race drew from it around the scope, so the trace's word is not the screen's; the screen must have left it as the tick's seed (it draws nothing from it).
  if (generatorBlock >= 0 && options.raceAround) {
    if (state.outside[kit::ext::runner::kGameRngWord] != raceAroundSeed) {
      result.message = at + "the screen drew from the game's generator inside a race-around row: kit " + hex(state.outside[kit::ext::runner::kGameRngWord]) + ", seeded " + hex(raceAroundSeed);
      return false;
    }
    ++result.wordsCompared;
  }
  if (generatorBlock >= 0 && !options.raceAround) {
    const std::uint32_t theirs = le32(tick.blocks[static_cast<std::size_t>(generatorBlock)], 4);
    if (state.outside[kit::ext::runner::kGameRngWord] != theirs) {
      result.message = at + "the game's generator state: kit " + hex(state.outside[kit::ext::runner::kGameRngWord]) + ", oracle " + hex(theirs);
      return false;
    }
    ++result.wordsCompared;
  }
  return true;
}

bool compareKitState(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& tick = tk.tick;
  const auto& want = tk.want;
  const auto& trace = tk.trace;
  auto& state = tk.state;
  const auto& scoped = tk.scoped;
  auto& error = tk.error;
  auto& stepped = tk.stepped;
  auto& lineReset = tk.lineReset;
  // D1773, a `race-load` row: the race loader loads the preview's files over the colour table (`k8-w3-c1`: from 2055, its third poll; the menus' loader reloads it when the player ends). From the tick the row's
  // `race-load-writes` names, on a tick that polls the loader, the table is not the menus' and is not compared; the slots, the fades and the strip still are (the line until the row's line tick).
  const WalkRow::RaceLoad& raceLoad = tk.options.raceLoad;
  const bool tableOverwritten = raceLoad.coloursFrom != 0 && tick.counter >= raceLoad.coloursFrom &&
                                std::any_of(want.menuPolls.begin(), want.menuPolls.end(), [](const ExpectedPoll& p) { return p.function == static_cast<std::uint32_t>(LoaderFn::RaceLoad); });
  // The kit's own state: the colour table (the fades change it in place), its save slots and the two fade counters.
  KitState theirKit;
  if (!kitStateOf(trace, tick, theirKit, error)) {
    result.message = error;
    return false;
  }
  for (std::size_t i = 0; i < kColourEntries && !tableOverwritten; ++i)
    if (state.kit.colours[i] != theirKit.colours[i]) {
      result.message = at + "colour table entry " + hex(static_cast<std::uint32_t>(i)) + ": kit " + hex(state.kit.colours[i]) + ", oracle " + hex(theirKit.colours[i]);
      return false;
    }
  // The slots the trace holds (an older trace's block is 0x20 bytes: slots 0 to 7; since k8-w1-v7 the block `1D6AC20:C` holds slots 8 to 10).
  const std::size_t slotsHeld = std::min(kColourSlots, tick.blocks[static_cast<std::size_t>(trace.blockIndex(kColourSlotBlock))].size() / 4 + (trace.blockIndex(kColourSlotsMoreBlock) >= 0 ? 3 : 0));
  for (std::size_t i = 0; i < slotsHeld; ++i)
    if (state.kit.slots[i] != theirKit.slots[i] && (want.raceSlots & (1u << i)) == 0) {
      result.message = at + "colour slot " + std::to_string(i) + ": kit " + hex(state.kit.slots[i]) + ", oracle " + hex(theirKit.slots[i]);
      return false;
    }
  if (state.kit.fadeIn != theirKit.fadeIn || state.kit.fadeOut != theirKit.fadeOut) {
    result.message = at + "fade counters: kit " + std::to_string(state.kit.fadeIn) + "/" + std::to_string(state.kit.fadeOut) + " (in/out), oracle " + std::to_string(theirKit.fadeIn) + "/" + std::to_string(theirKit.fadeOut);
    return false;
  }
  result.wordsCompared += (tableOverwritten ? 0 : kColourEntries) + slotsHeld + 2;

  // The button-hint strip: the record and the animation's entry 0, word by word.
  {
    const auto ours = stripWords(state.kit.strip);
    const auto theirs = stripWords(theirKit.strip);
    // The tick the pause ends on: the race steps its animation table once after the scope, and the strip's animation is the table's entry 0 (the words from "animation flags" on).
    const std::size_t compared = scoped && stepped.kind == MenuResultKind::Exit ? kStripWordsBeforeAnimation : ours.size();
    for (std::size_t i = 0; i < compared; ++i)
      if (ours[i].value != theirs[i].value) {
        result.message = at + "hint strip " + ours[i].name + ": kit " + hex(ours[i].value) + ", oracle " + hex(theirs[i].value);
        return false;
      }
    result.wordsCompared += ours.size();
  }

  // The information line: the glyph buffer and its state, word by word. (Not in a busy poll of a `menus-reload` row from the line's tick on: the loader loads the layout block `0x250848` inside, which resets the
  // line; nor, in a `race-load` row, on a tick that polls the race loader from the row's line tick on, for the same reason.)
  if (!lineReset) {
    const std::string difference = infoDifference(state.kit.info, theirKit.info);
    if (!difference.empty()) {
      result.message = at + difference;
      return false;
    }
    result.wordsCompared += kInfoBufferLength + 13;
  }
  return true;
}

bool compareRecord(TickCheck& tk) {
  auto& result = tk.result;
  const auto& at = tk.at;
  const auto& tick = tk.tick;
  const auto& want = tk.want;
  const auto& options = tk.options;
  auto& state = tk.state;
  auto& record = tk.record;
  const auto& scoped = tk.scoped;
  const auto& recordBlock = tk.recordBlock;
  auto& stepped = tk.stepped;
  // The record (`record on`): every byte of the slot, and the 24 words below it.
  if (options.record) {
    const std::vector<std::uint8_t>& block = tick.blocks[static_cast<std::size_t>(recordBlock)];
    // The tick a race-side screen ends (retire, leave), the race's own code after it adds the race's distance to the odometer (`0x24D008`, the host's step, not the screen's): the oracle logs that call (kind V,
    // its argument the distance) and the harness applies the career rule `add_race_distance` with it and the race mode, so every byte of the record is still compared (docs/status/k8/u2b.md).
    if (scoped && stepped.kind == MenuResultKind::Exit && want.hasDistance) career::add_race_distance(record, want.distance, state.outside[pause_game::kOutsideMode]);
    for (std::size_t i = 0; i < outside_word::kRecordPrefixWords; ++i) {
      const std::uint32_t theirs = le32(block, i * 4);
      if (state.outside[outside_word::kRecordPrefix + i] != theirs) {
        result.message = at + "record prefix word " + hex(kRecordBlock + static_cast<std::uint32_t>(i) * 4) + ": kit " + hex(state.outside[outside_word::kRecordPrefix + i]) + ", oracle " + hex(theirs);
        return false;
      }
    }
    const std::vector<std::uint8_t> ours = bytesOf(record);
    for (std::size_t i = 0; i < ours.size(); ++i)
      if (ours[i] != block[kRecordPrefixBytes + i]) {
        result.message = at + "record byte at slot offset " + hex(static_cast<std::uint32_t>(i)) + " (RAM " + hex(kRecordBlock + static_cast<std::uint32_t>(kRecordPrefixBytes + i)) + "): kit " + hex(ours[i]) +
                         ", oracle " + hex(block[kRecordPrefixBytes + i]);
        return false;
      }
    result.wordsCompared += (outside_word::kRecordPrefixWords + ours.size()) / 4;
  }
  return true;
}

void finishRow(RowResult& result, const RunOptions& options, const ExeImage& exe, ExeMetrics& metrics, career::RecordingSaveStore& saveStore) {
  // A row must compare a primitive call; a row of an attract-list handler (K8: the ending's set-up draws nothing) may compare sound or helper calls instead.
  const bool handlerRow = isEndingScreen(options.screen);
  result.passed = result.callsCompared != 0 || (handlerRow && (result.soundsCompared != 0 || result.helperCallsCompared != 0));
  if (!result.passed) result.message = handlerRow ? "no call was compared" : "no primitive call was compared";
  if (exe.misses() != 0 || metrics.unresolved() != 0) {
    result.passed = false;
    result.message = "the executable could not answer " + std::to_string(exe.misses()) + " reads, and " + std::to_string(metrics.unresolved()) + " text widths were asked of text that is not in it";
  }
  // `card-written` (K8 U3a): what the screens saved, as the game's data file, against the oracle's card at the walk's end.
  if (result.passed && !options.cardWritten.empty()) {
    std::ifstream in(options.cardWritten, std::ios::binary);
    const std::vector<std::uint8_t> want((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const auto file = std::make_unique<career::SaveFile>();
    file->icon_set_flag = saveStore.iconSetFlag();   // the data file's flag (0x69D0): the oracle's card holds the one the slot save left
    for (std::size_t slot = 0; slot < career::kSlotCount; ++slot) {
      core::Outcome<career::Record> saved = saveStore.load(slot);
      if (saved.ok()) file->slots[slot].record = saved.value;
    }
    const core::Outcome<std::vector<std::uint8_t>> encoded = career::encode(*file);
    if (!in || want.empty()) {
      result.passed = false;
      result.message = "card-written: cannot read " + options.cardWritten;
    } else if (!encoded.ok()) {
      result.passed = false;
      result.message = "card-written: the store's slots do not encode: " + encoded.error;
    } else if (encoded.value != want) {
      std::size_t at = 0;
      while (at < want.size() && at < encoded.value.size() && want[at] == encoded.value[at]) ++at;
      result.passed = false;
      result.message = "card-written: the saved file differs from the oracle's at byte " + hex(static_cast<std::uint32_t>(at)) + " (" + std::to_string(encoded.value.size()) + " and " + std::to_string(want.size()) + " bytes)";
    } else {
      result.cardFileBytesCompared = want.size();
    }
  }
}

}  // namespace

// The VS pool's loader addresses: the car page's copies of the heap mark and the heap mark itself (0x335004, which the entry's first state copies and the loader moves).
constexpr std::array<std::uint32_t, 3> kVsLoaderWords = {kit::ext::vs::kLoaderAddressWords[0], kit::ext::vs::kLoaderAddressWords[1], kit::ext::vs::kLoaderHeapMark};

MirroredPool mirroredPool(const std::string& rowLabel) {
  const auto names = [&](const char* screen) { return rowLabel == screen || rowLabel.rfind(std::string(screen) + "_", 0) == 0; };
  if (rowLabel == "pause_game") return {"pause_game", pause_game::kPoolAddresses, 5};   // the pause's cursor y
  if (rowLabel == "replay_offer") return {"replay_offer", replay_offer::kPoolAddresses, replay_offer::kCounter};   // K8 RP: the replay overlay's counter
  // The options menu's row from its entry clears the word at its first tick, and every sound page row starts at the page's entry, which saves the levels over the word: the control cannot apply there.
  if (names("options_menu")) return {"options_menu", options_menu::kPoolAddresses, options_menu::kSteps, rowLabel == "options_menu"};
  if (names("sound_setup")) return {"sound_setup", sound_setup::kPoolAddresses, sound_setup::kSaved, true};
  // K8 U4b: the screen position page keeps the two settings, its machine's record and its four arrow animations; the control moves x, which the entry copies into the record (so it is noticed from the entry on).
  if (names("screen_position")) return {"screen_position", screen_position::kPoolAddresses, screen_position::kOffsetX};
  // The music player's time of day: the hub's word, written only when the decision's fade ends (a changed entry value is noticed at once).
  if (names("music_player")) return {"music_player", music_player::kPoolAddresses, music_player::kTimeOfDay};
  // K8 U4c: the controller page's words (its step word, its machine's state, its record and six animations); the control changes the record's word +4, which the set-up does not write (so the comparison of
  // the words notices it at once).
  if (names("controller1_setup")) return {"controller1_setup", controller_page::kPoolAddresses, controller_page::kRecord + 1};
  if (names("controller2_setup")) return {"controller2_setup", controller_page::kPoolAddresses, controller_page::kRecord + 1};
  // K8 G1: the garage's load words, its camera's eased x and the car scene's load step; the control changes the last load's count, which no state but a load's end writes (noticed at once).
  // pt-select: the factory's car page and number editor rows (W5e on) mirror the screen's words; the control changes the car page's page word, or the number for the editor's rows.
  if (names("factory_car")) return {"factory", factory::kPoolAddresses, factory::kPageWord};
  if (names("factory_number")) return {"factory", factory::kPoolAddresses, factory::kNumberWord};
  // pt-select: the demo's rows (`garage_demo...`, W15d) also mirror the turntable's two load steps, which only the traces from W15d on hold.
  if (names("garage_demo")) return {"garage", garage::kDemoPoolAddresses, garage::kLoadCount};
  if (names("garage")) return {"garage", garage::kPoolAddresses, garage::kLoadCount};
  // K8, the ending: both handlers' words live in the staff roll's pool. The control changes the staff roll's tick, which the set-up's first state clears (not run on its rows from the entry).
  if (names("ending_setup")) return {"ending_credits", kit::ext::ending::kPoolAddresses, kit::ext::ending::kTickWord, true};
  if (names("ending_credits")) return {"ending_credits", kit::ext::ending::kPoolAddresses, kit::ext::ending::kTickWord};
  // D2009, the VS menu: the dispatcher and its 14 states keep the machine in the VS entry's pool (kit/ext/vs_machine.h); rows are labelled `vs_entry...` or `vs_state_NN...`. The control changes the state byte's
  // word (0x1E49828), which the dispatcher's first tick clears (so not on a row from the entry).
  if (names("vs_entry")) return {"vs_entry", kit::ext::vs::kPoolAddresses, (kit::ext::vs::kState - kit::ext::vs::kBlockAddress) / 4, rowLabel == "vs_entry", kVsLoaderWords};
  if (rowLabel.rfind("vs_state_", 0) == 0) return {"vs_entry", kit::ext::vs::kPoolAddresses, (kit::ext::vs::kState - kit::ext::vs::kBlockAddress) / 4, false, kVsLoaderWords};
  return {};
}

bool optionsOfRow(const WalkRow& row, RunOptions& options, std::string& skipWhy) {
  options.from = row.from;
  options.to = row.to;
  options.record = row.record;
  options.pollSites = row.pollSites;
  options.screen = row.screen;
  options.scope = row.scope;
  options.helpers = row.helpers;
  options.raceAround = row.raceAround;
  options.menusReload = row.menusReload;
  options.unloggedPolls = row.unloggedPolls;
  options.librarySounds = row.librarySounds;
  options.raceLoad = row.raceLoad;
  if (!row.cardWritten.empty()) {   // K8 U3a: the oracle's card at the walk's end, beside the trace (never committed)
    const char* traces = std::getenv("KAMATA_MENU_TRACES");
    options.cardWritten = traces != nullptr ? std::string(traces) + "/" + row.cardWritten : std::string();
    if (traces == nullptr || !std::ifstream(options.cardWritten, std::ios::binary).good()) {
      skipWhy = "the written card " + row.cardWritten + " is not there (KAMATA_MENU_TRACES)";
      return false;
    }
  }
  if (row.card == "empty") {
    options.cardEmpty = true;
  } else if (!row.card.empty()) {
    // The card's file is the walk's input, outside git (docs/formats/SAVE.md): a missing folder variable or file skips the row, never passes it; one that is there and unreadable fails in the row.
    const char* cards = std::getenv("KAMATA_MENU_CARDS");
    options.cardFile = cards != nullptr ? std::string(cards) + "/" + row.card : std::string();
    if (cards == nullptr || !std::ifstream(options.cardFile, std::ios::binary).good()) {
      skipWhy = "the card file " + row.card + " is not there (KAMATA_MENU_CARDS)";
      return false;
    }
  }
  if (row.card1 == "empty") {
    options.card1Empty = true;
  } else if (!row.card1.empty()) {   // D2009: port 1's card, resolved as port 0's
    const char* cards = std::getenv("KAMATA_MENU_CARDS");
    options.card1File = cards != nullptr ? std::string(cards) + "/" + row.card1 : std::string();
    if (cards == nullptr || !std::ifstream(options.card1File, std::ios::binary).good()) {
      skipWhy = "the card file " + row.card1 + " is not there (KAMATA_MENU_CARDS)";
      return false;
    }
  }
  return true;
}

RowResult runRow(const MenuTrace& trace, const ExeImage& exe, const WalkFile& walk, const RunOptions& options) {
  RowResult result;
  std::vector<TraceTick> ticks;
  MenuTrace::Before before;
  std::string error;
  if (!trace.readSpan(options.from, options.to, ticks, before, error)) {
    result.message = error;
    return result;
  }
  if (ticks.empty() || !before.hasEntry) {
    result.message = "the trace holds no ticks in " + std::to_string(options.from) + ".." + std::to_string(options.to) + " or none before them";
    return result;
  }
  const int menuBlock = trace.blockIndex(kMenuBlockAddress);
  const int padBlock = trace.blockIndex(0x368380);
  if (menuBlock < 0 || padBlock < 0) {
    result.message = "the trace does not hold the menu block or the pad records";
    return result;
  }

  std::vector<ExpectedTick> expected;
  for (const TraceTick& t : ticks) {
    expected.push_back(expectedOf(trace, t, walk, options.pollSites, options.menusReload.on(), options.scope, options.helpers, options.librarySounds, options.raceLoad));
    if (!expected.back().error.empty()) {
      result.message = "tick " + std::to_string(t.counter) + ": " + expected.back().error;
      return result;
    }
  }

  // `record on`: the record and the words below it start from the trace's block.
  const int recordBlock = trace.blockIndex(kRecordBlock);
  career::Record record{};
  if (options.record && recordBlock < 0) {
    result.message = "record on: the trace does not hold the block 0x1E2D100";
    return result;
  }
  const int generatorBlock = trace.blockIndex(kGeneratorBlock);

  // A race-side row (`scope`, walk_table.h): the screen is stepped by its name, and what it keeps in its pool is the words the screen header lists (`pause_game::kPoolAddresses`), seeded from the trace and compared.
  const bool scoped = options.scope.entry != 0;
  // K8 U4: a dispatcher screen may mirror its pool too (`mirroredPool`): its rows are labelled with the screen's name, alone or followed by `_` and a part.
  const MirroredPool mirror = mirroredPool(options.screen);
  const std::span<const std::uint32_t> poolMirror = mirror.addresses;
  std::size_t screenRow = 0;
  if (scoped || !poolMirror.empty()) {
    const int found = findScreenByName(scoped ? options.screen : mirror.screen);
    if (found < 0) {
      result.message = "the screen '" + options.screen + "' is not in the registry";
      return result;
    }
    screenRow = static_cast<std::size_t>(found);
  }
  // The row whose pool holds the mirrored words: the screen's own, except where two screens share one pool (K8: the ending's set-up keeps its words in the staff roll's, kit/ext/ending_state.h).
  std::size_t poolRow = screenRow;
  if (!poolMirror.empty()) {
    const int found = findScreenByName(mirror.screen);
    if (found < 0) {
      result.message = "the pool's screen '" + mirror.screen + "' is not in the registry";
      return result;
    }
    poolRow = static_cast<std::size_t>(found);
  }
  // The block of the trace that holds a word of the game (the pool's mirrored words), at a tick's end.
  const auto traceWord = [&](const TraceTick& at, std::uint32_t address, std::uint32_t& value) {
    const auto& infos = trace.blockInfo();
    for (std::size_t b = 0; b < infos.size(); ++b)
      if (!infos[b].indirect && address >= infos[b].address && address + 4 <= infos[b].address + infos[b].length && at.blocks[b].size() >= address - infos[b].address + 4) {
        value = le32(at.blocks[b], address - infos[b].address);
        return true;
      }
    return false;
  };

  // The entry state: the trace's menu block at the end of the tick before the row, the kit's own state at its start values, the colour table inferred. A scoped row takes it again at the start of each run of
  // ticks that hold the scope (`at` is then the last tick before the run: the race went on in between).
  MenuState state = makeMenuStart();
  const auto loadState = [&](const TraceTick& at, bool firstLoad) {
    const std::vector<std::uint8_t>& entryBlock = at.blocks[static_cast<std::size_t>(menuBlock)];
    for (std::size_t i = 0; i < kBlockWords && (i + 1) * 4 <= entryBlock.size(); ++i) state.block[i] = le32(entryBlock, i * 4);
    if (!kitStateOf(trace, at, state.kit, error)) {
      result.message = error;
      return false;
    }
    // The negative controls change one thing of the entry: the entering fade's counter (a timer of the kit), or the list's selection (a word of the block). Either must make the comparison fail.
    if (firstLoad && options.perturbation == Perturbation::FadeTimer) state.kit.fadeIn -= 4;
    // K8 U4b: 4 where the entry's selection is already 3 (the options' rows back from the screen position page), so that the control changes something.
    if (firstLoad && options.perturbation == Perturbation::Selection) state.block[word::kSelV] = state.block[word::kSelV] == 3 ? 4 : 3;
    if (firstLoad && options.perturbation == Perturbation::HintStrip) state.kit.strip.animPosition += 1;
    if (firstLoad && options.perturbation == Perturbation::SceneTimer) state.block[word::kTimer18] += 1;
    if (recordBlock >= 0) {
      // Every row starts with the record as the trace's block holds it at the entry tick (the screens read it: U1b's request u1b-record-seed); `record on` also compares it, and the words below the slot, every tick.
      const std::vector<std::uint8_t>& entryRecord = at.blocks[static_cast<std::size_t>(recordBlock)];
      record = recordOf(entryRecord);
      for (std::size_t i = 0; i < outside_word::kRecordPrefixWords && (i + 1) * 4 <= entryRecord.size(); ++i) state.outside[outside_word::kRecordPrefix + i] = le32(entryRecord, i * 4);
      if (firstLoad && options.perturbation == Perturbation::Record) ++record.race_count;
    }
    if (generatorBlock >= 0) state.outside[kit::ext::runner::kGameRngWord] = le32(at.blocks[static_cast<std::size_t>(generatorBlock)], 4);
    const bool poolControl = firstLoad && options.perturbation == Perturbation::ScreenWord;
    for (std::size_t i = 0; i < poolMirror.size(); ++i) {
      std::uint32_t value = 0;
      if (!traceWord(at, poolMirror[i], value)) {
        result.message = "the trace does not hold the screen's word " + hex(poolMirror[i]) + " (a block of the pause's words is needed)";
        return false;
      }
      state.screen[poolRow][i] = value;
    }
    if (poolControl && !poolMirror.empty()) state.screen[poolRow][mirror.controlWord] += 3;   // a screen's own word (the pause's cursor y) changed at the entry: the comparison of the words or of the helper arguments must notice
    return true;
  };
  if (!scoped && !loadState(before.entry, true)) return result;
  bool previousScoped = false, loadedOnce = false;

  KitTables tables;
  for (std::size_t row = 0; row < 2; ++row)
    for (std::size_t i = 0; i < 9; ++i) tables.hintSprites[row][i] = exe.u32(kHintSpriteTable + static_cast<std::uint32_t>(row * 9 + i) * 4);
  for (std::size_t b = 0; b < tables.profileAdvance.size(); ++b)
    tables.profileAdvance[b] = exe.f32(kGlyphAdvanceTable + static_cast<std::uint32_t>(static_cast<std::int32_t>(static_cast<std::int8_t>(b)) * 4));
  tables.profileScale = exe.f32(kProfileScale);
  for (std::size_t i = 0; i < tables.gauge.size(); ++i) tables.gauge[i] = static_cast<std::int32_t>(exe.u32(kGaugeTable + static_cast<std::uint32_t>(i) * 4));
  tables.gaugeDivisor = exe.f32(kGaugeDivider);
  if (options.silhouetteFrames) tables.silhouetteFrames = *options.silhouetteFrames;
  ExeMetrics metrics(exe);
  tables.metrics = &metrics;
  const ui::menu::kit::ext::exe::ExeTables exeTables = readExeTables(exe);   // the tables the screens read from the executable (name entry, status report, record defaults)
  tables.exe = &exeTables;
  TraceTextBank textBank;
  tables.textBank = &textBank;
  const int bankPointerBlock = trace.blockIndex(kTextBankPointer), bankBlock = trace.indirectBlockIndex(kTextBankPointer);
  if (bankPointerBlock < 0 || bankBlock < 0) {
    result.message = "the trace does not hold the text bank (the pointer word and the indirect block at 0x335014: k8-w1-v6 or later is needed)";
    return result;
  }

  RecordingServices services;
  services.librarySounds = &options.librarySounds;
  {
    static const std::vector<std::uint32_t> kNoLibrarySounds;   // the music's state before the span: from the screens' own calls only, as before `library-sound`
    SoundFilter filter(kNoLibrarySounds);
    for (const TraceCall& call : before.soundCalls) {
      const std::uint32_t address = trace.functions()[call.function].address;
      if (!filter.keep(call, address)) continue;
      std::vector<std::int32_t> args(call.ints.begin(), call.ints.end());
      services.apply(static_cast<SoundFn>(address), args);
    }
  }

  view::MenuCallFrame frame;
  CallRecorder recorder;
  career::RecordingSaveStore saveStore;   // the context's store (contract K1): a walk that answers the save prompt with YES would find its save in the log
  // A row with a `card` line: the walk's card file, decoded through the career codec, is the store's content (read only; the file is the oracle's workload input, never committed).
  if (!options.cardFile.empty() && !feedStoreFromFile(options.cardFile, saveStore, error)) {
    result.message = error;
    return result;
  }
  // D2009: port 1's card (`card1`) in a store of its own; with no `card1` line port 1 lends port 0's store, as the host does.
  career::RecordingSaveStore saveStorePort1;
  if (!options.card1File.empty() && !feedStoreFromFile(options.card1File, saveStorePort1, error)) {
    result.message = error;
    return result;
  }
  MenuContext context{frame, services, tables, recorder, record, &saveStore};
  context.storePort1 = !options.card1File.empty() || options.card1Empty ? &saveStorePort1 : &saveStore;
  // The live pad configuration (the block `0x1DBFAF0`, the game's pad set-up) as the tick before left it: the menus' first tick copies it into the record.
  core::LivePadSetups livePads{};
  const int livePadBlock = trace.blockIndex(0x1DBFAF0);
  if (livePadBlock >= 0) context.livePadConfig = &livePads;
  const int steerBlock = trace.blockIndex(0x334D40);   // K8 U4d: the steering bytes the controller pages' bar draws (traces from k8-u4d on)

  const int handlerWord = trace.wordIndex(kFlowHandlerWord);
  std::uint32_t raceAroundSeed = 0;   // `race-around on`: the generator's word the tick was seeded with
  const bool optionCallsLogged = std::any_of(trace.functions().begin(), trace.functions().end(), [](const TraceFunction& f) { return f.address == static_cast<std::uint32_t>(SoundFn::OptionLevel); });
  const TraceWordFn traceWordFn = traceWord;
  for (std::size_t t = 0; t < ticks.size(); ++t) {
    const TraceTick& tick = ticks[t];
    const ExpectedTick& want = expected[t];
    const std::string at = "tick " + std::to_string(tick.counter) + ": ";
    if (scoped) {
      if (!want.inScope) {   // the race alone: nothing of the screen's to compare; the state is taken again at the next run of ticks
        previousScoped = false;
        continue;
      }
      if (!previousScoped && !loadState(t == 0 ? before.entry : ticks[t - 1], !loadedOnce)) return result;
      previousScoped = true;
      loadedOnce = true;
      // `race-around on` (K8 RP): the race runs around the scope inside every tick and draws from the game's generator, so the generator is the trace's as the tick before left it.
      if (options.raceAround && generatorBlock >= 0) {
        raceAroundSeed = le32((t == 0 ? before.entry : ticks[t - 1]).blocks[static_cast<std::size_t>(generatorBlock)], 4);
        state.outside[kit::ext::runner::kGameRngWord] = raceAroundSeed;
      }
    }
    TickCheck k{result, at, tick, want, trace, exe, options, frame, services, metrics, state, ticks, expected, t, record, scoped, poolMirror, poolRow, mirror, menuBlock, generatorBlock, raceAroundSeed, livePads, livePadBlock, recordBlock, optionCallsLogged, error, before, handlerWord, padBlock, steerBlock, textBank, bankPointerBlock, bankBlock, recorder, traceWordFn};
    seedTick(k);
    const MenuPads pads = padsOf(tick.blocks[static_cast<std::size_t>(padBlock)], steerBlock >= 0 ? &tick.blocks[static_cast<std::size_t>(steerBlock)] : nullptr);
    const std::uint32_t frameScreenKey = state.block[word::kGroup] << 16 | state.block[word::kScreen];
    MenuResult stepped;
    if (scoped) {   // a race-side screen: no dispatcher, no prelude, no draw-state brackets
      context.frame.clear();
      context.calls.reset();
      MenuKit kit(state, pads, context);
      stepped = screenRegistry()[screenRow].step(kit, screenRow);
    } else {
      stepped = stepMenu(state, pads, context);
    }
    ++result.ticks;
    if (options.onFrame) options.onFrame(tick.counter, frame, frameScreenKey);
    if (stepped.kind == MenuResultKind::Unported) {
      result.message = at + "the machine reached something not ported: group " + std::to_string(stepped.code) + ", screen " + std::to_string(stepped.payload[0]) + ", prelude " + std::to_string(stepped.payload[1]);
      return result;
    }
    k.stepped = stepped;
    if (!compareCalls(k)) return result;
    if (!compareSounds(k)) return result;
    if (!compareHelperCalls(k)) return result;
    if (!compareCardCalls(k)) return result;
    if (!compareLoaderPolls(k)) return result;
    if (!compareMenuBlock(k)) return result;
    if (!compareScreenWords(k)) return result;
    if (!compareLivePads(k)) return result;
    if (!compareLettersPose(k)) return result;
    if (!compareGenerator(k)) return result;
    if (!compareKitState(k)) return result;
    if (!compareRecord(k)) return result;
  }
  finishRow(result, options, exe, metrics, saveStore);
  return result;
}

}  // namespace kamata::menutest
