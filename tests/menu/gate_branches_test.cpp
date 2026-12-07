// The branches the K8 gate closed that no walk reaches (docs/status/k8/gate-gaps.md section 2, 2026-11-26), over made-up words: the music player's hand-off (states 1 to 3), the options menu's loading state (-1), REPLAY of a
// finished race and the Grand Prix over on the results' list, the pause's Free Run branch and its unlisted states, and the results dispatcher's mode with no results. Each branch is written from the decompile of the
// game's function (the address is named at its test); no trace holds them, so the comparison is the words and calls the code reads.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/machine/menu_machine.h"
#include "ui/menu/kit/ext/card_load.h"
#include "ui/menu/screens/options_menu/options_menu.h"
#include "ui/menu/screens/music_player/music_player.h"
#include "ui/menu/screens/pause_game/pause_game.h"
#include "ui/menu/screens/results_dispatch/results_dispatch.h"
#include "ui/menu/screens/results_gp_standings/results_gp_standings.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
using kamata::view::MenuCall;
using kamata::view::MenuPrimitive;
namespace runner = kamata::ui::menu::kit::ext::runner;

// The services of the test: the loader answers what the test says, and the sound library says which track plays.
class Fake : public MenuServices {
 public:
  struct Sound {
    Site site;
    SoundFn fn;
    std::int32_t first;
  };
  std::int32_t sound(Site site, SoundFn fn, std::span<const std::int32_t> args) override {
    sounds.push_back({site, fn, args.empty() ? 0 : args[0]});
    return fn == SoundFn::MusicQuery ? playing : 0;
  }
  std::uint32_t random(Site) override { return 0; }
  std::int32_t loader(Site site, LoaderFn fn, std::span<const std::int32_t>) override {
    polls.push_back({site, fn});
    return loaderAnswer;
  }
  std::vector<Sound> sounds;
  struct Poll {
    Site site;
    LoaderFn fn;
  };
  std::vector<Poll> polls;
  std::int32_t loaderAnswer = 1;
  std::int32_t playing = 0;
  int count(SoundFn fn) const {
    int n = 0;
    for (const Sound& s : sounds) n += s.fn == fn ? 1 : 0;
    return n;
  }
};

struct Rig {
  Fake services;
  KitTables tables;
  CallRecorder recorder;
  kamata::career::Record record{};
  kamata::view::MenuCallFrame frame;
  MenuState state = makeMenuStart();
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  // One tick of the screen `name`: the frame and the sounds start clean, as the machine's tick does.
  MenuResult step(const char* name) {
    frame.clear();
    recorder.reset();
    services.sounds.clear();
    services.polls.clear();
    MenuKit kit(state, pads, context);
    return screenRegistry()[static_cast<std::size_t>(findScreenByName(name))].step(kit, static_cast<std::size_t>(findScreenByName(name)));
  }
  std::uint32_t& word(std::size_t index) { return state.block[index]; }
  bool helperCalled(std::uint32_t address, Site site, std::uint32_t alpha) const {
    for (const MenuCall& c : frame.calls)
      if (c.primitive == MenuPrimitive::DirectPacket && c.site == site && c.ints[0] == address && c.ints[1] == 0xFF && c.ints[2] == 0xFF && c.ints[3] == 0xFF && c.ints[4] == alpha) return true;
    return false;
  }
};

constexpr std::uint32_t kLoading = static_cast<std::uint32_t>(-1);

}  // namespace

