#pragma once
// The memory card library under the card screens, as models over `career::SaveStore` (K8 plan decision 8; docs/status/k8/requests/k6b-card-library.md): the game's wrappers `0x2A87A8` (card info), `0x2A89A8` (the
// folder's listing), `0x2A94B8` with `0x2A8BF8` (the data file's read) and the record they work on (`0x1E40840`, one per port), each a state machine that takes one step a call. The card itself is not simulated:
// what the reference machine's card library waits for (`sceMcSync` answers inside the call on Fukami) is done at the first poll here, and the game's own counters (the four agreeing info answers, the six steps of the
// read) are kept, so the wrappers answer the screens on the same ticks as the oracle's. The values the store cannot give (the card's type and free space) are stand-ins listed on the page.
//
// Each call is made as a direct packet whose kind is the wrapper's address (`MenuKit::directPacket`; the trace logs the wrappers as a second record of kind S with their return value, which the test module
// compares with `extra[0]`); `extra[1]` to `extra[3]` carry the card record's type, result and entry count after the call, so the harness can compare the record with the trace's block.
// Free functions over `MenuKit&` in the card namespace, to be folded into the kit with the other save screens' needs.
#include <array>
#include <cstdint>

#include "career/record.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::card {

inline constexpr std::uint32_t kInfo = 0x2A87A8, kList = 0x2A89A8, kRead = 0x2A8BF8, kReadFile = 0x2A94B8, kSaveScreen = 0x2AAA60;

// Stand-ins for what a real card would answer (the reference machine's card, as the trace's block `0x1E40840` holds it): a PS2 card (the library's type 2), formatted, with 0x2000 free clusters, and a folder of
// seven entries (the two dot entries, the data file and the four icon files) once a career has been saved.
inline constexpr std::int32_t kTypePs2 = 2, kFreeClusters = 0x2000, kFolderEntries = 7;
// The data file's size (`career::kFileSize`) and the library's result codes the screens test.
inline constexpr std::int32_t kFileBytes = 0x69E0, kResultNotReady = -11, kResultChecksum = -10;

// The first 7 words of the card record (`0x1E40840`): the port and the slot it was set up for, the card's type, its free space, the last result (0 good, -2 unformatted, -11 not asked yet), the entry count of the
// listing and the size of the data file read.
struct Header {
  std::uint32_t port = 0;
  std::uint32_t slot = 0;
  std::int32_t type = 0;
  std::int32_t free = 0;
  std::int32_t result = 0;
  std::int32_t count = 0;
  std::int32_t size = 0;
};

// The info wrapper's own words (`0x334464`, `0x334CA4` and the four previous answers): it asks until four equal answers have come, two calls each (one to ask, one to take the answer).
struct InfoState {
  std::uint32_t step = 0;
  std::uint32_t agree = 0;
  std::int32_t previousResult = 0;
  std::int32_t previousType = 0;
  std::int32_t previousFree = 0;
  std::int32_t previousFormat = 0;
};

// The read's two step words (`0x334494` of `0x2A94B8` and `0x2A8BF8`'s own, six calls from the first to the answer).
struct ReadState {
  std::uint32_t outer = 0;
  std::uint32_t inner = 0;
};

// What the screens read of a slot of the data file once it is in the buffer (`0x1E40E40`, three slots of 0x2340 bytes from +0x10): whether the slot is used, its long name, its difficulty byte, its career
// distance and the 27 car states. A summary, not the whole slot: the record itself is copied from the store when the player takes the file.
struct SlotSummary {
  std::uint32_t used = 0;
  std::array<std::uint8_t, 20> name{};
  std::int32_t difficulty = 0;
  std::uint32_t distance = 0;
  std::array<std::uint8_t, 28> carStates{};
};
using Directory = std::array<SlotSummary, 3>;

// `0x2A86B8`: the record for a port and slot: result not asked, type, entry count and size zero (the free space is kept as it was).
void initHeader(Header& header, std::uint32_t port, std::uint32_t slot);

// Notes one wrapper call of the trace (a direct packet of the wrapper's address at the call's site): `returned` is what the call returned.
void note(MenuKit& kit, Site site, std::uint32_t function, std::int32_t returned, const Header& header);

// `0x2A87A8(record)`: 1 when four answers agreed (and the record's type, free space and result are set), else 0.
std::int32_t info(MenuKit& kit, Site site, Header& header, InfoState& state);

