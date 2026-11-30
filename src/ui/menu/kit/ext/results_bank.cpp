#include "ui/menu/kit/ext/results_bank.h"

namespace kamata::ui::menu::kit::ext::bank {

namespace {

constexpr int kResultsBank = 0x3D7;
constexpr VoiceLoadSites kResultsBankSites{0x29A130, 0x29A180};   // 0x29A0E0's stream wait (step 0) and its poll (step 1)
constexpr Site kStopStreamWait = 0x29A250;                         // 0x29A230's call of the stream wait

}  // namespace

int voiceLoadStep(MenuKit& kit, std::uint32_t& step, const VoiceLoadSites& sites, int entry) {
  switch (step) {
    case 0:
      kit.loader(sites.streamWait, LoaderFn::StreamWait, {});
      step = 1;
      return 0;
    case 1:
      if (kit.loader(sites.loadPoll, LoaderFn::BankLoad, {entry, 3, 0}) != 0) step = 2;
      return 0;
    case 2:
      step = 0;
      return 1;
    default:
      return 0;
  }
}

int resultsBankLoad(MenuKit& kit) { return voiceLoadStep(kit, kit.state().outside[outside_word::kResultsBankStep], kResultsBankSites, kResultsBank); }

void voicesStop(MenuKit& kit, Site tailSite) {
  kit.loader(kStopStreamWait, LoaderFn::StreamWait, {});
  kit.sound(tailSite, SoundFn::Fn2A0F30, {});
}

void resultsBankRelease(MenuKit& kit, Site tailSite) { kit.sound(tailSite, SoundFn::BankRelease, {kResultsBank}); }

}  // namespace kamata::ui::menu::kit::ext::bank
