#include "ui/menu/kit/ext/card_library.h"

#include <algorithm>
#include <vector>

namespace kamata::ui::menu::kit::ext::card {

namespace {

constexpr std::uint32_t kInfoAgreeing = 4;   // the info wrapper's agreeing answers before it returns (`0x334CA4 < 4`)
constexpr std::int32_t kUnknownAnswer = 10;   // the value the wrapper's previous answers start from, which no real answer equals

// What the card says to `sceMcGetInfo`: the stand-ins of the page. A card the store could not offer (no store lent) is the same working card with nothing on it.
struct Answer {
  std::int32_t result;
  std::int32_t type;
  std::int32_t free;
  std::int32_t format;
};
constexpr Answer kWorkingCard = {0, kTypePs2, kFreeClusters, 1};

std::uint32_t asWord(std::int32_t v) { return static_cast<std::uint32_t>(v); }

// `0x2A87A8`'s step, without the note (the save side's wrappers note it at their own place in the order of the trace).
std::int32_t infoStep(Header& header, InfoState& state) {
  std::int32_t returned = 0;
  if (state.step == 0) {   // the first call: the previous answers start from values no answer equals, then it asks
    state.previousType = header.type;
    state.previousFree = header.free;
    state.previousResult = kUnknownAnswer;
    state.previousFormat = kUnknownAnswer;
    state.agree = 0;
    state.step = 1;
  }
  if (state.step == 1) {   // asks (`sceMcGetInfo`), and takes the answer on the next call
    state.step = 2;
  } else if (state.step == 2) {
    // The reference machine's `sceMcSync` has answered inside the call: the answer is there at the first poll (a wait of the card, not counted here; the game's timeout of 0xB5 polls is not modelled).
    const Answer answer = kWorkingCard;
    const bool same = (state.previousResult == answer.result || (state.previousResult == -1 && answer.result == 0) || (state.previousResult == -2 && answer.result == 0)) && state.previousType == answer.type &&
                      state.previousFree == answer.free && state.previousFormat == answer.format;
    if (same && ++state.agree >= kInfoAgreeing) {
      header.result = state.previousResult;
      if (state.previousResult == 0 && state.previousFormat == 0) header.result = -2;   // unformatted
      header.type = state.previousType;
      header.free = state.previousFree;
      state.step = 0;
      returned = 1;
    } else {
      if (!same) {
        state.agree = 0;
        state.previousResult = answer.result;
        state.previousType = answer.type;
        state.previousFree = answer.free;
        state.previousFormat = answer.format;
      }
      state.step = 1;
    }
  }
  return returned;
}

// `0x2A8BF8`'s six steps (open, take the handle, read, take the size, close, take the answer): 1 at the sixth call.
std::int32_t readStep(Header& header, ReadState& state) {
  switch (state.inner) {
    case 0:   // opens
    case 2:   // asks for the read
    case 4:   // closes
      ++state.inner;
      return 0;
    case 1:   // takes the open's answer (the handle)
      state.inner = 2;
      return 0;
    case 3:   // takes the read's answer: the whole file came
      header.size = kFileBytes;
      state.inner = 4;
      return 0;
    case 5:   // takes the close's answer; the read is done
      state.inner = 0;
      return 1;
    default:
      state.inner = 0;
      return 0;
  }
}

// `0x2A9030`'s steps: the open (and its answer), the write (and the size written), the flush and the close, one call each: 1 at the third.
std::int32_t writeStep(Header& header, WriteState& state, std::int32_t bytes) {
  switch (state.step) {
    case 0:
      state.step = 2;
      return 0;
    case 2:
      header.size = bytes;
      state.step = 4;
      return 0;
    case 4:
      state.step = 0;
      return 1;
    default:
      state.step = 0;
      return 0;
  }
}

}  // namespace

SlotSummary summaryOf(const career::Record& record) {
  SlotSummary slot;
  slot.used = 1;
  std::copy_n(record.name_long.begin(), std::min(record.name_long.size(), slot.name.size()), slot.name.begin());
  slot.name[slot.name.size() - 1] = 0;
  slot.difficulty = record.difficulty;
  slot.distance = record.career_distance;
  for (std::size_t i = 0; i < record.car_state.size() && i < slot.carStates.size(); ++i) slot.carStates[i] = static_cast<std::uint8_t>(record.car_state[i]);
  return slot;
}

void initHeader(Header& header, std::uint32_t port, std::uint32_t slot) {
  header.port = port;
  header.slot = slot;
  header.result = kResultNotReady;
  header.type = 0;
  header.count = 0;
  header.size = 0;
}

void note(MenuKit& kit, Site site, std::uint32_t function, std::int32_t returned, const Header& header) {
  kit.directPacket(site, function, {asWord(returned), asWord(header.type), asWord(header.result), asWord(header.count)});
}

std::int32_t info(MenuKit& kit, Site site, Header& header, InfoState& state) {
  const std::int32_t returned = infoStep(header, state);
  note(kit, site, kInfo, returned, header);
  return returned;
}

std::int32_t list(MenuKit& kit, Site site, Header& header) {
  career::SaveStore* store = storeOf(kit.context(), header.port);
  // Not `cardHoldsSave`: that stops at the first used slot, and this scan asks the store slot by slot, as the game's listing does.
  bool any = false;
  if (store != nullptr)
    for (std::size_t slot = 0; slot < career::kSlotCount; ++slot) any = any || store->state(slot) != career::SlotState::Empty;
  if (!any && store != nullptr) any = store->hasFolder();   // a folder made with no save in it is on the card all the same (D1642)
  header.count = any ? kFolderEntries : 0;   // the folder exists once a career has been saved (or was made): its seven entries
  note(kit, site, kList, 1, header);
  return 1;
}

std::int32_t readFile(MenuKit& kit, Site outer, Site inner, Header& header, ReadState& state, Directory& directory) {
  std::int32_t innerReturned = 0;
  std::int32_t outerReturned = 0;
  if (state.outer == 0) {   // the first call clears the buffer (`0x69E0` bytes) and starts the read
    directory = Directory{};
    state.outer = 1;
  }
  innerReturned = readStep(header, state);
  if (innerReturned == 1) {
    outerReturned = 1;
    state.outer = 0;
    career::SaveStore* store = storeOf(kit.context(), header.port);
    for (std::size_t slot = 0; slot < directory.size(); ++slot) {
      const career::SlotState has = store != nullptr ? store->state(slot) : career::SlotState::Empty;
      if (has == career::SlotState::Unreadable) outerReturned = kResultChecksum;   // the game's checksum of the file failed
      if (has != career::SlotState::Used) continue;
      const core::Outcome<career::Record> loaded = store->load(slot);
      if (loaded.ok()) directory[slot] = summaryOf(loaded.value);
      else outerReturned = kResultChecksum;
    }
    if (outerReturned != 1) directory = Directory{};
  }
  note(kit, outer, kReadFile, outerReturned, header);
  note(kit, inner, kRead, innerReturned, header);
  return outerReturned;
}

// ---- K8 U3a: the save side ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace {
// The wrappers' own call sites inside the library (the return addresses of their inner calls).
constexpr Site kCreateInfoSite = 0x2A987C, kCreateFolderSite = 0x2A9900, kCreateWriteSite = 0x2A9994;
constexpr Site kFileWriteSite = 0x2A9664, kFileReadSite = 0x2A96AC;
}  // namespace