// `0x2A89A8(record)`: the folder's listing, answered at once with the entry count in the record: 1.
std::int32_t list(MenuKit& kit, Site site, Header& header);

// `0x2A94B8(record, buffer)` over `0x2A8BF8`: the whole data file in six calls (open, take the handle, read, take the size, close, take the answer). Returns 1 with `directory` filled from the store, 0 while it runs,
// `kResultChecksum` when the store holds a slot it could not read (the game's checksum failed). `outer` and `inner` are the two call sites.
std::int32_t readFile(MenuKit& kit, Site outer, Site inner, Header& header, ReadState& state, Directory& directory);

// ---- K8 U3a (additive): the save side's wrappers (docs/behaviour/menus/memory_card.md) --------------------------------------------------------------------------------------------------------------------------------
inline constexpr std::uint32_t kMakeFolder = 0x2A8F40, kWrite = 0x2A9030, kRemove = 0x2A92E0, kCreateFolder = 0x2A9838, kSaveSlot = 0x2ABC18, kWriteFile = 0x2A95A0;
// The four icon files the folder is created with (`icon.sys` and the three icons). Their sizes (the icon pack's table `0x1E379D0`) are not modelled: the record's size word keeps its value through their writes
// (it is not compared; D1644).
inline constexpr std::uint32_t kIconFiles = 4;
// The card's free space (clusters) the save side needs before it creates the folder (`0x2A9838`, `0x2AD388`).
inline constexpr std::int32_t kFreeNeeded = 0x1A4;

// The write wrapper's step word (`gp - 0x61F4`, `0x2A9030`: open, write, close, one call each).
struct WriteState {
  std::uint32_t step = 0;
};
// The folder's creation (`0x2A9838`): its step word (`gp - 0x61C4`) and the icon file being written (`gp - 0x597C`).
struct FolderState {
  std::uint32_t step = 0;
  std::uint32_t file = 0;
};
// The data file's write with its read-back (`0x2A95A0`): the step word (`0x3344A0`) and the read-back's mismatch count (`0x3344A4`).
struct FileWriteState {
  std::uint32_t step = 0;
  std::uint32_t mismatches = 0;
};

// A wrapper of the screen's own whose value is known only after the inner wrappers it calls (the slot save `0x2ABC18`): the trace logs it before them, so its packet is opened first (`noteOpen`, the index of the
// call in the frame) and its returned value and the record's words filled in afterwards (`noteClose`).
std::size_t noteOpen(MenuKit& kit, Site site, std::uint32_t function);
void noteClose(MenuKit& kit, std::size_t index, std::int32_t returned, const Header& header);

// What the screens read of a career for the file list (the store's record as a slot of the buffer).
SlotSummary summaryOf(const career::Record& record);

// `0x2A89A8(record)` with the folder's existence said by the caller (the save side, which creates the folder: an empty folder is not something the store can tell apart from no folder). 1, the count 7 or 0.
std::int32_t list(MenuKit& kit, Site site, Header& header, bool folder);

// `0x2A9838(record)`: the folder of a card with no data: the card is asked (the info wrapper at its own site, `state` shared with the screens' polls), the folder made (`0x2A8F40`), the four icon files written
// (`0x2A9030`, three calls each). 1 when done, 0 while it runs, -2 when the card already has entries or is unusable, -4 when it is too full. Nothing is written to the store: the game's data file is created all zero
// afterwards by `writeFile`, which the store has no form for (three empty slots).
std::int32_t createFolder(MenuKit& kit, Site site, Header& header, FolderState& folder, InfoState& info, WriteState& write);

// `0x2A95A0(record, buffer, 0x69E0)`: the data file written (`0x2A9030`) and read back (`0x2A8BF8`, six calls) and compared: 1 when they agree, 0 while it runs. The store is written by the caller when it returns 1.
std::int32_t writeFile(MenuKit& kit, Site site, Header& header, FileWriteState& state, WriteState& write, ReadState& read);

// `0x2A9030(record, name, buffer, size)` for one icon file of the slot save's rewrite (`0x2ABC18` state 4, the call at its own site): open, write, close, one call each; 1 at the third. Nothing goes to the store (the icon
// files are the host's export, `host/card_export`).
std::int32_t writeIcon(MenuKit& kit, Site site, Header& header, WriteState& write);

// `0x2A92E0(record, name)`: a file of the folder deleted, answered at the first call: 1.
std::int32_t removeFile(MenuKit& kit, Site site, Header& header);

}  // namespace kamata::ui::menu::kit::ext::card
