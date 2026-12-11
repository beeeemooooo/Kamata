#include "host/settings_apply.h"

#include <optional>
#include <string_view>
#include <utility>

#include "host/player_settings.h"
#include "host/settings_schema.h"

namespace kamata::host {

namespace {

// The result of a live call: `Now` when it worked, else the restart and why.
Applied outcomeOf(const core::Status& status, std::string& report) {
  if (status.ok()) return Applied::Now;
  report = status.error;
  return Applied::AfterRestart;
}

// The graphics choice a setting is, with its value read into `value`; none for a setting that is not one.
std::optional<std::pair<GraphicsChoice, bool>> graphicsChoiceOf(std::string_view name, const PlayerSettings& value) {
  if (name == "graphics.texture_filtering") return std::pair{GraphicsChoice::TextureFiltering, value.textureFiltering};
  if (name == "graphics.texture_compression") return std::pair{GraphicsChoice::TextureCompression, value.textureCompression};
  if (name == "graphics.ray_shadows") return std::pair{GraphicsChoice::RayShadows, value.rayShadows};
  if (name == "graphics.ray_reflections") return std::pair{GraphicsChoice::RayReflections, value.rayReflections};
  if (name == "graphics.lighting") return std::pair{GraphicsChoice::Lighting, value.lighting == render::Lighting::Rt};
  return std::nullopt;
}

// The live call of a setting whose value has been read into `value`; `Applied::AfterRestart` with an empty report for a setting that has none.
Applied callFor(LiveSettings& live, std::string_view name, const PlayerSettings& value, RunPacing& pacing, std::string& report) {
  if (name == "display.fullscreen") return outcomeOf(live.setFullScreen(value.fullScreen), report);
  if (name == "display.window_size") return outcomeOf(live.setWindowSize(value.windowWidth, value.windowHeight), report);
  if (name == "display.fullscreen_resolution") {
    report = live.setFullScreenMode(value.fullScreenMode);
    return Applied::Now;
  }
  if (name == "controls.pad_layout") return outcomeOf(live.setPadLayout(value.padLayout), report);
  if (name == "controls.rumble") return outcomeOf(live.setRumble(value.rumble), report);
  if (name == "display.extra_chase_camera") return outcomeOf(live.setExtraChaseCamera(value.extraChaseCamera), report);   // in force for the next race
  if (const std::optional<std::pair<GraphicsChoice, bool>> choice = graphicsChoiceOf(name, value)) {   // made when a race is loaded: in force for the next race
    const auto [which, on] = *choice;
    const Applied applied = outcomeOf(live.setGraphicsChoice(which, on), report);
    if (applied == Applied::Now) report = "from the next race";   // (a device without ray queries still falls back at that load, with a line)
    return applied;
  }
  if (name == "display.rate") {
    if (value.rate.isUncapped()) {
      report = "uncapped takes a restart";
      return Applied::AfterRestart;
    }
    const Applied applied = outcomeOf(live.setPacing(value.rate, pacing.variableRefresh), report);
    if (applied == Applied::Now) pacing.rate = value.rate;
    return applied;
  }
  static constexpr std::string_view kWheelButtons[] = {"controls.wheel_button_start", "controls.wheel_button_confirm", "controls.wheel_button_back", "controls.wheel_button_gear_down",
                                                       "controls.wheel_button_gear_up", "controls.wheel_button_view", "controls.wheel_button_look_back", "controls.wheel_button_square",
                                                       "controls.wheel_button_circle"};
  for (std::size_t place = 0; place < 9; ++place)
    if (name == kWheelButtons[place]) return outcomeOf(live.setWheelButton(place, value.wheelButtons[place]), report);
  return Applied::AfterRestart;   // VRR and the rest: a restart
}

}  // namespace

Applied applyChange(LiveSettings* live, const SettingsRow& row, const std::string& written, bool setByCommandLine, RunPacing& pacing, std::string& report) {
  const std::string name = settingName(row.section, row.key);
  report.clear();
  if (live == nullptr) return Applied::AfterRestart;
  if (setByCommandLine) {
    report = "a command-line switch sets it for this run";
    return Applied::AfterRestart;
  }
  PlayerSettings value;
  std::string why;
  if (!readSettingValue(row.section, row.key, written, value, why)) {   // (a value the row offers always reads: `rowProblems` checks it)
    report = why;
    return Applied::AfterRestart;
  }
  return callFor(*live, name, value, pacing, report);
}

}  // namespace kamata::host