std::size_t noteOpen(MenuKit& kit, Site site, std::uint32_t function) {
  const std::size_t index = kit.context().frame.calls.size();
  kit.directPacket(site, function, {0, 0, 0, 0});
  return index;
}

void noteClose(MenuKit& kit, std::size_t index, std::int32_t returned, const Header& header) {
  std::vector<view::MenuCall>& calls = kit.context().frame.calls;
  if (index >= calls.size()) return;
  calls[index].extra = {asWord(returned), asWord(header.type), asWord(header.result), asWord(header.count)};
}

std::int32_t list(MenuKit& kit, Site site, Header& header, bool folder) {
  header.count = folder ? kFolderEntries : 0;
  note(kit, site, kList, 1, header);
  return 1;
}

std::int32_t createFolder(MenuKit& kit, Site site, Header& header, FolderState& folder, InfoState& info, WriteState& write) {
  // The trace logs the wrapper first and its inner call after it: the inner step is taken first and both are noted in the trace's order.
  switch (folder.step) {
    case 0: {   // the card is asked until it answers
      const std::int32_t answer = infoStep(header, info);
      std::int32_t returned = 0;
      if (answer == 1) {
        folder.step = 1;
      } else if (answer != 0) {
        folder.step = 0;
        returned = answer;
      }
      note(kit, site, kCreateFolder, returned, header);
      note(kit, kCreateInfoSite, kInfo, answer, header);
      return returned;
    }
    case 1:
    case 3: {
      if (folder.step == 1) {   // a card with entries already, unformatted, in error or of the first console: refused; too full: refused
        if (header.count != 0 || header.result == -2 || header.result < -10 || header.type == 1 || header.type == 3) {
          folder.step = 0;
          note(kit, site, kCreateFolder, -2, header);
          return -2;
        }
        if (header.free < kFreeNeeded) {
          folder.step = 0;
          note(kit, site, kCreateFolder, -4, header);
          return -4;
        }
        folder.step = 3;
      }
      header.count = 0;   // `0x2A8F40`: the folder is made, answered inside the call
      folder.file = 0;
      folder.step = 4;
      note(kit, site, kCreateFolder, 0, header);
      note(kit, kCreateFolderSite, kMakeFolder, 1, header);
      return 0;
    }
    case 4:
    case 5: {   // the next icon file's name is put together (step 4), then the file is written
      folder.step = 5;
      const std::int32_t written = writeStep(header, write, header.size);   // (the icon file's size is not modelled: D1644)
      std::int32_t returned = 0;
      if (written == 1) {
        if (++folder.file < kIconFiles) {
          folder.step = 4;
        } else {
          folder.step = 0;
          returned = 1;
        }
      }
      note(kit, site, kCreateFolder, returned, header);
      note(kit, kCreateWriteSite, kWrite, written, header);
      return returned;
    }
    default:
      note(kit, site, kCreateFolder, 0, header);
      return 0;
  }
}

