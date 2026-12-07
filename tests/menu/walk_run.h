#pragma once
// `menu_walk`: run a screen's machine free from its entry under a walk's pad words and compare, tick by tick, what it makes with what the oracle's trace holds (docs/K8_PLAN.md 3.4): the primitive calls (primitive,
// site, the arguments that mean something), the sound calls, the library's draws and the menu block's words. The first difference is reported with the tick, the index, the site and both values.
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>

#include "menu/exe_image.h"
#include "menu/trace_reader.h"
#include "menu/walk_table.h"
#include "view/menu_calls.h"
#include "view/menu_scene_kinds.h"

namespace kamata::menutest {

struct RowResult {
  bool passed = false;
  bool lapTimeApplied = false;        // the `LapTime` control changed a lap time on some tick (K8 R8)
  std::string message;                // on a failure: the first difference; on a pass: nothing
  std::uint64_t ticks = 0;
  std::uint64_t callsCompared = 0;    // the primitive calls that were compared one to one
  std::uint64_t soundsCompared = 0;
  std::uint64_t drawsCompared = 0;
  std::uint64_t wordsCompared = 0;
  std::uint64_t cardCallsCompared = 0;   // the card wrappers' calls compared one to one (rows with a `card` line)
  std::uint64_t helperCallsCompared = 0;   // the race-side helpers' calls compared one to one (rows with a `helpers` line)
  std::uint64_t cardFileBytesCompared = 0;   // the saved data file's bytes compared with the oracle's card (rows with a `card-written` line)
  std::uint64_t statusPollsUnlogged = 0;   // the kit's status polls left out of the poll compare because the row declares them (`unlogged-poll`) and the trace does not log their function
};

// A negative control: one change at the row's entry that the comparison must notice.
// `LapTime` (K8 R8): the first lap's time one millisecond longer, on the ticks whose race has a lap run (the results' lap rows); a row whose race has none never applies it (`RowResult::lapTimeApplied`).
// SceneTimer (K8 results scenes): the results' award scene counter (`0x1E30818`, the block's `kTimer18`) raised by one at the entry: the control of a row that starts inside a scene (`--scene-control`).
enum class Perturbation { None, FadeTimer, Selection, Record, HintStrip, ScreenWord, RaceWord, LapTime, SceneTimer };

struct RunOptions {
  std::uint32_t from = 0;
  std::uint32_t to = 0;
  Perturbation perturbation = Perturbation::None;
  bool record = false;   // `record on` in the rows file: the record starts from the trace's block 0x1E2D100 and is compared byte by byte every tick (the Record perturbation needs it)
  std::vector<std::uint32_t> pollSites;   // `polls` in the rows file: the library sites whose file polls the screen makes itself (walk_table.h)
  // `card` in the rows file, resolved under KAMATA_MENU_CARDS: the card's data file. When set, the store the context lends holds its slots (decoded by `career::decode`) and the kit's card calls are compared
  // with the trace's wrapper records.
  std::string cardFile;
  // K8 U3a: `card empty` in the rows file: a card with nothing of the game's on it (the store lends no slot) and the card calls compared all the same; and `card-written <file>` (under KAMATA_MENU_TRACES: the
  // oracle's card at the walk's end): when the row passes, the store's slots encoded through the career codec must equal that data file byte for byte.
  bool cardEmpty = false;
  // D2009: `card1 <file>|empty`: port 1's card in a store of its own (`MenuContext::storePort1`); with neither, port 1 lends port 0's store.
  std::string card1File;
  bool card1Empty = false;
  std::string cardWritten;
  // `scope` and `helpers` in the rows file (walk_table.h), and the row's screen: a race-side row is stepped by name.
  std::string screen;
  WalkRow::Scope scope;
  std::vector<std::uint32_t> helpers;
  bool raceAround = false;   // `race-around on` in the rows file (walk_table.h)
  std::vector<WalkRow::UnloggedPoll> unloggedPolls;   // `unlogged-poll` in the rows file (walk_table.h)
  std::vector<std::uint32_t> librarySounds;           // `library-sound` in the rows file (walk_table.h)
  WalkRow::RaceLoad raceLoad;                         // `race-load` in the rows file (walk_table.h)
  // The main menu's silhouette: each motion's frame count (the host reads them from the figure pack, `MenuFigure::frames`). The walks leave them zero (the trace holds no figure); the V5 frame tool gives the host's.
  std::optional<std::array<std::uint32_t, view::silhouette_word::kMotions>> silhouetteFrames;
  // K8 menus V5: called once per tick, right after the machine stepped, with the tick's counter, the frame the port made and the (group << 16 | screen) the tick's frame is of (the screen the tick started in).
  // The frame lives until the next tick. Null: nothing. The row's comparison goes on as ever; the sink only reads (the V5 frame tool draws the port's frame from it).
  std::function<void(std::uint32_t counter, const view::MenuCallFrame& frame, std::uint32_t screenKey)> onFrame;
  WalkRow::MenusReload menusReload;   // `menus-reload` in the rows file: the menus' reload after the ending and the ticks the oracle's loader changes its words on (walk_table.h)
};

// The options a walk's row stands for (its ticks, record, polls, scope, helpers, card files under KAMATA_MENU_CARDS and KAMATA_MENU_TRACES). False, with `skipWhy`, for a row whose card file is not there (a skip, never a pass).
// `main.cpp` and the V5 frame tool share it, so a row means the same to both.
bool optionsOfRow(const WalkRow& row, RunOptions& options, std::string& skipWhy);

RowResult runRow(const MenuTrace& trace, const ExeImage& exe, const WalkFile& walk, const RunOptions& options);

// The screens whose pool holds the game's own words by address (the screen header's `kPoolAddresses`): the test module seeds those words from the trace at a row's entry (or a scoped run's) and compares them every
// tick; the negative control "screen word" changes the pool word `controlWord`. A row's label names the screen: the screen's name, or the name followed by `_` and a part (K8 U4: `options_menu_exit`). Empty for
// the other screens.
struct MirroredPool {
  std::string screen;
  std::span<const std::uint32_t> addresses;
  std::size_t controlWord = 0;
  bool controlErasedAtEntry = false;   // the row starts at the screen's entry, which writes the word before reading it: the "screen word" control does not apply (it is not run)
  std::span<const std::uint32_t> loaderWords;   // mirrored words that hold a loader address (the heap mark 0x335004 the car page copies): compared as set or not set when the kit holds `kLoaderHandle`
};
MirroredPool mirroredPool(const std::string& rowLabel);

}  // namespace kamata::menutest
