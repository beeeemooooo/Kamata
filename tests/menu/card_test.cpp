// The card side of the menus over made-up data (K8 K6B): the test module's store feeding (a walk's card file decoded through the career codec into the recording store), and the load screen's branches the walk W7
// does not reach, driven through the machine over the recording store: an empty file chosen shows its message (text 0x20) and copies nothing; a slot the store cannot read makes the read answer the checksum
// failure, which is tried four times (the data-error cue 0x235 plays at the fourth) and then reaches the message screen, which is not ported; a used file chosen is loaded into the record and "LOAD COMPLETE."
// hands over to the status report. Its own program (not kit_test): the career records are large and the address sanitizer's frames multiply them.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>

#include "career/slot_scan.h"
#include "check.h"
#include "menu/store_feed.h"
#include "ui/menu/screens/memory_card/memory_card.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/machine/menu_machine.h"

int g_failures = 0;

namespace {

using namespace kamata;
using namespace kamata::ui::menu;

class Logging : public MenuServices {
 public:
  std::int32_t sound(Site, SoundFn fn, std::span<const std::int32_t> args) override {
    if (fn == SoundFn::Cue && !args.empty()) cues.push_back(args[0]);
    return 0;
  }
  std::uint32_t random(Site) override { return 0; }
  std::vector<std::int32_t> cues;
};

struct Screen {
  Logging services;
  KitTables tables;
  CallRecorder recorder;
  career::Record record{};
  view::MenuCallFrame frame;
  MenuState state;
  MenuPads pads;
  career::RecordingSaveStore store;
  MenuContext context{frame, services, tables, recorder, record, &store};
  Screen() {
    tables.gaugeDivisor = 1000.0f;
    for (std::size_t i = 0; i < tables.gauge.size(); ++i) tables.gauge[i] = static_cast<std::int32_t>(i) * 10;
    state.block[word::kScreen] = 0xC;
    state.block[word::kGroup] = 2;
  }
  MenuResult tick() { return stepMenu(state, pads, context); }
  // Runs until the information line shows `text` (the file choice shows 0x30, the empty file's message 0x20) or `limit` ticks pass.
  bool runUntilText(std::uint32_t text, int limit) {
    for (int i = 0; i < limit; ++i) {
      if (tick().kind == MenuResultKind::Unported) return false;
      if (state.block[word::kTextId] == text) return true;
    }
    return false;
  }
};

void checkLoadScreenBranches() {
  career::Record first{};
  first.name_long[0] = 'A';
  first.career_distance = 4000;
  {
    const auto heap = std::make_unique<Screen>();
    Screen& s = *heap;
    s.store.put(0, first);
    CHECK(s.runUntilText(0x30, 300));
    for (int i = 0; i < 20; ++i) CHECK(s.tick().kind == MenuResultKind::Stay);   // the cursor may move after 16 ticks
    s.pads.pad[0].repeat = kPadDown;
    s.tick();
    s.pads.pad[0].repeat = 0;
    CHECK(s.state.block[word::kSelV] == 1);
    s.pads.pad[0].decision = 0x800;
    s.tick();
    s.pads.pad[0].decision = 0;
    CHECK(s.state.block[word::kTextId] == 0x20 && s.record.name_long[0] == 0);   // file 2 is empty: its message, nothing copied
    for (int i = 0; i < 20; ++i) s.tick();   // the message restarts the panel's tick counter: the cursor moves again after 16 ticks
    s.pads.pad[0].repeat = kPadUp;
    s.tick();
    s.pads.pad[0].repeat = 0;
    s.pads.pad[0].decision = 0x800;
    s.tick();
    s.pads.pad[0].decision = 0;
    CHECK(s.record.name_long[0] == 'A' && s.record.career_distance == 4000);   // file 1 is loaded into the record
    for (int i = 0; i < 3; ++i) s.tick();
    s.pads.pad[0].decision = 0x800;
    CHECK(s.tick().kind == MenuResultKind::Stay && s.state.block[word::kScreen] == 0x14);   // "LOAD COMPLETE." and the decision hand over to the status report
  }
  {   // the cancel button in the file choice goes to "EXIT WITHOUT LOADING?" (state 10, ported 2026-11-26): NO lists the card again and the choice comes back; YES leaves for the main menu
    const auto heap = std::make_unique<Screen>();
    Screen& s = *heap;
    s.store.put(0, first);
    CHECK(s.runUntilText(0x30, 300));
    s.pads.pad[0].cancel = 0x10;
    CHECK(s.tick().kind == MenuResultKind::Stay);   // the choice takes the cancel and sets state 10
    s.pads.pad[0].cancel = 0;
    CHECK(s.tick().kind == MenuResultKind::Stay && s.state.block[word::kScreen] == 0xC);   // the question, NO first
    s.pads.pad[0].decision = 0x800;
    CHECK(s.tick().kind == MenuResultKind::Stay);
    s.pads.pad[0].decision = 0;
    CHECK(s.runUntilText(0x30, 300));   // NO: the card is listed and read again, the file choice is back
    s.pads.pad[0].cancel = 0x10;
    s.tick();
    s.pads.pad[0].cancel = 0;
    s.tick();
    s.pads.pad[0].repeat = kPadLeft;   // the cursor to YES
    s.tick();
    s.pads.pad[0].repeat = 0;
    s.pads.pad[0].decision = 0x800;
    s.tick();
    s.pads.pad[0].decision = 0;
    CHECK(s.tick().kind == MenuResultKind::Stay && s.state.block[word::kScreen] == 4 && s.state.block[word::kGroup] == 2);   // YES: state 0xB answers 2, the main menu with its cursor on LOAD (the record has an entry)
  }
  {   // an empty card: the no-data message (state 9), then its decision asks the exit question; nothing is Unported
    const auto heap = std::make_unique<Screen>();
    Screen& s = *heap;
    bool message = false;
    for (int i = 0; i < 300 && !message; ++i) {
      CHECK(s.tick().kind == MenuResultKind::Stay);
      message = s.state.block[word::kTextId] == 0x1B;
    }
    CHECK(message);
  }
  {   // D1642: a folder made with no save in it is on the card: the listing finds it, the file choice comes (three empty files), not the no-data message
    const auto heap = std::make_unique<Screen>();
    Screen& s = *heap;
    CHECK(s.store.createFolder().ok());
    CHECK(s.runUntilText(0x30, 300));
    for (int i = 0; i < 20; ++i) CHECK(s.tick().kind == MenuResultKind::Stay);
    s.pads.pad[0].decision = 0x800;   // the first file of the empty folder
    CHECK(s.tick().kind == MenuResultKind::Stay);
    s.pads.pad[0].decision = 0;
    CHECK(s.state.block[word::kTextId] == 0x20 && s.record.name_long[0] == 0);   // its empty-file message, nothing copied, and the screen is not Unported
    for (int i = 0; i < 20; ++i) CHECK(s.tick().kind == MenuResultKind::Stay);
  }
  {
    const auto heap = std::make_unique<Screen>();
    Screen& s = *heap;
    s.store.put(0, first);
    s.store.set_unreadable(2, true);
    bool reached = false;
    for (int i = 0; i < 400 && !reached; ++i) reached = s.tick().kind == MenuResultKind::Unported;
    CHECK(reached);   // the message screen of the data error is not ported
    CHECK(s.services.cues.size() == 1 && s.services.cues[0] == 0x235);
    CHECK(s.record.name_long[0] == 0);
  }
}

// The walk's card file is decoded through the career codec and its used slots are put in the recording store; an empty slot stays empty, and a file the codec refuses (a wrong checksum) or that is not there
// feeds nothing and says why.
void checkStoreFeeding() {
  const auto fileHeap = std::make_unique<career::SaveFile>();
  career::SaveFile& file = *fileHeap;
  const auto madeHeap = std::make_unique<career::Record>();
  career::Record& made = *madeHeap;
  made.name_long[0] = 'A';
  made.name_long[1] = 'B';
  made.career_distance = 5000;
  file.slots[1].record = made;
  const core::Outcome<std::vector<std::uint8_t>> encoded = career::encode(file);
  CHECK(encoded.ok());
  const std::filesystem::path path = std::filesystem::temp_directory_path() / "kamata_menu_feed_test.bin";
  const auto write = [&](const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  };
  write(encoded.value);
  const auto storeHeap = std::make_unique<career::RecordingSaveStore>();
  career::RecordingSaveStore& store = *storeHeap;
  std::string error;
  CHECK(menutest::feedStoreFromFile(path.string(), store, error));
  CHECK(store.state(0) == career::SlotState::Empty && store.state(1) == career::SlotState::Used && store.state(2) == career::SlotState::Empty);
  const core::Outcome<career::Record> loaded = store.load(1);
  CHECK(loaded.ok() && loaded.value.name_long[0] == 'A' && loaded.value.name_long[1] == 'B' && loaded.value.career_distance == 5000);
  std::vector<std::uint8_t> damaged = encoded.value;
  damaged[0x100] ^= 0x5A;   // inside the summed bytes: the checksum no longer matches
  write(damaged);
  const auto untouchedHeap = std::make_unique<career::RecordingSaveStore>();
  career::RecordingSaveStore& untouched = *untouchedHeap;
  error.clear();
  CHECK(!menutest::feedStoreFromFile(path.string(), untouched, error) && !error.empty());
  CHECK(untouched.state(1) == career::SlotState::Empty);
  std::filesystem::remove(path);
  error.clear();
  CHECK(!menutest::feedStoreFromFile(path.string(), untouched, error) && !error.empty());
}

// The main menu's cursor from the card (playtest 5: the menus' loader puts it on Load when the card holds a save, W7): the menus' first tick over an empty card, a card with a save, a card whose only file cannot be read, and a career in memory.
void checkMainMenuCursor() {
  career::Record saved{};
  saved.name_long[0] = 'A';
  const auto start = [](Screen& s) {
    s.state.block[word::kGroup] = 0;   // the menus' first tick (group 0), not the load screen the rig starts on
    s.state.block[word::kScreen] = 0;
  };
  const auto cursorAfter = [](Screen& s, int ticks) {
    for (int i = 0; i < ticks; ++i) CHECK(s.tick().kind == MenuResultKind::Stay);
    CHECK(s.state.block[word::kScreen] == 4);   // the main menu
    return s.state.block[word::kSelV];
  };
  {
    const auto heap = std::make_unique<Screen>();
    start(*heap);
    heap->state.block[word::kSelV] = 2;   // what the entry already holds
    CHECK(cursorAfter(*heap, 1) == 2);    // an empty card leaves it
    heap->state.block[word::kSelV] = 0;
    CHECK(cursorAfter(*heap, 79) == 0);   // New Entry
  }
  {
    const auto heap = std::make_unique<Screen>();
    start(*heap);
    heap->store.put(1, saved);
    CHECK(cursorAfter(*heap, 1) == 3);    // the first tick leaves it on Load
    CHECK(cursorAfter(*heap, 79) == 3);   // and the fade-in and the wait do not move it
  }
  {
    const auto heap = std::make_unique<Screen>();
    start(*heap);
    CHECK(heap->store.createFolder().ok());
    CHECK(cursorAfter(*heap, 1) == 3);    // a folder made empty is on the card: the cursor is on Load (D1642)
  }
  {
    const auto heap = std::make_unique<Screen>();
    start(*heap);
    heap->store.put(2, saved);
    heap->store.set_unreadable(2, true);
    CHECK(cursorAfter(*heap, 80) == 3);   // a file that cannot be read is still a file on the card
  }
  {
    const auto heap = std::make_unique<Screen>();
    start(*heap);
    heap->store.put(0, saved);
    CHECK(cursorAfter(*heap, 1) == 3);
    heap->record = saved;                 // a career in memory (loaded from the card): the fade-in's first step moves the cursor to Continue
    CHECK(cursorAfter(*heap, 79) == 1);
  }
}

// D1642: the card's folder made and the visit cancelled. The save step over an empty card asks to create the folder (state 9); YES makes it (the store keeps it, with no career in it); the cancel leaves; the next
// visit over the same store lists the folder (state 4) and does not ask again. A store with no form for the empty folder (the default) asks again.
void checkEmptyFolderIsKept() {
  career::RecordingSaveStore store;
  const auto visit = [&](bool answerYes, bool& asked, bool& listed) {
    const auto heap = std::make_unique<Screen>();
    Screen& s = *heap;
    s.context.store = &store;
    s.state.block[word::kScreen] = 0x19;
    MenuKit kit(s.state, s.pads, s.context);
    asked = listed = false;
    for (int i = 0; i < 2000 && !asked && !listed; ++i) {
      const SaveStepTick tick = runSaveStep(kit);
      CHECK(!tick.unported);
      if (tick.unported) return;
      asked = tick.state == 9;
      listed = tick.state == 4;
    }
    if (!asked) return;
    if (answerYes) {   // the question's cursor starts on NO: Left to YES, then the decision, as W13 does after the question has been up for a while
      for (int i = 0; i < 20; ++i) runSaveStep(kit);
      s.pads.pad[0].repeat = kPadLeft;
      runSaveStep(kit);
      s.pads.pad[0].repeat = 0;
      s.pads.pad[0].decision = 0x800;
      runSaveStep(kit);
      s.pads.pad[0].decision = 0;
      for (int i = 0; i < 2000 && !store.hasFolder(); ++i) CHECK(!runSaveStep(kit).unported);
    }
  };
  bool asked = false, listed = false;
  visit(true, asked, listed);
  CHECK(asked && !listed);   // an empty card: no folder, the question
  CHECK(store.hasFolder() && career::continueSlot(store) == std::nullopt);   // made, with no career in it
  visit(false, asked, listed);
  CHECK(!asked && listed);   // the folder is listed, no second question
}

// D2040: a store that refuses the folder (`createFolder` fails) does not stop the visit. The game's failure of the creation is not ported, so the visit goes on as a card that made the folder: the creation
// completes to state 3 with nothing Unported, and the store keeps nothing.
void checkRefusedFolderGoesOn() {
  career::RecordingSaveStore store;
  store.fail_saves(true);
  const auto heap = std::make_unique<Screen>();
  Screen& s = *heap;
  s.context.store = &store;
  s.state.block[word::kScreen] = 0x19;
  MenuKit kit(s.state, s.pads, s.context);
  bool asked = false;
  for (int i = 0; i < 2000 && !asked; ++i) {
    const SaveStepTick tick = runSaveStep(kit);
    CHECK(!tick.unported);
    asked = tick.state == 9;
  }
  CHECK(asked);
  if (!asked) return;
  for (int i = 0; i < 20; ++i) runSaveStep(kit);
  s.pads.pad[0].repeat = kPadLeft;
  runSaveStep(kit);
  s.pads.pad[0].repeat = 0;
  s.pads.pad[0].decision = 0x800;
  runSaveStep(kit);
  s.pads.pad[0].decision = 0;
  bool created = false;
  for (int i = 0; i < 2000 && !created; ++i) {
    const SaveStepTick tick = runSaveStep(kit);
    CHECK(!tick.unported);
    if (tick.unported) return;
    created = tick.state == 3;
  }
  CHECK(created);              // the creation ran to its end
  CHECK(!store.hasFolder());   // and the refused store keeps no folder
}

}  // namespace

int main() {
  checkEmptyFolderIsKept();
  checkRefusedFolderGoesOn();
  checkMainMenuCursor();
  checkStoreFeeding();
  checkLoadScreenBranches();
  if (g_failures == 0) std::printf("menu card: ok\n");
  return g_failures == 0 ? 0 : 1;
}
