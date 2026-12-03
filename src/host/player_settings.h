#pragma once
// The player's settings that kamata.ini holds (ours, the portable launch: docs/status/k8/portable-launch.md 2), as values: what a run played by hand takes where the command line gives nothing
// (`parseRaceOptions`), and the files every run uses. How the file reads and what a fresh one says is host/settings_schema.h; the file itself host/settings_file.h.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "host/frame_latency_choice.h"
#include "host/pad_layout.h"
#include "host/rate_choice.h"
#include "host/view_choices.h"
#include "render/frontend/settings.h"

namespace kamata::host {

// The anti-aliasing a setting's or a switch's word names ("taa", "dlaa", "fsr"), none for any other word; and the word of one.
inline std::optional<render::AntiAliasing> antiAliasingNamed(std::string_view word) {
  if (word == "taa") return render::AntiAliasing::Taa;
  if (word == "dlaa") return render::AntiAliasing::Dlaa;
  if (word == "fsr") return render::AntiAliasing::Fsr;
  return std::nullopt;
}
inline const char* antiAliasingName(render::AntiAliasing aa) { return aa == render::AntiAliasing::Dlaa ? "dlaa" : aa == render::AntiAliasing::Fsr ? "fsr" : "taa"; }

// The defaults a run has with no ini and no switch: the one place they are written (`RaceOptions` and `PlayerSettings` both start from them).
inline constexpr unsigned kDefaultThreads = 8;
// kamata.ini's `threads = auto` (owner playtest 9): as many threads as the processor runs at once (`hardware`, std::thread::hardware_concurrency: 0 when it cannot tell, then `kDefaultThreads`), at most
// `kMaxAutomaticThreads` (the load's painting gains little past it, and the menus' and the sound's threads run beside it).
inline constexpr unsigned kAutomaticThreads = 0, kMaxAutomaticThreads = 8;
constexpr unsigned automaticThreads(unsigned hardware) { return hardware == 0 ? kDefaultThreads : (hardware < kMaxAutomaticThreads ? hardware : kMaxAutomaticThreads); }
inline constexpr std::uint32_t kDefaultWindowWidth = 1280, kDefaultWindowHeight = 720;
inline constexpr bool kDefaultVrr = false, kDefaultSound = true, kDefaultRumble = true;

struct PlayerSettings {
  // [game]
  std::string disc;                     // the disc, UTF-8: a folder of its files or a CHD; relative to the ini's folder; empty: not set up yet (the first start asks)
  std::string career = "career.kcar";   // the career file, UTF-8, relative to the ini's folder
  // [display]
  bool fullScreen = true;
  std::uint32_t windowWidth = kDefaultWindowWidth, windowHeight = kDefaultWindowHeight;
  RateChoice rate = kDefaultRate;                 // host/rate_choice.h: the display's refresh, 60 to 1000 a second, or uncapped; as --rate
  bool vrr = kDefaultVrr;
  std::string adapter;                  // empty: the high-performance adapter (Windows' ranking)
  FrameLatencySetting frameLatency = FrameLatencySetting::Auto;   // auto: 2 under Wine or Proton, else 1 (host/frame_latency_choice.h)
  ViewChoices view;                    // what the race's picture shows beyond the game's: cars at their best detail, a longer draw distance (host/view_choices.h)
  // [graphics] (K9: ray tracing and the anti-aliasing; a run nobody plays has them off whatever they say: host/apply_settings.h)
  bool rayShadows = false;
  bool rayReflections = false;
  render::AntiAliasing antiAliasing = render::AntiAliasing::Taa;
  // [sound], [controls], [performance], [log]
  bool sound = kDefaultSound;
  bool rumble = kDefaultRumble;
  PadLayout padLayout = kDefaultPadLayout;   // the gamepads' layout: the game's, or analog pedals on the triggers
  unsigned threads = kAutomaticThreads;   // kAutomaticThreads: `automaticThreads` of this computer's processor (`applyPlayerSettings`)
  bool logFile = true;                 // a run with no terminal writes kamata.log
};

// The section and key the disc is written under by the first start.
inline constexpr std::string_view kDiscSection = "game", kDiscKey = "disc";

}  // namespace kamata::host
