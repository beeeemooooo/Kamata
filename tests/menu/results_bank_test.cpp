// The voice bank load's step machine (kit/ext/results_bank `voiceLoadStep`, the game's `0x299F50` and `0x29A0E0`) over a made-up loader (K8 U6): step 0 starts the stream wait at its site, step 1 polls the bank's
// load with (entry, 3, 0) at its site until the loader answers done, step 2 ends with 1 and the step word back at 0; a step word the game never writes does nothing. W7 and W40 prove the calls against the oracle;
// this pins the machine's order and its reset.
#include <cstdio>
#include <vector>

#include "check.h"
#include "ui/menu/kit/ext/results_bank.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/machine/menu_machine.h"

int g_failures = 0;

namespace {

using namespace kamata::ui::menu;
namespace bank = kamata::ui::menu::kit::ext::bank;

struct Poll {
  LoaderFn fn;
  Site site;
  std::vector<std::int32_t> args;
};

class Fake : public MenuServices {
 public:
  std::int32_t sound(Site site, SoundFn fn, std::span<const std::int32_t> args) override {
    sounds.push_back(Sound{fn, site, std::vector<std::int32_t>(args.begin(), args.end())});
    return 0;
  }
  struct Sound {
    SoundFn fn;
    Site site;
    std::vector<std::int32_t> args;
  };
  std::vector<Sound> sounds;
  std::uint32_t random(Site) override { return 0; }
  std::int32_t loader(Site site, LoaderFn fn, std::span<const std::int32_t> args) override {
    polls.push_back(Poll{fn, site, std::vector<std::int32_t>(args.begin(), args.end())});
    if (fn != LoaderFn::BankLoad) return 1;
    return busyPolls-- > 0 ? 0 : 1;
  }
  std::vector<Poll> polls;
  int busyPolls = 0;
};

struct Rig {
  Fake services;
  KitTables tables;
  CallRecorder recorder;
  kamata::career::Record record{};
  kamata::view::MenuCallFrame frame;
  MenuState state;
  MenuPads pads;
  MenuContext context{frame, services, tables, recorder, record};
  MenuKit kit() { return MenuKit(state, pads, context); }
};

constexpr bank::VoiceLoadSites kSites{0x1000, 0x2000};

}  // namespace

int main() {
  // The whole load with two busy polls: the wait, three polls, the end; then the word is 0 and a next load starts over.
  {
    Rig r;
    MenuKit kit = r.kit();
    r.services.busyPolls = 2;
    std::uint32_t step = 0;
    std::vector<int> answers;
    for (int i = 0; i < 6; ++i) answers.push_back(bank::voiceLoadStep(kit, step, kSites, 0x3D7));
    CHECK((answers == std::vector<int>{0, 0, 0, 0, 1, 0}));
    CHECK(step == 1);   // the sixth call started the next load
    CHECK(r.services.polls.size() == 5);
    CHECK(r.services.polls[0].fn == LoaderFn::StreamWait && r.services.polls[0].site == kSites.streamWait);
    for (std::size_t i = 1; i < 4; ++i) CHECK(r.services.polls[i].fn == LoaderFn::BankLoad && r.services.polls[i].site == kSites.loadPoll && (r.services.polls[i].args == std::vector<std::int32_t>{0x3D7, 3, 0}));
    CHECK(r.services.polls[4].fn == LoaderFn::StreamWait);
    CHECK(r.services.sounds.empty());   // sites without reverb depth sites (0x299F50's) set no depth
  }
  // A step word the game never writes: no call and no end.
  {
    Rig r;
    MenuKit kit = r.kit();
    std::uint32_t step = 7;
    CHECK(bank::voiceLoadStep(kit, step, kSites, 0x3D7) == 0);
    CHECK(step == 7 && r.services.polls.empty());
  }
  // The results' bank keeps its step in its outside word.
  {
    Rig r;
    MenuKit kit = r.kit();
    CHECK(bank::resultsBankLoad(kit) == 0);
    CHECK(r.state.outside[outside_word::kResultsBankStep] == 1);
    CHECK(r.services.polls.size() == 1 && r.services.polls[0].site == 0x29A130);
    // Kamata#23: 0x29A0E0's step 0 sets the reverb's depth 0x1FFF on both halves (0x295C58, mode -1), at its two call sites.
    CHECK(r.services.sounds.size() == 2);
    for (std::size_t half = 0; half < r.services.sounds.size() && half < 2; ++half) {
      const auto& s = r.services.sounds[half];
      CHECK(s.fn == SoundFn::ReverbDepth && s.site == (half == 0 ? 0x29A154u : 0x29A168u));
      CHECK((s.args == std::vector<std::int32_t>{static_cast<std::int32_t>(half), 0x1FFF, 0x1FFF, -1}));
    }
    CHECK(bank::resultsBankLoad(kit) == 0);   // step 1, the poll: no depth again
    CHECK(r.services.sounds.size() == 2);
  }
  if (g_failures == 0) std::printf("menu_results_bank_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
