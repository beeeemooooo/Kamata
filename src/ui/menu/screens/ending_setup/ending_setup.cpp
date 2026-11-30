#include "ui/menu/screens/ending_setup/ending_setup.h"

#include "ui/menu/kit/ext/ending_state.h"

namespace kamata::ui::menu {

namespace {

namespace ending = kit::ext::ending;

// Sites (the oracle's trace of run k8-end-c, the calls' own `ra` in 0x237D78).
constexpr Site kStreamWaitStart = 0x237E00;   // `0x29A630()`, state 0
constexpr Site kFilePoll = 0x237E44;          // `0x2937C0(out, 900, heap)`, state 1
constexpr Site kMusicStart = 0x237E90;        // `0x2A1118(0x17, 1)`: the ending's music, started paused
constexpr Site kMusicReady = 0x237EA8;        // `0x2A1340()`
constexpr Site kMusicGo = 0x237EB8;           // `0x2A1360()`: the paused music goes

constexpr int kEndingEntry = 900;             // the ending's pack: the pictures, the title cards and the staff roll's letters
constexpr std::int32_t kEndingTrack = static_cast<std::int32_t>(view::ending_helpers::kEndingTrack);
constexpr std::uint32_t kStaffRollHandler = outside_word::kHandlerStaffRoll;

}  // namespace

MenuResult stepEndingSetup(MenuKit& kit, std::size_t row) {
  const int found = findScreenByName(ending::kPoolScreen);   // the words are the staff roll's (kit/ext/ending_state.h)
  if (found < 0) return unportedScreen(255, 255, static_cast<std::uint32_t>(row));   // a registry without the staff roll: said, never a write into another screen's pool
  const std::size_t poolRow = static_cast<std::size_t>(found);
  ending::Pool p = readPool<ending::Pool>(kit.state(), poolRow);
  MenuResult result;
  switch (p.state) {
    case 0:
      // The slots' and both records' live flags, the five counters and the second slot's live flag (the game clears exactly these; the rest is written when a record starts).
      p.slots[ending::slot_word::kLive] = 0;
      p.slots[ending::kSlotWords + ending::slot_word::kLive] = 0;
      p.slots[2 * ending::kSlotWords + ending::slot_word::kLive] = 0;
      p.zoomLive = 0;
      p.fadeLive = 0;
      p.tick = p.schedule = p.fadeRecord = p.zoomRecord = p.ring = 0;
      kit.loader(kStreamWaitStart, LoaderFn::StreamWait, {});
      p.state = 1;
      break;
    case 1:
      if (kit.loader(kFilePoll, LoaderFn::FileLoad, {0, kEndingEntry, 0}) == 1) p.state = 2;   // the pack is read over the menus' heap (0x368500): the menus load theirs again on the way back
      break;
    case 2:
      kit.sound(kMusicStart, SoundFn::MusicStart, {kEndingTrack, 1});
      p.state = 3;
      break;
    case 3:
      if (kit.sound(kMusicReady, SoundFn::MusicReady, {}) == 1) {
        kit.sound(kMusicGo, SoundFn::MusicFadeStop, {});   // 0x2A1360: "go" for a paused music (the services' name says stop: docs/status/k8/a1.md 1.1)
        p.state = 0;
        kit.state().outside[outside_word::kFlowHandler] = kStaffRollHandler;
        result.kind = MenuResultKind::Exit;
        result.code = kStaffRollHandler;
      }
      break;
    default:
      return unportedScreen(255, 255, p.state);   // a state the game never writes (seeded or corrupted): said, not stepped in silence
  }
  writePool(kit.state(), poolRow, p);
  return result;
}

}  // namespace kamata::ui::menu
