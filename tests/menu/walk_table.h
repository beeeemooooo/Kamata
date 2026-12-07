#pragma once
// A walk's table (tests/menu/walks/<walk>.txt): which oracle trace the walk is, what the comparison knows about that trace, and one row per screen: its first and last tick. One text file per walk; the rows are the
// screens' proofs and ctest registers one test per row (tests/menu/CMakeLists.txt).
//
//   # a comment
//   trace k8-w1-a/menu.kmtr                    the trace's file, under the folder KAMATA_MENU_TRACES names
//   oracle-extra colour 0x275B34 1             the oracle's own extra calls: of the function (by the trace's name) at that site, each tick keeps only the first n
//   row main_menu 1014 1112                    screen label, first tick, last tick
//   record on                                  (or `record off`) from here on, the rows that follow compare the career record: it starts from the trace's block 0x1E2D100 at the row's entry tick
//                                              (the 24 words below the slot go to `MenuState::outside`, the slot to `career::Record`) and is compared byte by byte with the trace every tick
// A screen has one row per walk (ctest names a row menu_walk_<walk>_<screen>; two rows of one screen in one walk would collide and CMake stops).
// A screen's own rows go in `<walk>.d/<screen>.txt` (rows only): one file per screen, so two screen writers never edit neighbouring lines.
#include <cstdint>
#include <string>
#include <vector>

