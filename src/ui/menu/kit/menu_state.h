#pragma once
// Everything the menu machine remembers between ticks, as one plain value: the game's menu block as a raw mirror (names are indices, a screen may add its own), the words the game keeps outside the block,
// the kit's own persistent state, and one private pool of words per screen. No hidden state anywhere else in `ui/menu` (a source check rejects mutable statics), so a tick is a function of this value, the pads and
// the services' answers, and the harness can start it from the oracle's words and compare it whole.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "view/menu_colour_table.h"

namespace kamata::ui::menu {

inline constexpr std::uint32_t kMenuBlockAddress = 0x1E30800;   // the game's menu block
inline constexpr std::size_t kBlockWords = 64;                  // 0x1E30800 to 0x1E308FF
inline constexpr std::size_t kOutsideWords = 74;        // words kept outside the block that screens use, by index (added to)
inline constexpr std::size_t kMaxScreens = 80;                  // registry rows
inline constexpr std::size_t kScreenPoolWords = 256;   // D2009: the VS machine keeps vs::kPoolWords words in the VS entry's pool (kit/ext/vs_machine.h asserts they fit)
inline constexpr std::size_t kColourEntries = view::menu_colour::kEntries;
inline constexpr std::size_t kColourSlots = 11;   // 0x1D6AC00 to 0x1D6AC2C: the select car's floor saves the road's four entries in slots 0 to 3 and the curb's seven in 4 to 10

// A word of the block by its address in the game: the index into `MenuState::block`.
constexpr std::size_t blockIndex(std::uint32_t address) { return (address - kMenuBlockAddress) / 4; }

// The block's words the dispatcher and the shared helpers use (docs/behaviour/menus.md 2). A screen reads others by `blockIndex(address)`.
namespace word {
inline constexpr std::size_t kGroup = blockIndex(0x1E30800);
inline constexpr std::size_t kState = blockIndex(0x1E30804);
inline constexpr std::size_t kFlag = blockIndex(0x1E30808);
inline constexpr std::size_t kPrelude = blockIndex(0x1E3080C);
inline constexpr std::size_t kScreen = blockIndex(0x1E30810);
inline constexpr std::size_t kFrame = blockIndex(0x1E30814);
inline constexpr std::size_t kTimer18 = blockIndex(0x1E30818);
inline constexpr std::size_t kCounter = blockIndex(0x1E3081C);
inline constexpr std::size_t kTimer20 = blockIndex(0x1E30820);
inline constexpr std::size_t kTimer24 = blockIndex(0x1E30824);
inline constexpr std::size_t kSubMode = blockIndex(0x1E30828);
inline constexpr std::size_t kSelH = blockIndex(0x1E3082C);
inline constexpr std::size_t kSelV = blockIndex(0x1E30830);
inline constexpr std::size_t kSelHPrev = blockIndex(0x1E30834);
inline constexpr std::size_t kSelVPrev = blockIndex(0x1E30838);
inline constexpr std::size_t kTextId = blockIndex(0x1E3083C);
inline constexpr std::size_t kWord48 = blockIndex(0x1E30848);
inline constexpr std::size_t kWord4C = blockIndex(0x1E3084C);
inline constexpr std::size_t kReturnFlag = blockIndex(0x1E30868);
inline constexpr std::size_t kLeaveTo = blockIndex(0x1E30870);   // where a runner goes after a race's results (1 the main menu, 0 and 2 the group 3 screens; the runners and results read it by address too)
// The block's state at a race's start (`0x250440` and the runners' race states write it, sub mode 0): the mode's results begin there.
inline constexpr std::uint32_t kRaceStartState = 0xB;
}  // namespace word

// The block's words that hold the game's loader addresses (a heap pointer plus an offset read from a loaded file: `0x27DA68` stores the course data's, the car models', the engine pages'): host values of the loader,
// not menu state. The kit does not model the address: a screen stores `kLoaderHandle` (nonzero) where the game stores a loader address, and the walk compares a word holding the handle as "set" against the trace (any other value exactly) (the
// one table of them is `kWords`; `0x1E308C8` and on are outside the compared 50 words but belong here). A screen that needs the real address asks the loader service for it.
namespace pointer_word {
inline constexpr std::uint32_t kLoaderHandle = 1;
inline constexpr std::size_t kWords[] = {blockIndex(0x1E30880), blockIndex(0x1E30888), blockIndex(0x1E308AC), blockIndex(0x1E308B0), blockIndex(0x1E308C8)};
constexpr bool isPointerWord(std::size_t index) {
  for (const std::size_t w : kWords)
    if (w == index) return true;
  return false;
}
}  // namespace pointer_word

// The words the game keeps outside the menu block that the shared helpers use, by index into `MenuState::outside`. Indices 0 to 7 are the named words (1 to 5 are taken below, 6 and 7 are free for a screen to add its own), 8 to 31 the record's prefix.
namespace outside_word {
inline constexpr std::size_t kFlowHandler = 0;      // 0x334E04: the flow's handler word, an input of the menus (0x50001 while a menu is the handler); the host writes it before each tick
// K8: the handler words the ending's screens and the host's ending read and write (the menus', the attract list's set-up and staff roll).
inline constexpr std::uint32_t kHandlerMenus = 0x50001, kHandlerEndingSetup = 0x60003, kHandlerStaffRoll = 0x60004;
// The words screens added (one index each, so that no two screens share one): the game's own generator `0x211AA0` (its state `0x334A84`, and the hardware counter it reseeds from `0x334A80`: the runner), and the status
// report's inputs (the turntable's frame count at gp - 0x5824 = `0x334E4C`, the layout blocks `0x1E30710` and `0x1E306E8`). The host or the test module writes the inputs before each tick.
inline constexpr std::size_t kGameRng = 1, kGameRngSeed = 2, kTurntableFrames = 3, kLayoutIntro = 4, kLayoutPage = 5;
// K8 K5: the car select's layout pointer (`*0x1E3070C`, passed to `0x250848` at tick 1951 by `0x26983C`) and the runner's (`*0x1E306EC`, `0x2825EC` and `0x282594`): the loader's addresses of the two layout blocks, inputs the host
// or the test module writes before each tick (the walk's trace blocks `1E3070C:4` and `1E306EC:4`).
inline constexpr std::size_t kLayoutCarSelect = 6, kLayoutRunner = 7;
inline constexpr std::size_t kRecordPrefix = 8;    // 0x1E2D100 to 0x1E2D15F: the 24 words of the save block below the first slot (24 words, to the end of `outside`); the record's own slot is `career::Record`
inline constexpr std::size_t kRecordPrefixWords = 24;
// K8 G1: the prefix's word at 0x1E2D14C: its low halfword is the car class the garage lists (the class page `0x280CC8` writes it).
inline constexpr std::size_t kRecordClass = kRecordPrefix + 0x13;
// The Grand Prix's own halfwords of the prefix (the runner and the results read them by address, `runner::prefixHalf`): the class `0x1E2D14A` (the high half of word 0x12), the round `0x1E2D14E` (the high half of
// `kRecordClass`'s word: `kGpRoundWord` is that word, whose low half is the garage's class) and the four rounds' places `0x1E2D150` on (the halves of two words).
inline constexpr std::size_t kGpClassWord = kRecordPrefix + 0x12, kGpRoundWord = kRecordClass, kGpPlacesWord = kRecordPrefix + 0x14;
// K8 K6: the entry seeds of a screen that is entered in the middle (a row of a walk that starts inside the screen): the game's own words the screen keeps in its pool, as they stand at the tick before. The test module
// writes them at the first tick of a row only (`kSeedValid` 1), and a screen's entry branch reads them in place of the defaults; the host never sets them (a screen entered by its `enter` function sets its own).
// The car select: the camera's z (0x1DE0E28) and yaw (0x1DE0E14), its eased place (gp - 0x5AA0 = 0x334BD0), the list's selection (0x333F34), the colour choice (0x333F3C), the two pulse words (gp - 0x68D8, - 0x68D4 =
// 0x333D98, 0x333D9C) and the gearbox flash (gp - 0x6780 = 0x333EF0), all of them blocks of the traces since `k8-w1-v7`.
// K8 U2a and U2b: race words the race-side screens (the pause and the results) read, lent by the host each tick: the race mode (`0x1DBFCE0`), the pad port that drives the pause (`0x1DC015C`), the touch halfwords
// (`0x1DC0B80`) and the 3D letters' model handle (`0x1E30B08`). 41 is load_game's; 46 and 47 are free.
inline constexpr std::size_t kRaceMode = 42, kRacePort = 43, kRaceTouch = 44, kRaceLetters = 45;
// K8 U4: the options menu's layout pointer (`*0x1E30708`, passed to `0x250848` when the menu opens): the loader's address of the options' layout block, an input like the other layout pointers (block `1E30708:4`
// of the W2 traces).
inline constexpr std::size_t kLayoutOptions = 46;
// K8 G1: the garage's layout pointer (`*0x1E30714`, passed to `0x250848` when the garage opens), an input like the other layout pointers (block `1E30714:4` of the W15 traces).
inline constexpr std::size_t kLayoutGarage = 47;
// D2009: the VS menu's layout pointer (`*0x1E30704`, passed to `0x250848` by the VS set-up and the player step `0x2B3838`), an input like the other layout pointers (block `1E30704:4` of the VS traces).
inline constexpr std::size_t kLayoutVs = 73;
// K8 U5: the records screen's layout pointer (`*0x1E30720`, passed to `0x250848` at the screen's first fade step), an input like the other layout pointers (block `1E30720:4` of the W17 traces).
inline constexpr std::size_t kLayoutRecords = 48;
// K8 U5: the factory's layout pointer (`*0x1E30718`, passed to `0x250848` at the screen's first fade step and by its sub-screens), an input like the other layout pointers (block `1E30718:4` of the W5 traces).
inline constexpr std::size_t kLayoutFactory = 49;
// K8 U6: the mode runners' layout pointers, one word each (passed to `0x250848` by the runner and its pages): Duel `*0x1E306F0`, Time Attack `*0x1E306F4`, Free Run `*0x1E306F8`, 99 Trial `*0x1E306FC`, Eat It `*0x1E30700`
// (the Grand Prix runner's is `kLayoutRunner`, `0x1E306EC`). Found by the first walk of the Duel runner: the oracle's `0x250848` argument is the Duel's word, not the Grand Prix's. Blocks `1E306F0:4` ... of the U6 traces.
inline constexpr std::size_t kLayoutDuel = 50, kLayoutTimeAttack = 51, kLayoutFreeRun = 52, kLayoutTrial99 = 53, kLayoutEatIt = 54;
// K8 U6: the Time Attack results' password, which the game keeps in globals for the length of the screen: the coder's answer (`0x334030`: 0 made, 1 refused) and the twelve characters with their terminator
// (`0x1D6AC60`, three words, little-endian). Set by the screen when its list's fade ends.
inline constexpr std::size_t kResultsPasswordResult = 55, kResultsPassword = 56;
// K8 U6: the random course order and variants `0x265A20` writes into the game's tables (`0x3053C8`, the sixth row of the courses by round, and `0x305438`, the sixth row of the variants): a flag (1 once written) and
// four words each. The Grand Prix of a career that has beaten a class reads its rounds from that row, so `runner::tableWord` answers these addresses from here once the flag is set.
inline constexpr std::size_t kGpShuffled = 59, kGpOrder = 60, kGpVariant = 64;
// K8 U6: two step words of the game the results keep across ticks: the Grand Prix standings' load step (gp - 0x66C0, state 0xE of `0x26C030`) and the results' voice bank load step (`0x3343BC`, `0x29A0E0`:
// kit/ext/results_bank.h). Each machine sets its word back to 0 when it ends.
inline constexpr std::size_t kGpStandingsLoad = 68, kResultsBankStep = 69;
// K8 results scenes: the scene loads' step words of three results handlers (docs/status/k8/results-scenes.md): the Duel's winner scene (gp - 0x66A8 = `0x333FC8`, `0x26D890` state 0xB), the Eat It scene
// (`0x334080`, `0x2730A8` state 0xC) and the 99 Trial scene (gp - 0x6618 = `0x334058`, `0x271BE8` state 0xC). Each machine sets its word back to 0 when it ends.
inline constexpr std::size_t kDuelSceneLoad = 70, kEatItSceneLoad = 71, kTrialSceneLoad = 72;
// K8 U3a: index 41 named (D1433): the card UI's layout block (`*0x1E3071C`), the input of the load screen and the save step (`load_game::kOutsideLayout` is the same index).
inline constexpr std::size_t kLayoutCard = 41;
inline constexpr std::size_t kSeedValid = 32;
inline constexpr std::size_t kSeedCarCameraZ = 33, kSeedCarCameraYaw = 34, kSeedCarSmooth = 35, kSeedCarListSel = 36, kSeedCarColourSel = 37, kSeedCarPulse = 38, kSeedCarPulseFalling = 39, kSeedCarGearPulse = 40;
}  // namespace outside_word

// The button-hint strip (`0x2C09B8`, docs/status/k8/k3.md): the game's strip record (11 words at `*0x3349B0`, RAM 0x1DAC310) and entry 0 of its animation table (6 words at RAM 0x1DABEC0). The fields keep the
// game's order and meaning, so the harness compares them word for word with the trace's two blocks.
struct HintStrip {
  std::uint32_t shown = 0;            // +0x00: the set on screen (changes to `lastWanted` when the animation reaches 0)
  std::uint32_t lastWanted = 0;       // +0x04: the wanted set the animation was started for
  std::uint32_t wanted = 0;           // +0x08: the set the screen asked for (`0x2C09A8`)
  std::uint32_t port = 0;             // +0x0C: the pad port whose controller type picks the glyphs
  std::uint32_t wantedPort = 0;       // +0x10: the port asked for (`0x2C0998`); `port` follows it when the animation reaches 0
  std::uint32_t controllerFlag = 0;   // +0x14: 1 when `port`'s controller type is 3
  std::uint32_t tint = 0;             // +0x18: the glyphs' and labels' tint (alpha in the high nibble, 0x181818 below)
  std::uint32_t lineColour = 0;       // +0x1C: the separator lines' colour (the alpha alone)
  std::uint32_t row = 0;              // +0x20: 0 while the flow's handler word is 0x50001, else 1: the row of the sprite table
  std::uint32_t rowAddress = 0;       // +0x24: the game's address of that row (`0x316B00 + 0x24 * row`)
  std::uint32_t font = 0;             // +0x28: the labels' font (3, or 0xF in row 1)
  // Animation entry 0 of the table at 0x1DABEC0 (words 0 to 5; the other entries belong to other screens' animations and are not modelled).
  std::uint32_t animFlags = 1;                                   // bit 0 set up, bit 1 running, bit 2 finished, bit 3 reverses at the end
  std::int32_t animPosition = 0;                                 // the position (the strip's fade is |position|, 8 to 0 to 8)
  std::int32_t animStart = -8;                                   // the start position the next run begins at
  std::int32_t animStep = 1;
  std::int32_t animMin = -8;
  std::int32_t animMax = 8;
};

// The information box's typed line (`0x250F28`, docs/status/k8/k5.md): the glyph buffer the text is expanded into (`0x1E30988`, 160 halfwords) and the state words after it (`0x1E30AC8` to `0x1E30AE4`), in the game's
// order and size so that the harness compares them word for word with the trace's block `0x1E30960`; `mirror` is the halfword at `0x333D40` (gp - 0x6930).
inline constexpr std::uint32_t kInfoBufferAddress = 0x1E30988;
inline constexpr std::size_t kInfoBufferLength = 160;
struct InfoLine {
  std::array<std::uint16_t, kInfoBufferLength> glyphs{};   // 0x1E30988: the codes the text expands to (a glyph is code - 0x40; 1 new line, 2 to 0xB the typing speed, 0x25 the end of the page)
  std::uint32_t cursor = 0;        // 0x1E30AC8: the address of the code the typing has reached
  std::uint16_t typed = 0;         // 0x1E30ACC: the typing counter (a glyph per 16)
  std::uint16_t entry = 0;         // 0x1E30ACE: the text id the line started with
  std::uint16_t state = 0;         // 0x1E30AD0: 0 start, 1 typing
  std::uint16_t speed = 0;         // 0x1E30AD2: the counter's step a tick
  std::uint16_t lineOffset = 0;    // 0x1E30AD4: the page the text starts at
  std::uint16_t pageEnd = 0;       // 0x1E30AD6: 1 when the expanded text ends a page
  std::uint16_t lastId = 0;        // 0x1E30AD8: the text id of the last tick
  std::uint16_t x = 0;             // 0x1E30ADA: the pen
  std::uint16_t y = 0;             // 0x1E30ADC
  std::uint16_t reserved = 0;      // 0x1E30ADE
  std::uint32_t colour = 0;        // 0x1E30AE0
  std::uint16_t mirror = 0;        // 0x333D40
};

// What the kit's primitives change in place and the next tick reads.
struct KitState {
  std::array<std::uint32_t, kColourEntries> colours{};   // the colour table: byte 0 is the low byte of the word `colour` returns
  std::array<std::uint32_t, kColourSlots> slots{};       // the save slots of `colourSave` and `colourRestore`
  // K8 playtest 3.1: the words after the table that the game reaches by id (0x100 to 0x13F: the gearbox letters' 0x130 and 0x13B), heap memory in the game; 0 (transparent) until a restore writes them.
  std::array<std::uint32_t, view::menu_colour::kPastTable> pastTable{};
  std::int32_t fadeIn = 0x80;                            // the entering fade's counter (the game's global gp - 0x68E0)
  std::int32_t fadeOut = 0;                              // the leaving fade's counter (gp - 0x68E4)
  HintStrip strip{};                                     // the button-hint strip, as the game's menu reset (`0x2C0938`) leaves it
  std::uint32_t layoutBlock = 0;                         // the screen's current layout block
  InfoLine info{};                                       // the information box's typed line
  // K8 U6: the course card's eased near cut and fade (`0x334BDC`, `0x334BE0`, in quarters; `view::courseCardEase`). Only the card's view `0x27E0B8` writes them: 0 at boot, then they carry over from one card
  // visit to the next (no card entry resets them).
  std::int32_t courseCardCut = 0;
  std::int32_t courseCardFade = 0;
};

// K8 U2b (additive): the race's words the race-side screens read (the pause's retire page, the results). Inputs, like `outside`: the host lends them each tick, the test module takes them from the trace's blocks
// at the tick's end. The lap list's pointers are followed by the lender: `lapRecordCount` is the word at +0x204 of the block the pointer `0x1DBFD18` names, `lapTimes` the block of `0x1DC09EC`.
struct RaceFacts {
  std::uint32_t lapCount = 0;          // 0x1DBFD0C: the laps of the race
  std::uint32_t lapRecordCount = 0;    // *(0x1DBFD18) + 0x204: the laps with a time, plus one
  std::uint32_t altRecordCount = 0;    // *(0x1DC0A28) + 0x204 (mode 4's lap count)
  std::uint32_t direction = 0;         // 0x1DBFCF0
  std::uint32_t course = 0;            // 0x1DBFCF8
  std::uint32_t raceTime = 0;          // 0x1DC098C: the race's result word (the history's time)
  std::uint32_t modeSub = 0;           // 0x1DC09FC: laps plus one (the results compare the lap word against it)
  std::uint32_t position = 0;          // 0x1DBFD14: the player's place, 0 first (the results' unfinished race)
  std::uint32_t finishPosition = 0;    // 0x1DC09F4: the player's place when the race was finished
  std::array<std::uint32_t, 64> lapTimes{};   // *(0x1DC09EC): the lap times in milliseconds
  // K8 U6 (additive, 0 until the host lends them): the free run's figure (`*(*0x1DBFD18 + 0x1FC)`, which its results show scaled and push to the history) and the pause word 0x1DC0150 (the results fill the screen
  // while it is 1).
  std::uint32_t playerFigure = 0;
  std::uint32_t padsHeld = 0;
  std::uint32_t distance = 0;   // 0x1DC0A0C: the 99 trial's distance run (its results show the average speed from it)
  std::uint32_t opponent = 0;   // 0x1DBFCEC: the duel's opponent (0 to 4)
  std::uint32_t modeSub2 = 0;   // 0x1DC0A00: the second player's laps plus one (two players: the words are indexed by the player, `modeSub` is the first's)
  std::uint32_t player = 0;     // 0x1DC0B6C: the player the two-player results speak of (0 or 1)
  // K8 U6 (Time Attack results): the race's best-lap sections (0x1DC0998: seeded from the record's table of the course, replaced when a lap is at or under the best lap; the decision copies them into that table) and the three words the sector page shows beside the record's (0x1DC04B4).
  std::array<std::uint32_t, 3> sectorsRun{};
  std::array<std::uint32_t, 3> sectorsShown{};
  // K8 RP (additive, the replay's overlay `0x25F870`): the first player's car's place (`*(0x1DC0A28) + 0xC64`, 0 first), the lap word of the second player's car (`*(0x1DC0A2C) + 0x204`, the pair of `altRecordCount`:
  // the two-player race shows the lap of the player `player` names) and the replay camera's view (`0x1D691C0`, 0 to 3: Normal, Race Analysis, Driver's View, Car View).
  std::uint32_t playerRank = 0;
  std::uint32_t secondRecordCount = 0;
  std::uint32_t replayView = 0;
};

struct MenuState {
  std::array<std::uint32_t, kBlockWords> block{};
  std::array<std::uint32_t, kOutsideWords> outside{};
  KitState kit{};
  std::array<std::array<std::uint32_t, kScreenPoolWords>, kMaxScreens> screen{};
  RaceFacts race{};
};

// A screen's private pool, as the screen's own plain struct. The struct has no padding (so no byte of the hash is unspecified), fits the pool, and is read and written by copy.
template <class T>
constexpr bool fitsPool = std::is_trivially_copyable_v<T> && std::has_unique_object_representations_v<T> && sizeof(T) <= kScreenPoolWords * sizeof(std::uint32_t);

template <class T>
T readPool(const MenuState& state, std::size_t row) {
  static_assert(fitsPool<T>, "a screen's local state must be trivially copyable, padding free and fit the pool");
  T value;
  std::memcpy(&value, state.screen[row].data(), sizeof value);
  return value;
}

template <class T>
void writePool(MenuState& state, std::size_t row, const T& value) {
  static_assert(fitsPool<T>, "a screen's local state must be trivially copyable, padding free and fit the pool");
  std::memcpy(state.screen[row].data(), &value, sizeof value);
}

// The value-by-value hash of the whole state.
std::uint64_t hashMenuState(const MenuState& state);

}  // namespace kamata::ui::menu
