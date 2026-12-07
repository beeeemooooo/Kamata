#include "host/menu_services.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "host/menu_sound.h"
#include "ui/menu/scene_load_gates.h"

namespace kamata::host {

using ui::menu::LoaderFn;
using ui::menu::Site;
using ui::menu::SoundFn;

void HostMenuServices::note(const std::string& line) {
  log_.push_back(line);
  if (!quiet_) std::fprintf(stderr, "menus: %s\n", line.c_str());
}

namespace {

// The game's functions the screens name by address without an enum value (status_flow.cpp's `soundAt` and `loadAt`).
constexpr std::uint32_t kRampFade = 0x299418, kRampRaise = 0x299438, kVoiceBankLoad = 0x2A00D8;
constexpr std::int32_t kRampBaseStep = 12;   // the level table's bases (0x1E36780) are its step 12 (load/sound_levels_load.h)
// K8 G1: a car model's load `0x274240(model, -1, -1, index)` (`LoaderFn::ModelLoad`) answers how many models of the screen's list it has made; the screens poll until it is one more than the index they ask with
// (the status report's one car asks with 0, the garage's list with its load index). The host answers at once, but for the loads of `ui::menu::sceneLoadGates` while it has a car gate.

std::int32_t arg(std::span<const std::int32_t> args, std::size_t i) { return i < args.size() ? args[i] : 0; }

}  // namespace

std::int32_t HostMenuServices::soundOn(MenuSound& target, Site site, std::uint32_t function, std::span<const std::int32_t> args) {
  std::int32_t result = 0;
  switch (function) {
    case static_cast<std::uint32_t>(SoundFn::Cue): target.cue(arg(args, 0), arg(args, 1), arg(args, 2)); break;
    case static_cast<std::uint32_t>(SoundFn::SoundStart):
      if (!target.soundStart(arg(args, 0), arg(args, 1), arg(args, 2)) && target.failure().empty()) note("a sound the menus' sound does not make (the queue or the clip channel): " + std::to_string(arg(args, 0)) + ", from " + std::to_string(site));
      break;
    case static_cast<std::uint32_t>(SoundFn::Playing): result = target.playing(); break;
    case static_cast<std::uint32_t>(SoundFn::Fn2A0898): target.stopGameSound(); break;
    case static_cast<std::uint32_t>(SoundFn::Fn2A06B8): target.clearRequests(); break;   // the music player's hand-off (its sound reset `0x29A5F8`)
    case static_cast<std::uint32_t>(SoundFn::OptionLevel): target.setOptionLevel(arg(args, 0), arg(args, 1)); break;   // K8 U4: the options' sound page
    case static_cast<std::uint32_t>(SoundFn::OptionStereo): target.setStereo(arg(args, 0)); break;
    case static_cast<std::uint32_t>(SoundFn::Fn2A0558): target.stopPair(); break;
    case static_cast<std::uint32_t>(SoundFn::Fn2A0460):
      target.startPair(arg(args, 0), arg(args, 1), arg(args, 2), arg(args, 3), arg(args, 4));
      result = target.pairHandle();
      break;
    case static_cast<std::uint32_t>(SoundFn::MusicStart): target.musicStart(arg(args, 0), arg(args, 1) != 0); break;
    case static_cast<std::uint32_t>(SoundFn::MusicQuery): result = target.musicQuery(); break;
    case static_cast<std::uint32_t>(SoundFn::MusicReady): result = target.musicReady(); break;
    case static_cast<std::uint32_t>(SoundFn::MusicGo): target.musicGo(); break;   // 0x2A1360: "go" for a paused music, not a stop (docs/status/k8/a1.md 1.1)
    case static_cast<std::uint32_t>(SoundFn::MusicStop): target.musicStop(); break;
    case static_cast<std::uint32_t>(SoundFn::MusicPair): target.musicPair(arg(args, 0)); break;
    case kRampFade: target.fadeRamp(arg(args, 0), arg(args, 1)); break;
    case kRampRaise: target.raiseRamp(arg(args, 0), arg(args, 1)); break;
    case static_cast<std::uint32_t>(SoundFn::BankRelease): break;   // the groups stay (the next load overwrites them): register row D1490
    // The music player's (docs/status/k8/music-player.md).
    case static_cast<std::uint32_t>(SoundFn::RampTo): target.rampTo(arg(args, 0), arg(args, 1), arg(args, 2)); break;
    case static_cast<std::uint32_t>(SoundFn::RampSet): target.rampSet(arg(args, 0), arg(args, 1)); break;
    case static_cast<std::uint32_t>(SoundFn::RampLevel): result = target.rampLevelOf(arg(args, 0)); break;
    case static_cast<std::uint32_t>(SoundFn::RampOptionLevel): result = target.optionLevelOf(arg(args, 0)); break;
    case static_cast<std::uint32_t>(SoundFn::RampTableLevel): result = target.rampTableLevel(arg(args, 0), arg(args, 1)); break;
    case static_cast<std::uint32_t>(SoundFn::RampBase): result = target.rampTableLevel(arg(args, 0), kRampBaseStep); break;
    case static_cast<std::uint32_t>(SoundFn::PairPlaying): result = target.pairPlaying(); break;
    case static_cast<std::uint32_t>(SoundFn::ReverbDepth): target.reverbDepth(arg(args, 0), arg(args, 1), arg(args, 2), arg(args, 3)); break;
    case static_cast<std::uint32_t>(SoundFn::Fn2A0E48): target.streamsSetUp(); break;
    case static_cast<std::uint32_t>(SoundFn::BankSetRelease): target.bankSetOut(arg(args, 0)); break;
    case static_cast<std::uint32_t>(SoundFn::ClipBuffer): result = 1; break;   // the clip buffer is the mixer's: always held, so the player takes none (0x2A0F88 is never asked)
    case static_cast<std::uint32_t>(SoundFn::StopVoices): break;   // 0x298C38: the driver's stop of the stream voices is not carried (sim/sound_stream_setup.h); the music's stop came before it
    case static_cast<std::uint32_t>(SoundFn::Fn2A0F88): break;    // the clip buffer's allocation: nothing to allocate
    default: {
      char text[96];
      std::snprintf(text, sizeof text, "sound function 0x%X from 0x%X is not one the menus' sound makes", static_cast<unsigned>(function), static_cast<unsigned>(site));
      if (seen_.insert({function, -1}).second) note(text);
      break;
    }
  }
  if (!failureNoted_ && !target.failure().empty()) {
    failureNoted_ = true;
    note("the menus' sound failed and is silent from here: " + target.failure());
  }
  return result;
}

std::int32_t HostMenuServices::sound(Site site, SoundFn fn, std::span<const std::int32_t> args) {
  ++sounds_;
  ++soundsTick_;
  if (target_ != nullptr) return soundOn(*target_, site, static_cast<std::uint32_t>(fn), args);
  // The kind of a call: the function, and for a cue its number (the first argument), so each cue the menus make is named once.
  const std::int32_t cue = (fn == SoundFn::Cue && !args.empty()) ? args[0] : -1;
  if (seen_.insert({static_cast<std::uint32_t>(fn), cue}).second) {
    char text[128];
    if (cue >= 0) std::snprintf(text, sizeof text, "sound not played (the menus' banks are not loaded): cue %d, from 0x%X", cue, static_cast<unsigned>(site));
    else std::snprintf(text, sizeof text, "sound not played (the menus' banks are not loaded): function 0x%X, from 0x%X", static_cast<unsigned>(fn), static_cast<unsigned>(site));
    note(text);
  }
  switch (fn) {
    case SoundFn::MusicStart: track_ = args.empty() ? track_ : args[0]; return 0;
    case SoundFn::MusicStop: track_ = -1; return 0;   // (0x2A1360 is "go": it leaves the track)
    case SoundFn::MusicQuery: return track_;
    case SoundFn::MusicReady: return 1;   // the started track is ready (nothing plays, so nothing is waited for)
    default: return 0;
  }
}

std::uint32_t HostMenuServices::random(Site) {
  ++draws_;
  return random_ != nullptr ? random_->value() : 0;
}

void HostMenuServices::forgetLoaded() {
  if (loaded_.empty() && heaps_.empty()) return;
  heaps_.clear();
  loaded_.clear();
  ++loadedVersion_;
}

std::int32_t HostMenuServices::loader(Site site, LoaderFn fn, std::span<const std::int32_t> args) {
  ++loads_;
  if (fn == LoaderFn::MenusLoad && menusBusy_ > 0) {
    --menusBusy_;
    return 0;
  }
  if (fn == LoaderFn::RaceLoad && raceLoad_) return raceLoad_();
  if (fn == LoaderFn::CardBusy) return 0;   // no card traffic of its own: always ready (the VS car page waits for it at most 0x78 ticks before its model's load, the status report 301)
  if (target_ != nullptr && static_cast<std::uint32_t>(fn) == kVoiceBankLoad && !args.empty()) {   // the status report's voice bank: its groups join the sound's table at the poll that answers done
    if (!target_->bankLoaded(args[0])) note("the sound bank " + std::to_string(args[0]) + " was not given to the menus' sound; its sounds stay silent");
  }
  if (fn == LoaderFn::ResourceLoad && args.size() >= 3) {
    const Heap load{static_cast<std::uint32_t>(args[2]), static_cast<std::uint32_t>(args[0]), static_cast<std::uint32_t>(args[1])};
    // A load into a heap replaces what the heap held, and a load of the same files replaces its earlier one (the order is the order of the loads, the latest last).
    // The load above the VS menu's heap mark leaves the load under it in memory (`useHeapMark`).
    const bool above = heapMark_.count != 0 && load.heap == heapMark_.heap && load.first == heapMark_.aboveFirst && load.count == heapMark_.aboveCount;
    const auto underMark = [&](const Heap& h) { return h.heap == heapMark_.heap && h.first == heapMark_.first && h.count == heapMark_.count; };
    const auto same = [&](const Heap& h) { return (h.heap == load.heap && !(above && underMark(h))) || (h.first == load.first && h.count == load.count); };
    const bool already = !heaps_.empty() && heaps_.back().heap == load.heap && heaps_.back().first == load.first && heaps_.back().count == load.count;
    if (!already) {
      heaps_.erase(std::remove_if(heaps_.begin(), heaps_.end(), same), heaps_.end());
      heaps_.push_back(load);
      std::vector<std::uint32_t> entries;
      for (const Heap& h : heaps_) {
        for (std::uint32_t e = h.first; e < h.first + h.count; ++e) entries.push_back(e);
      }
      if (entries != loaded_) {
        loaded_ = std::move(entries);
        ++loadedVersion_;
      }
    }
  }
  // The loads the screens name as waiting for the 3D scene (ui/menu/scene_load_gates.h): while the gate says Waiting the load answers "not yet" and the game's NOW LOADING goes on; Ready or Unavailable answer.
  const bool modelLoad = fn == LoaderFn::ModelLoad && args.size() >= 4;
  if (carGate_ != nullptr) {
    for (const ui::menu::SceneLoadGate& gate : ui::menu::sceneLoadGates()) {
      if (gate.site != site || gate.fn != fn) continue;
      if (gate.answer == ui::menu::SceneWaitAnswer::Arg3 && !modelLoad) continue;   // (a model load without its index is answered as before: at once)
      const MenuCarGate::State state = gate.gate == ui::menu::SceneGate::Plan ? carGate_->planState()
                                       : modelLoad                           ? carGate_->carState(static_cast<std::uint32_t>(args[3]), static_cast<std::uint32_t>(args[0]))
                                                                             : MenuCarGate::State::Ready;
      if (state == MenuCarGate::State::Waiting) return gate.answer == ui::menu::SceneWaitAnswer::Zero ? 0 : args[3];
    }
  }
  if (modelLoad) return args[3] + 1;   // made at once: one more than the index asked with
  return 1;   // done at once
}

}  // namespace kamata::host