namespace kamata::menutest {

struct WalkRow {
  std::string screen;
  std::uint32_t from = 0;
  std::uint32_t to = 0;
  bool record = false;   // a `record on` line before the row: the career record is started from the trace's block and compared byte by byte each tick
  // A `polls 2222F4 ...` line before the row (K8 K5): the library sites whose file polls the row's screen makes itself through `MenuKit::loader` (a screen that stands for a library routine, as the car select's
  // model loads stand for `0x22C730`). A poll of the loader's file function (`0x2937C0`) made from any other site below `0x230000` is the library's own and is not compared; one made from a listed site must
  // be made by the kit, and the kit must make no other. `polls off` clears the list.
  std::vector<std::uint32_t> pollSites;
  // A `card <file>` line before the row (K8 K6B): the card's data file, a path under the folder KAMATA_MENU_CARDS names (the oracle's card folder of the walk, read only: for W7
  // `mc-w7/mc0/BASLUS-20002RRV/BASLUS-20002RRV`). The harness decodes it through `career::decode` and puts its slots in the store the row's context lends, and compares the kit's card calls (`kit::ext::card`) with
  // the trace's wrapper records (function, site, the value returned and the card record's type, result and count) every tick. A row with no `card` line does neither (the older rows' traces hold card calls
  // that no screen makes through the kit). `card off` clears it. The file is never written to the repository. K8 U3a: `card empty` is a card with nothing of the game's on it (no file, no folder variable needed: the
  // store lends no slot) whose card calls are compared all the same.
  std::string card;
  // A `card1 <file>|empty` line before the row (D2009): the card in port 1 (the VS players' load on slot 2 reads it), resolved and decoded as `card` into a second store (`MenuContext::storePort1`). With no `card1`
  // line, port 1 lends port 0's store. `card1 off` clears it.
  std::string card1;
  // A `card-written <file>` line before the row (K8 U3a): the oracle's card data file at the walk's end, a path under KAMATA_MENU_TRACES (for W13 `k8-w13-a/card/mc0/BASLUS-20002RRV/BASLUS-20002RRV`). When the row
  // passes, the store's slots encoded through `career::encode` must equal it byte for byte (what the save screens wrote is the game's file). A missing file skips the row. `card-written off` clears it.
  std::string cardWritten;
  // A `scope 25CCC0 21FCE8 25F7DC 25F820` line before the row (K8 U2a): a race-side screen, which runs inside the race's tick. The first address is the screen's function, logged as a call of kind W at its entry; the
  // screen's work ends at the call of the second (the packet kick `0x21FCE8`, logged W) from the third (the epilog's site); the addresses after are the sites of calls the epilog still makes (the result helper
  // `0x2C2FF8`). A generated function with a jump table returns from its first segment only (docs/formats/MENU_TRACE.md), so its own return cannot be logged; the epilog's kick stands for it. The race's calls of
  // the same tick lie outside and are not the screen's. The row compares only what the scope holds, steps the registry entry of the row's screen directly (no dispatcher, no prelude), steps only the ticks that hold
  // the scope, takes the whole state (block, kit, record, the screen's words) from the trace again at the start of each run of such ticks (the race ran in between), and checks that the screen ends (a typed `Exit`)
  // exactly on the tick after which the trace holds no scope. `scope off` clears it.
  struct Scope {
    std::uint32_t entry = 0, endFunction = 0, endSite = 0;
    std::vector<std::uint32_t> tailSites;
  } scope;
  // A `helpers 25B868 ...` line before the row (K8 U2a): functions the trace logs as kind W or V that the screen draws through `kit::ext::race::helper` (a helper writes its GS packet inline, so only its arguments
  // show): the kit's helper calls must equal the trace's records of these addresses (function, site, integer and float arguments) in order. `helpers off` clears the list. K8 U4: a dispatcher screen's row may have
  // one too (the options' sound page: its bars and the sound driver's option calls).
  std::vector<std::uint32_t> helpers;
  // A `race-around on` line before the row (K8 RP; `off` clears it): a race-side screen inside a race that runs in the same tick around the scope (the replay's overlay, called by the replay handler between
  // the race's tick and its drawing). The race draws from the game's generator there, so the generator is taken from the trace at the start of every tick, and at its end it must still be that seed (the screen
  // draws nothing from it; a screen that did would fail the row).
  bool raceAround = false;
  // A `menus-reload <models> <line> <card>` line before the row (K8 ending; `off` clears it): the row covers the menus' reload after the staff roll (entry 900 overwrote the menus' heap, so the Grand Prix runner's
  // leave polls the menus' loader `0x24C838` from `0x282924` many times, `HostMenuServices::reloadMenus`). The kit applies the loader's effect on the done poll (`MenuKit::loaderResets`); the oracle's loader works
  // on the words inside the busy ones, and the three ticks say from when (k8-end-c: it stores the round models' table `0x1E30880` on 20421, resets the information line on 20488, and its own card query writes
  // the card status `0x1E30830` on 20501). Only such a row leaves the loader's own calls out of the compare and compares `0x1E30880` as set or not set once the kit holds the loader's handle; and in a busy poll
  // (the kit's poll not yet done) from each tick on it skips that tick's word or line. Everything else, the hint strip included, is compared every tick. No line (the default): none of this.
  // The ticks must be ordered (models <= line <= card). Like every key of this file the line is sticky: it holds for all the rows that follow until a `menus-reload off`.
  struct MenusReload {
    std::uint32_t models = 0, line = 0, card = 0;
    bool on() const { return models != 0; }
  } menusReload;
  // An `unlogged-poll 0x297FE0@0x24F988 ...` line before the row (K8 ending; `off` clears it; sticky like the others): the kit's status polls (function@site) that the trace does not log (only traces made for W7
  // log the status polls) and that the oracle's game made unseen. The poll compare leaves out exactly these kit polls, in this row only, and counts them (`RowResult::statusPollsUnlogged`, shown in the row's
  // output). Every other row, and every other unlogged poll, fails on the count of polls.
  struct UnloggedPoll {
    std::uint32_t function = 0, site = 0;
  };
  std::vector<UnloggedPoll> unloggedPolls;
  // A `library-sound 29A608 29A610 299810` line before the row (D1773; `off` clears it; sticky): return addresses inside the sound library (0x296000 to 0x2A2000) whose sound calls the row's screen makes itself,
  // standing for the library routine it calls (the music player's hand-off calls `0x29A5F8` and `0x2997F8`). The trace's sound calls there are compared like the screen's own; the kit's sound calls at any other
  // library site (the calls the oracle does not log, `0x298C38`) are left out, as the trace's are. No line: every library site is left out on both sides.
  std::vector<std::uint32_t> librarySounds;
  // A `race-load 2929DC 292798 292A48 21DF9C` line before the row (D1773; `off` clears it; sticky): the screen polls the race loader `0x217678` (logged as kind V by the traces made for the music player) from the
  // first address, once a tick. That record is compared as a menus' poll and answered busy while the next tick polls the same site (its logged `v0` is not the answer); everything the trace holds after it in the
  // tick, calls and library draws, is the loader's own work (the host's load) and is left out, but for the calls that return into the screen's code (the second and third addresses: first and end) and at the
  // sites after them (the dispatcher's epilog).
  // A `race-load-writes <colours> <models> <line>` line (D1773; sticky, `off` clears it) names the first tick on which the trace shows the loader's work over the menus' memory: the colour table (the preview's
  // files overwrite it), the round models' word `0x1E30880` (the loader's heap address) and the information line (it loads the layout block `0x250848`, which resets the line). From those ticks on, on the ticks
  // that poll the loader, the row leaves that part out; before them, and everything else of the kit (its save slots, fade counters, hint strip) on every tick, is compared.
  struct RaceLoad {
    std::uint32_t site = 0, first = 0, end = 0;
    std::vector<std::uint32_t> keepSites;
    std::uint32_t coloursFrom = 0, modelsFrom = 0, lineFrom = 0;   // `race-load-writes`; 0: never
    bool on() const { return site != 0; }
  } raceLoad;
};

struct OracleExtra {
  std::string function;
  std::uint32_t site = 0;
  int keep = 0;
};

struct WalkFile {
  std::string name;
  std::string trace;
  std::vector<OracleExtra> extras;
  std::vector<WalkRow> rows;
};

// False with a message when the file is absent or a line is malformed. `rowsOnly`: a file of rows (no trace line needed).
bool loadWalk(const std::string& path, WalkFile& out, std::string& error, bool rowsOnly = false);

// A walk's whole table: `<walksDir>/<walk>.txt` (the trace line, the oracle's extras, the main menu's row) and every `<walksDir>/<walk>.d/<screen>.txt` (rows only, one file per screen, in name order).
bool loadWalkTable(const std::string& walksDir, const std::string& walk, WalkFile& out, std::string& error);

}  // namespace kamata::menutest