std::int32_t writeFile(MenuKit& kit, Site site, Header& header, FileWriteState& state, WriteState& write, ReadState& read) {
  switch (state.step) {
    case 0:   // the read-back buffer is cleared, then the write starts
      state.mismatches = 0;
      state.step = 1;
      [[fallthrough]];
    case 1: {
      const std::int32_t written = writeStep(header, write, kFileBytes);
      if (written == 1) state.step = 2;
      note(kit, site, kWriteFile, 0, header);
      note(kit, kFileWriteSite, kWrite, written, header);
      return 0;
    }
    case 2:
      state.step = 3;
      note(kit, site, kWriteFile, 0, header);
      return 0;
    case 3: {
      const std::int32_t back = readStep(header, read);
      if (back == 1) state.step = 4;
      note(kit, site, kWriteFile, 0, header);
      note(kit, kFileReadSite, kRead, back, header);
      return 0;
    }
    case 4:   // the file read back equals the buffer (the store keeps what it is given)
      state.step = 0;
      note(kit, site, kWriteFile, 1, header);
      return 1;
    default:
      state.step = 0;
      note(kit, site, kWriteFile, 0, header);
      return 0;
  }
}

std::int32_t writeIcon(MenuKit& kit, Site site, Header& header, WriteState& write) {
  const std::int32_t written = writeStep(header, write, header.size);   // (the icon file's size is not modelled: D1644)
  note(kit, site, kWrite, written, header);
  return written;
}

std::int32_t removeFile(MenuKit& kit, Site site, Header& header) {
  note(kit, site, kRemove, 1, header);
  return 1;
}

}  // namespace kamata::ui::menu::kit::ext::card
