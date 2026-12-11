#pragma once
// The player's settings (kamata.ini) over the command line's options: one step after the parse (ours, the portable launch: docs/status/k8/portable-launch.md 2). In a run played by hand, each
// setting fills the option the command line did not give; a run nobody plays (--hidden, --headless, --deterministic or --shot, --expect) keeps the command line and the built-in defaults alone, so a
// test never depends on an ini and the parser's refusals never meet an ini value. Every such option has a switch each way (--sound and --no-sound, --vrr and --no-vrr, --rate 0, --adapter ""), so the
// command line always wins; the ini's files (career, log_file) are not options of a run.
#include "host/graphics_choice.h"
#include "host/options.h"
#include "host/player_settings.h"

namespace kamata::host {

// `vendorUpscalers` false (the Mac: no DLAA or FSR in the build): an ini `anti_aliasing` of dlaa or fsr means taa. The command line is left as it is: a run asked for dlaa or fsr there draws TAA and logs why (the backend's upscaler() is null).
void applyPlayerSettings(RaceOptions& options, const PlayerSettings& settings, const GivenOnCommandLine& given, bool vendorUpscalers = true);

// The ray tracing options of K9 (shadows and reflections) into the settings the frames are drawn with. The one place they are carried for the race and the cinematic (the menu turntable painters, host/live/menu_scene_painter.cpp, and kamatatool keep default Settings on purpose: off); `applyPlayerSettings` leaves the ini's values out of a run that is not played by hand.
void carryGraphicsChoices(const RaceOptions& options, render::Settings& settings);
// The anti-aliasing a run draws with, passed to the recorder and the cinematic directly (it is not a render setting): the chosen one where `RaceOptions::vendorAntiAliasingAllowed`, the own TAA in every other run.
render::AntiAliasing carriedAntiAliasing(const RaceOptions& options);
// A graphics choice changed from the settings menu, into the options the player's next races are loaded with (`PlayerStage::useGraphicsChoice`); `carryGraphicsChoices` then carries it into that race's settings.
void useGraphicsChoice(RaceOptions& options, GraphicsChoice which, bool on);

}  // namespace kamata::host