int main() {
  // Options menu, state -1 (0x290FF0): the menus' loader `0x24C838(0)` is polled once a tick; while it answers 0 nothing else happens; at its 1 the state goes to 0, the music (not playing) starts on track 4 and the
  // cursor is on MUSIC PLAYER (item 5).
  {
    Rig r;
    r.word(word::kState) = kLoading;
    r.services.loaderAnswer = 0;
    CHECK(r.step("options_menu").kind == MenuResultKind::Stay);
    CHECK(r.word(word::kState) == kLoading && r.services.polls.size() == 1 && r.services.polls[0].fn == LoaderFn::MenusLoad && r.services.sounds.empty());
    r.services.loaderAnswer = 1;
    CHECK(r.step("options_menu").kind == MenuResultKind::Stay);
    CHECK(r.word(word::kState) == 0 && r.word(word::kSelV) == 5);
    CHECK(r.services.count(SoundFn::MusicQuery) == 1 && r.services.count(SoundFn::MusicStart) == 1);
    CHECK(r.services.sounds.back().fn == SoundFn::MusicStart && r.services.sounds.back().first == 4);
    // The menus' track already plays: no start.
    Rig p;
    p.word(word::kState) = kLoading;
    p.services.playing = 4;
    p.step("options_menu");
    CHECK(p.word(word::kState) == 0 && p.services.count(SoundFn::MusicQuery) == 1 && p.services.count(SoundFn::MusicStart) == 0);
  }

  // Music player, states 1 to 3 (0x292798). State 1 writes the hub's mode 8 and class 1, clears the prelude word and the loading timer, makes the sound reset's calls and the bank set's release, and goes on
  // through state 2 in the same tick (the stream wait answers 1): state 3. It draws no loading animation. State 3 polls the race loader; the loading timer counts one more each tick and the animation
  // `0x245A88(timer)` is drawn, the done tick's too; at the loader's answer the hand-off is an Exit with the music player's code and the time of day, the screen is the options' in state -1 with item 5.
  {
    Rig r;
    const std::size_t row = static_cast<std::size_t>(findScreenByName("music_player"));
    const auto loadingCounter = [&r]() -> std::int64_t {
      for (const MenuCall& c : r.frame.calls)
        if (const auto counter = kamata::view::loading_draw::counterOf(c)) return *counter;
      return -1;
    };
    r.state.screen[row][music_player::kTimeOfDay] = 2;   // NIGHT, written by the decision
    r.word(word::kState) = 1;
    r.word(word::kPrelude) = 2;
    r.word(blockIndex(0x1E30854)) = 99;
    CHECK(r.step("music_player").kind == MenuResultKind::Stay);
    CHECK(r.word(word::kState) == 3 && r.word(word::kPrelude) == 0 && r.word(blockIndex(0x1E30854)) == 0);
    CHECK(r.state.screen[row][music_player::kHubMode] == 8 && r.state.screen[row][music_player::kHubClass] == 1);
    CHECK(r.services.polls.size() == 1 && r.services.polls[0].fn == LoaderFn::StreamWait && r.services.polls[0].site == 0x29A618);   // the sound reset's stream wait
    CHECK(r.services.sounds.size() == 4);
    if (r.services.sounds.size() == 4) {
      CHECK(r.services.sounds[0].fn == SoundFn::Fn2A06B8 && r.services.sounds[0].site == 0x29A608);
      CHECK(r.services.sounds[1].fn == SoundFn::MusicStop && r.services.sounds[1].site == 0x29A610);
      CHECK(r.services.sounds[2].fn == SoundFn::StopVoices && r.services.sounds[2].site == 0x29A620 && r.services.sounds[2].first == 0xFF);
      CHECK(r.services.sounds[3].fn == SoundFn::BankSetRelease && r.services.sounds[3].site == 0x299810 && r.services.sounds[3].first == 3);
    }
    CHECK(loadingCounter() == -1);
    r.services.loaderAnswer = 0;
    CHECK(r.step("music_player").kind == MenuResultKind::Stay);
    CHECK(r.word(word::kState) == 3 && r.word(blockIndex(0x1E30854)) == 1 && r.services.polls.size() == 1 && r.services.polls[0].fn == LoaderFn::RaceLoad);
    CHECK(loadingCounter() == 1 && r.services.sounds.empty());
    r.services.loaderAnswer = 1;
    const MenuResult handOff = r.step("music_player");
    CHECK(handOff.kind == MenuResultKind::Exit && handOff.code == kMenuExitMusicPlayer && handOff.payload[0] == 2);
    CHECK(r.word(word::kState) == kLoading && r.word(word::kSelV) == 5 && r.word(word::kScreen) == 5 && r.word(blockIndex(0x1E30854)) == 2);
    CHECK(loadingCounter() == 2);
    // State 2 alone (the one the first tick passes through) goes to 3; a state the machine has no case for does nothing.
    Rig s;
    s.word(word::kState) = 2;
    s.step("music_player");
    CHECK(s.word(word::kState) == 3);
    Rig t;
    t.word(word::kState) = 7;
    CHECK(t.step("music_player").kind == MenuResultKind::Stay && t.word(word::kState) == 7);
  }

  // The hand-off meets the options' loading: the Exit's screen word is the options', so the next tick of the machine's dispatch is the loader's state.
  {
    Rig r;
    r.word(word::kGroup) = 2;
    r.word(word::kScreen) = 0xB;
    r.word(word::kState) = 3;
    const MenuResult handOff = stepMenu(r.state, r.pads, r.context);
    CHECK(handOff.kind == MenuResultKind::Exit && r.word(word::kScreen) == 5 && r.word(word::kState) == kLoading);
    const MenuResult back = stepMenu(r.state, r.pads, r.context);
    CHECK(back.kind == MenuResultKind::Stay && r.word(word::kState) == 0 && r.word(word::kSelV) == 5);
  }

  // The results' list (0x26C030 state 0xB, the decision): the race is finished (laps = lap words - 1) and the cursor is on REPLAY: the screen goes white over 60 ticks (`0x21E968(255, 255, 255, 127 * t / 60)`),
  // then answers 3, with the cursor back on the first item and the timer at 0.
  {
    Rig r;
    r.state.race.lapCount = 3;
    r.state.race.modeSub = 4;
    r.pads.pad[0].decision = 0x40;
    r.word(word::kState) = 0xB;
    r.word(word::kSubMode) = 1;
    r.word(word::kSelV) = 1;
    int stays = 0;
    MenuResult last;
    for (int tick = 0; tick < 80; ++tick) {
      last = r.step("results_gp_standings");
      if (last.kind != MenuResultKind::Stay) break;
      CHECK(r.helperCalled(0x21E968, 0x26C3F8, static_cast<std::uint32_t>(tick * 127 / 60)));
      CHECK(r.word(word::kSubMode) == 2);
      r.pads.pad[0].decision = 0;   // the sub-mode 2 keeps the decision
      ++stays;
    }
    CHECK(stays == 60 && last.kind == MenuResultKind::Exit && last.code == 3);
    CHECK(r.word(word::kSelV) == 0 && r.word(word::kTimer18) == 0 && r.word(word::kState) == 0xB);
  }

  // The Grand Prix over (the round's place is past the limit and no chance is left; the cursor is on the first item): the event log's award 10 and the history entry, then the leave page (state 0xD, timer 0).
  {
    Rig r;
    r.pads.pad[0].decision = 0x40;
    r.word(word::kState) = 0xB;
    r.word(word::kSubMode) = 1;
    r.word(word::kSelV) = 0;
    r.word(word::kTimer24) = 77;
    r.state.race.position = 0;   // the place is 0 and the table is absent (limit 0): the place is past the limit
    r.state.race.lapCount = 1;   // not finished: a race in progress has no REPLAY item
    r.state.race.modeSub = 4;
    r.step("results_gp_standings");   // fills the prefix's chance word: chances 0
    CHECK(r.word(word::kState) == 0xD && r.word(word::kTimer24) == 0 && r.word(word::kSubMode) == 0);
    bool award = false, history = false;
    for (const MenuCall& c : r.frame.calls) {
      if (c.primitive != MenuPrimitive::DirectPacket) continue;
      award = award || (c.site == 0x26C4B8 && c.ints[0] == 0x251240 && c.ints[1] == 10);
      history = history || (c.site == 0x26C4DC && c.ints[0] == 0x28B990);
    }
    CHECK(award && history);
  }

  // The pause's retire page for the Free Run (0x25CCC0 state 3): the switch has no case for mode 3, so at the decision (the counter 0x424) the answer stays 1: the counter is set and nothing ends or is refused.
  {
    Rig r;
    const std::size_t row = static_cast<std::size_t>(findScreenByName("pause_game"));
    r.state.outside[pause_game::kOutsideMode] = 3;
    r.state.screen[row][pause_game::kState] = pause_game::kStateRetirePage;
    r.state.screen[row][pause_game::kCounter] = 0x424;
    const MenuResult result = r.step("pause_game");
    // The page's own decision follows on the same counter (0x424, the cursor on RETRY): the retire's answer 2, not a refusal.
    CHECK(result.kind == MenuResultKind::Exit && result.code == pause_game::kRetire);
    CHECK(r.state.screen[row][pause_game::kCounter] == 0x425);   // set to 0x424, then the page's tick counts one more
    // A state word the game's switch has no case for (5): the tick runs the prologue and the epilogue and answers state + 6.
    Rig s;
    s.state.screen[row][pause_game::kState] = 5;
    const MenuResult none = s.step("pause_game");
    CHECK(none.kind == MenuResultKind::Stay && none.code == 11 && s.state.screen[row][pause_game::kCounter] == 1);   // the tick's count is the jump table's default tail
  }

  // The results dispatcher (0x274018): a mode the switch has no case for is answered 0, nothing done (a Stay), whatever the word is; the demo's 8 and the words no writer produces.
  {
    Rig r;
    MenuKit kit(r.state, r.pads, r.context);
    const std::size_t row = static_cast<std::size_t>(findScreenByName("results_dispatch"));
    for (const std::uint32_t mode : {7u, 8u, 9u, 10u, 0xFFFFFFFFu}) {
      const MenuResult result = stepResultsOfMode(kit, row, mode);
      CHECK(result.kind == MenuResultKind::Stay && result.code == 0);
    }
    CHECK(r.frame.calls.empty());
  }

  // The load screen's cancel (0x2B03A8 states 10 and 0xB): the question "EXIT WITHOUT LOADING?" is undecided (the information line gives its text 0x18 while the cursor is on NO), NO lists the card again (state 2, the
  // card record's type cleared), YES leaves through state 0xB, which answers 2: the dispatcher enters the main menu with its cursor on LOAD when the record has an entry.
  {
    Rig r;
    const std::size_t row = static_cast<std::size_t>(findScreenByName("load_game"));
    kit::ext::card_load::Local local;
    local.initialised = 1;
    local.state = 10;
    local.busy = 1;
    local.body = 1;
    writePool(r.state, row, local);
    CHECK(r.step("load_game").kind == MenuResultKind::Stay);
    local = readPool<kit::ext::card_load::Local>(r.state, row);
    CHECK(local.state == 10 && local.busy == 4 && local.exitAsked == 1 && r.word(word::kTextId) == 0x18 && r.word(word::kSelH) == 1);
    r.pads.pad[0].decision = 0x40;   // NO (the question starts on it)
    CHECK(r.step("load_game").kind == MenuResultKind::Stay);
    local = readPool<kit::ext::card_load::Local>(r.state, row);
    CHECK(local.state == 2 && local.header[0].type == -1 && local.exitAsked == 0);
    // YES: the cursor on the first word and the answer YES (as the cursor's move leaves them), then the decision.
    local.state = 10;
    local.busy = 3;
    local.dialogStep = 1;
    local.dialogAnswer = 1;
    writePool(r.state, row, local);
    r.word(word::kSelH) = 0;
    r.record.name_long[0] = 'A';
    CHECK(r.step("load_game").kind == MenuResultKind::Stay);
    local = readPool<kit::ext::card_load::Local>(r.state, row);
    CHECK(local.state == 0xB);
    r.pads.pad[0].decision = 0;
    local.selected[0] = 2;
    writePool(r.state, row, local);
    CHECK(r.step("load_game").kind == MenuResultKind::Stay);
    local = readPool<kit::ext::card_load::Local>(r.state, row);
    CHECK(local.state == 0 && local.remembered[0] == 2 && local.ticks == 0);   // (-1, then the machine's own count)
    CHECK(r.word(word::kScreen) == 4 && r.word(word::kGroup) == 2 && r.word(word::kPrelude) == 0 && r.word(word::kSelV) == 1);
    // A record with no entry puts the cursor on the first item.
    Rig e;
    local = kit::ext::card_load::Local{};
    local.initialised = 1;
    local.state = 0xB;
    local.busy = 3;
    writePool(e.state, row, local);
    e.step("load_game");
    CHECK(e.word(word::kScreen) == 4 && e.word(word::kSelV) == 0);
  }

  // The load screen's empty card (state 9, 0x2AFAF8): the message and the sweeping line each tick (the line counter counts), the information line 0x1B; the decision button asks the exit question (state 10).
  {
    Rig r;
    const std::size_t row = static_cast<std::size_t>(findScreenByName("load_game"));
    kit::ext::card_load::Local local;
    local.initialised = 1;
    local.state = 9;
    local.busy = 3;
    local.header[0].count = 0;
    writePool(r.state, row, local);
    CHECK(r.step("load_game").kind == MenuResultKind::Stay);
    local = readPool<kit::ext::card_load::Local>(r.state, row);
    CHECK(local.state == 9 && local.line == 1 && r.word(word::kTextId) == 0x1B);
    bool message = false;
    for (const MenuCall& c : r.frame.calls) message = message || (c.site == 0x2AFBB0 && c.primitive == MenuPrimitive::Text);
    CHECK(message);
    r.pads.pad[0].decision = 0x40;
    CHECK(r.step("load_game").kind == MenuResultKind::Stay);
    local = readPool<kit::ext::card_load::Local>(r.state, row);
    CHECK(local.state == 10 && local.line == 0 && local.busy == 3 && local.dialogStep == 0);
  }

  if (g_failures == 0) std::printf("gate branches: ok\n");
  return g_failures == 0 ? 0 : 1;
}
