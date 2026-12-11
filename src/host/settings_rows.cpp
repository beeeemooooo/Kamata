#include "host/settings_rows.h"

#include <algorithm>

#include "host/player_settings.h"
#include "host/settings_schema.h"

namespace kamata::host {

namespace {

using Page = SettingsPage;

std::vector<SettingsValue> onOff(const char* on, const char* off, bool trueFalse) {
  return trueFalse ? std::vector<SettingsValue>{{"true", on}, {"false", off}} : std::vector<SettingsValue>{{"on", on}, {"off", off}};
}

SettingsRow listRow(Page page, std::string_view section, std::string_view key, std::string_view label, std::string_view description, std::vector<SettingsValue> values, SettingWhen when) {
  SettingsRow row;
  row.page = page;
  row.section = section;
  row.key = key;
  row.label = label;
  row.description = description;
  row.values = std::move(values);
  row.when = when;
  return row;
}

SettingsRow suppliedRow(Page page, std::string_view section, std::string_view key, std::string_view label, std::string_view description, SettingsSupplier supplier, SettingWhen when) {
  SettingsRow row = listRow(page, section, key, label, description, {}, when);
  row.kind = SettingsValueKind::Supplied;
  row.supplier = supplier;
  return row;
}

SettingsRow rangeRow(Page page, std::string_view section, std::string_view key, std::string_view label, std::string_view description, unsigned lowest, unsigned highest, std::string_view lowestLabel,
                     std::string_view automaticWord, SettingWhen when) {
  SettingsRow row = listRow(page, section, key, label, description, {}, when);
  row.kind = SettingsValueKind::Range;
  row.lowest = lowest;
  row.highest = highest;
  row.lowestLabel = lowestLabel;
  row.automaticWord = automaticWord;
  return row;
}

// A wheel-button row: a number 0..127 with `none`, whose Confirm waits for a press of the wheel's button and binds it.
SettingsRow bindRow(std::string_view key, std::string_view label, std::string_view description) {
  SettingsRow row = rangeRow(Page::WheelButtons, "controls", key, label, description, 0, 127, {}, "none", SettingWhen::Now);
  row.bindable = true;
  return row;
}

// The force feedback page (the ini's [ffb] keys).
void addFfbRows(std::vector<SettingsRow>& rows) {
  rows.push_back(listRow(Page::Ffb, "ffb", "preset", "Preset", "Custom uses the values below. A named preset sets all of them as a starting point.",
                         {{"custom", "Custom"}, {"direct-drive", "Direct-drive"}, {"direct-drive-soft", "Direct-drive soft"}, {"direct-drive-firm", "Direct-drive firm"}},
                         SettingWhen::Restart));
  rows.push_back(listRow(Page::Ffb, "ffb", "enabled", "Force feedback", "Whether the wheel's haptic device is opened and driven.", onOff("On", "Off", true), SettingWhen::Restart));
  rows.push_back(listRow(Page::Ffb, "ffb", "direction", "Direction", "Auto measures it with two gentle pushes (hands off). Flip it if the wheel pulls away from centre.",
                         {{"auto", "Auto"}, {"normal", "Normal"}, {"inverted", "Inverted"}}, SettingWhen::Restart));
  rows.push_back(listRow(Page::Ffb, "ffb", "log", "Diagnostic log", "On: writes kamata_ffb.log for a force feedback report (the wheel, its driver's quirks, a trace).",
                         onOff("On", "Off", true), SettingWhen::Restart));
  rows.push_back(listRow(Page::Ffb, "ffb", "gain", "Gain", "The master trim over every component.",
                         {{"0", "0"}, {"0.1", "0.1"}, {"0.2", "0.2"}, {"0.3", "0.3"}, {"0.35", "0.35"}, {"0.4", "0.4"}, {"0.5", "0.5"}, {"0.6", "0.6"}, {"0.7", "0.7"}, {"0.8", "0.8"}, {"0.9", "0.9"}, {"1", "1"}},
                         SettingWhen::Restart));
  rows.push_back(listRow(Page::Ffb, "ffb", "device_peak_torque_nm", "Wheel peak (Nm)", "What full authority produces at the rim. Measure it; the R5 is sold as 5.5 Nm peak.",
                         {{"2.5", "2.5"}, {"4.0", "4.0"}, {"5.0", "5.0"}, {"5.5", "5.5"}, {"6.0", "6.0"}, {"8.0", "8.0"}, {"9.0", "9.0"}, {"10.0", "10.0"}, {"11.0", "11.0"},
                          {"12.0", "12.0"}, {"15.0", "15.0"}, {"17.0", "17.0"}, {"20.0", "20.0"}, {"21.0", "21.0"}, {"25.0", "25.0"}, {"27.0", "27.0"}, {"32.0", "32.0"}}, SettingWhen::Restart));
  rows.push_back(listRow(Page::Ffb, "ffb", "max_torque_nm", "Max torque (Nm)", "The constant force's cap at the rim. 5.0 lets a 5 Nm base use all of it; 3.5 is a gentler first run.",
                         {{"1.0", "1.0"}, {"2.0", "2.0"}, {"2.5", "2.5"}, {"3.0", "3.0"}, {"3.2", "3.2"}, {"3.5", "3.5"}, {"4.0", "4.0"}, {"5.0", "5.0"}, {"6.0", "6.0"},
                          {"8.0", "8.0"}, {"10.0", "10.0"}, {"12.0", "12.0"}, {"15.0", "15.0"}, {"20.0", "20.0"}, {"25.0", "25.0"}, {"32.0", "32.0"}},
                         SettingWhen::Restart));
  rows.push_back(rangeRow(Page::Ffb, "ffb", "sat", "Aligning torque", "The front tyres' self-aligning torque, percent: 100 is the model's own.", 0, 200, {}, {}, SettingWhen::Restart));
  rows.push_back(rangeRow(Page::Ffb, "ffb", "damping", "Damping", "Damping against the rate the wheel turns at, percent.", 0, 200, {}, {}, SettingWhen::Restart));
  rows.push_back(rangeRow(Page::Ffb, "ffb", "spring", "Centring spring", "A centring spring on the wheel, strongest at low speed and fading at speed, percent.", 0, 200, {}, {}, SettingWhen::Restart));
  rows.push_back(rangeRow(Page::Ffb, "ffb", "texture", "Road texture", "The road and kerb rattle, percent.", 0, 200, {}, {}, SettingWhen::Restart));
  rows.push_back(rangeRow(Page::Ffb, "ffb", "impact", "Impacts", "What a wall, car or hard kerb does, percent.", 0, 200, {}, {}, SettingWhen::Restart));
  rows.push_back(rangeRow(Page::Ffb, "ffb", "landing", "Landings", "What a hard landing after a jump or a crest does, percent.", 0, 200, {}, {}, SettingWhen::Restart));
}

std::vector<SettingsRow> makeRows() {
  std::vector<SettingsRow> rows;
  // Display
  rows.push_back(listRow(Page::Display, "display", "fullscreen", "Screen", "Full screen covers the display; Window is a window of the size below.", {{"true", "Full screen"}, {"false", "Window"}}, SettingWhen::Now));
  SettingsRow resolution = suppliedRow(Page::Display, "display", "fullscreen_resolution", "Resolution",
                                       "The display's resolution while the game is full screen. Desktop keeps the desktop's own.", SettingsSupplier::FullScreenModes, SettingWhen::Restart);
  resolution.madeNowBy = LiveCapability::FullScreenMode;
  rows.push_back(std::move(resolution));
  rows.push_back(listRow(Page::Display, "display", "window_size", "Window size", "The size of the window when the game is not full screen.",
                         {{"1280x720", "1280x720"}, {"1600x900", "1600x900"}, {"1920x1080", "1920x1080"}, {"2560x1440", "2560x1440"}, {"3840x2160", "3840x2160"}}, SettingWhen::Now));
  SettingsRow rate = listRow(Page::Display, "display", "rate", "Refresh", "Pictures a second. Follow display uses the display's refresh; Uncapped draws as fast as the computer goes and may tear.",
                             {{"0", "Follow display"}, {"60", "60"}, {"90", "90"}, {"120", "120"}, {"144", "144"}, {"165", "165"}, {"240", "240"}, {"uncapped", "Uncapped"}}, SettingWhen::Restart);
  rate.madeNowBy = LiveCapability::DisplayPacing;
  rows.push_back(std::move(rate));
  SettingsRow vrr = listRow(Page::Display, "display", "vrr", "VRR", "For a G-Sync or FreeSync display: pictures come as fast as the computer draws them, below the display's top rate.", onOff("On", "Off", true), SettingWhen::Restart);
  vrr.madeNowBy = LiveCapability::DisplayPacing;
  rows.push_back(std::move(vrr));
  rows.push_back(listRow(Page::Display, "display", "frame_latency", "Frame latency", "How many pictures the computer may prepare ahead. Auto picks 2 on the Steam Deck and on the Mac, and 1 on Windows.",
                         {{"auto", "Auto"}, {"1", "1"}, {"2", "2"}}, SettingWhen::Restart));
  rows.push_back(rangeRow(Page::Display, "display", "draw_distance", "Draw distance", "How far the course is drawn. 0 is the game's own; more sections show buildings and trees sooner and cost more time.", 0, 16, "Game's", {},
                          SettingWhen::NextRace));
  rows.push_back(listRow(Page::Display, "display", "extra_chase_camera", "Far chase camera", "On adds a chase camera from farther back to the view button: car, chase, far chase, car.", onOff("On", "Off", true),
                         SettingWhen::NextRace));
  // Graphics
  rows.push_back(listRow(Page::Graphics, "graphics", "anti_aliasing", "Anti-aliasing", "Off is the sharpest, with jagged edges. TAA is Kamata's own. DLAA needs an NVIDIA RTX card; FSR runs on any card.", {{"off", "Off"}, {"taa", "TAA"}, {"dlaa", "DLAA", true}, {"fsr", "FSR"}},
                         SettingWhen::Restart));
  rows.push_back(listRow(Page::Graphics, "graphics", "texture_filtering", "Texture filtering", "On sharpens the course's textures at a distance (16x anisotropic filtering, full mipmaps). Off is the game's own filtering.", onOff("On", "Off", false),
                         SettingWhen::NextRace));
  rows.push_back(listRow(Page::Graphics, "graphics", "texture_compression", "Texture compression", "On holds the textures compressed, using about half the video memory; each load takes about a second longer. Off keeps them as they are.",
                         onOff("On", "Off", false), SettingWhen::NextRace));
  SettingsRow lighting = listRow(Page::Graphics, "graphics", "lighting", "Lighting", "Original is the game's own lighting. Ray traced is a new look and needs a graphics card with ray queries.", {{"game", "Original"}, {"rt", "Ray traced"}},
                                 SettingWhen::NextRace);
  lighting.needsRayQueries = true;
  rows.push_back(std::move(lighting));
  SettingsRow shadows = listRow(Page::Graphics, "graphics", "ray_shadows", "Ray-traced shadows", "Ray-traced sun shadows. Needs a graphics card with ray queries.", onOff("On", "Off", false), SettingWhen::NextRace);
  shadows.needsRayQueries = true;
  rows.push_back(std::move(shadows));
  SettingsRow reflections = listRow(Page::Graphics, "graphics", "ray_reflections", "Ray-traced reflections", "Ray-traced reflections on the cars and the scenery. Needs a graphics card with ray queries.", onOff("On", "Off", false),
                                    SettingWhen::NextRace);
  reflections.needsRayQueries = true;
  rows.push_back(std::move(reflections));
  rows.push_back(suppliedRow(Page::Graphics, "display", "adapter", "Graphics card", "The graphics card Kamata draws with. Automatic picks the best one that can run it.", SettingsSupplier::Adapters, SettingWhen::Restart));
  // Controls
  SettingsRow rumble = listRow(Page::Controls, "controls", "rumble", "Rumble", "Whether the controller vibrates.", onOff("On", "Off", true), SettingWhen::NextRace);
  rumble.madeNowBy = LiveCapability::RumbleSwitch;
  rows.push_back(std::move(rumble));
  rows.push_back(listRow(Page::Controls, "controls", "pad_layout", "Pad layout", "Game is the game's own pad layout. Analog puts the pedals on the triggers and the look back on Circle.", {{"game", "Game"}, {"analog", "Analog"}},
                         SettingWhen::Now));
  // Wheel (the ini's [controls] keys; the calibration values are file-only)
  rows.push_back(listRow(Page::Wheel, "controls", "wheel", "Wheel", "Whether a steering wheel is the player's steering and pedals.", onOff("On", "Off", true), SettingWhen::Restart));
  rows.push_back(listRow(Page::Wheel, "controls", "wheel_axis", "Steering axis", "The joystick axis that is the steering column (0 on the Moza R5).", {{"0", "0"}, {"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"5", "5"}, {"6", "6"}, {"7", "7"}},
                         SettingWhen::Restart));
  rows.push_back(listRow(Page::Wheel, "controls", "wheel_invert", "Steer invert", "On: right is left on the steering axis.", onOff("On", "Off", true), SettingWhen::Restart));
  rows.push_back(listRow(Page::Wheel, "controls", "wheel_range", "Wheel range",
                         "How much of the wheel's travel turns the car. A whole turn (1.0) is the axis; less makes the arcade steering twitchier.",
                         {{"0.5", "Half"}, {"0.6", "0.6"}, {"0.7", "0.7"}, {"0.8", "0.8"}, {"0.9", "0.9"}, {"1.0", "Full"}}, SettingWhen::Restart));
  rows.push_back(listRow(Page::Wheel, "controls", "pedals_on_wheel", "Pedals on base", "On: the throttle and brake axes are on the wheel base; Off: a separate pedal box is looked for.",
                         onOff("On", "Off", true), SettingWhen::Restart));
  rows.push_back(listRow(Page::Wheel, "controls", "throttle_axis", "Throttle axis", "The throttle axis on the pedal box (or the base). The probe's --watch prints the axis that moves.",
                         {{"0", "0"}, {"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"5", "5"}, {"6", "6"}, {"7", "7"}}, SettingWhen::Restart));
  rows.push_back(listRow(Page::Wheel, "controls", "brake_axis", "Brake axis", "The brake axis on the pedal box (or the base).",
                         {{"0", "0"}, {"1", "1"}, {"2", "2"}, {"3", "3"}, {"4", "4"}, {"5", "5"}, {"6", "6"}, {"7", "7"}}, SettingWhen::Restart));
  rows.push_back(listRow(Page::Wheel, "controls", "throttle_invert", "Throttle invert", "On: the throttle axis is the other way round.", onOff("On", "Off", true), SettingWhen::Restart));
  rows.push_back(listRow(Page::Wheel, "controls", "brake_invert", "Brake invert", "On: the brake axis is the other way round.", onOff("On", "Off", true), SettingWhen::Restart));
  addFfbRows(rows);
  // Buttons (the wheel's joystick buttons bound to the game's actions)
  rows.push_back(bindRow("wheel_button_start", "Start", "Confirm, then press the wheel button for Start/pause. Back cancels."));
  rows.push_back(bindRow("wheel_button_confirm", "Confirm", "Confirm, then press the wheel button for Confirm (the menus' Cross)."));
  rows.push_back(bindRow("wheel_button_back", "Back", "Confirm, then press the wheel button for Back/cancel (the menus' Triangle)."));
  rows.push_back(bindRow("wheel_button_gear_down", "Gear down", "Confirm, then press the wheel button or paddle for gear down (L1)."));
  rows.push_back(bindRow("wheel_button_gear_up", "Gear up", "Confirm, then press the wheel button or paddle for gear up (R1)."));
  rows.push_back(bindRow("wheel_button_view", "View", "Confirm, then press the wheel button for the race's view (Triangle)."));
  rows.push_back(bindRow("wheel_button_look_back", "Look back", "Confirm, then press the wheel button for look back (L2)."));
  rows.push_back(bindRow("wheel_button_square", "Square", "Confirm, then press the wheel button for Square (the menus' Square)."));
  rows.push_back(bindRow("wheel_button_circle", "Circle", "Confirm, then press the wheel button for Circle (the menus' Circle)."));
  // Other
  rows.push_back(listRow(Page::Other, "sound", "sound", "Sound", "Whether Kamata opens a sound device.", onOff("On", "Off", true), SettingWhen::Restart));
  rows.push_back(rangeRow(Page::Other, "performance", "threads", "Load threads", "The threads that load a race and the menus. Auto uses the processor's own count, at most 8.", 1, 8, {}, "auto", SettingWhen::NextLoad));
  rows.push_back(listRow(Page::Other, "log", "log_file", "Log file", "Whether Kamata writes what it says to kamata.log beside the settings file.", onOff("On", "Off", true), SettingWhen::Restart));
  return rows;
}

// A name that the ini keeps exactly as written: nothing the file's reader trims or takes for a comment.
bool keptByIni(const std::string& name) {
  if (name.empty() || name.front() == ' ' || name.front() == '\t' || name.back() == ' ' || name.back() == '\t') return false;
  for (std::size_t i = 0; i < name.size(); ++i) {
    const char c = name[i];
    if (c == '\r' || c == '\n') return false;
    if ((c == ';' || c == '#') && i > 0 && (name[i - 1] == ' ' || name[i - 1] == '\t')) return false;
  }
  return true;
}

std::vector<SettingsValue> rangeValues(const SettingsRow& row) {
  std::vector<SettingsValue> out;
  if (!row.automaticWord.empty()) out.push_back({std::string(row.automaticWord), std::string(row.automaticWord)});
  for (unsigned n = row.lowest; n <= row.highest; ++n) {
    const std::string digits = std::to_string(n);
    out.push_back({digits, n == row.lowest && !row.lowestLabel.empty() ? std::string(row.lowestLabel) : digits});
  }
  return out;
}

}  // namespace

const std::vector<SettingsRow>& settingsRows() {
  static const std::vector<SettingsRow> rows = makeRows();
  return rows;
}

std::vector<SettingsValue> settingsValues(const SettingsRow& row, const SuppliedValues& supplied) {
  if (row.kind == SettingsValueKind::List) {
    if (!supplied.tearing && (row.key == "vrr" || row.key == "rate")) {   // no tearing presents: no variable refresh, no uncapped
      std::vector<SettingsValue> kept;
      for (const SettingsValue& value : row.values) {
        if (value.written != "true" && value.written != "uncapped") kept.push_back(value);
      }
      return kept;
    }
    if (supplied.vendorUpscalers || row.key != "anti_aliasing") return row.values;
    std::vector<SettingsValue> kept;   // no vendor upscaler in this build: the row keeps the own ones
    for (const SettingsValue& value : row.values) {
      if (value.written != "dlaa" && value.written != "fsr") kept.push_back(value);
    }
    return kept;
  }
  if (row.kind == SettingsValueKind::Range) return rangeValues(row);
  std::vector<SettingsValue> out;
  if (row.supplier == SettingsSupplier::FullScreenModes) {
    out.push_back({"desktop", "Desktop"});
    for (const auto& [width, height] : supplied.fullScreenModes) {
      const std::string size = std::to_string(width) + "x" + std::to_string(height);
      out.push_back({size, size});
    }
  } else if (row.supplier == SettingsSupplier::Adapters) {
    out.push_back({"", "Automatic"});
    for (std::size_t i = 0; i < supplied.adapterNames.size(); ++i) {
      const std::string& name = supplied.adapterNames[i];
      out.push_back({keptByIni(name) ? name : std::to_string(i), name});   // a name the file could not keep is written as the adapter's number, which the setting also takes
    }
  }
  return out;
}

SettingWhen effectiveWhen(const SettingsRow& row, const LiveCapabilities& live) {
  const bool made = (row.madeNowBy == LiveCapability::FullScreenMode && live.fullScreenMode) || (row.madeNowBy == LiveCapability::DisplayPacing && live.displayPacing) ||
                    (row.madeNowBy == LiveCapability::RumbleSwitch && live.rumbleSwitch);
  return made ? SettingWhen::Now : row.when;
}

const std::vector<FileOnlyKey>& fileOnlySettings() {
  static const std::vector<FileOnlyKey> keys = {{"game", "disc"},
                                                {"game", "career"},
                                                {"kamata", "settings_shown"},
                                                {"kamata", "check_updates"},
                                                {"kamata", "update_notified"},
                                                // The wheel's device names and calibration, and the engine's subtle
                                                // sine: typed in the ini, not worth a row on the page.
                                                {"controls", "wheel_device"},
                                                {"controls", "pedal_device"},
                                                {"controls", "wheel_linearity"},
                                                {"controls", "wheel_deadzone"},
                                                {"controls", "clutch_axis"},
                                                {"controls", "wheel_min"},
                                                {"controls", "wheel_max"},
                                                {"controls", "wheel_centre"},
                                                {"controls", "throttle_min"},
                                                {"controls", "throttle_max"},
                                                {"controls", "brake_min"},
                                                {"controls", "brake_max"},
                                                {"ffb", "engine"},
                                                {"ffb", "understeer"},
                                                {"ffb", "friction"},
                                                // The SAT's sign and the base's lock: set once, then left alone.
                                                {"ffb", "sat_invert"},
                                                {"ffb", "wheel_rotation_degrees"},
                                                {"ffb", "wheel_profile"}};
  return keys;
}

std::vector<std::string> rowProblems() {
  std::vector<std::string> problems;
  const std::vector<SchemaKey> schema = schemaKeys();
  const auto schemaKey = [&](std::string_view section, std::string_view key) -> const SchemaKey* {
    for (const SchemaKey& k : schema) {
      if (k.section == section && k.key == key) return &k;
    }
    return nullptr;
  };
  const auto named = [](std::string_view section, std::string_view key) { return "[" + std::string(section) + "] " + std::string(key); };
  for (const SchemaKey& k : schema) {
    const bool inRows = std::any_of(settingsRows().begin(), settingsRows().end(), [&](const SettingsRow& r) { return r.section == k.section && r.key == k.key; });
    const bool fileOnly = std::any_of(fileOnlySettings().begin(), fileOnlySettings().end(), [&](const FileOnlyKey& f) { return f.section == k.section && f.key == k.key; });
    if (!inRows && !fileOnly) problems.push_back(named(k.section, k.key) + " has no row and is not file-only");
    if (inRows && fileOnly) problems.push_back(named(k.section, k.key) + " has a row and is file-only");
  }
  for (const FileOnlyKey& f : fileOnlySettings()) {
    if (schemaKey(f.section, f.key) == nullptr) problems.push_back("file-only " + named(f.section, f.key) + " is not in the schema");
  }
  // Samples of what the machine supplies, so that the supplied rows are checked too.
  const SuppliedValues sample{{{1920, 1080}, {2560, 1440}}, {"Sample Graphics Card 5070", "Name ; with a comment mark", " padded "}};
  for (const SettingsRow& row : settingsRows()) {
    const SchemaKey* key = schemaKey(row.section, row.key);
    if (key == nullptr) {
      problems.push_back("row " + std::string(row.label) + ": " + named(row.section, row.key) + " is not in the schema");
      continue;
    }
    const std::vector<SettingsValue> values = settingsValues(row, sample);
    bool hasDefault = false;
    for (std::size_t i = 0; i < values.size(); ++i) {
      PlayerSettings into;
      std::string why;
      if (!readSettingValue(row.section, row.key, values[i].written, into, why)) problems.push_back("row " + std::string(row.label) + ": value \"" + values[i].written + "\" does not read (" + why + ")");
      hasDefault = hasDefault || values[i].written == key->defaultValue;
      for (std::size_t j = i + 1; j < values.size(); ++j) {
        if (values[j].written == values[i].written) problems.push_back("row " + std::string(row.label) + ": value \"" + values[i].written + "\" is listed twice");
      }
    }
    if (!hasDefault) problems.push_back("row " + std::string(row.label) + ": the schema's default \"" + std::string(key->defaultValue) + "\" is not among its values");
    if (values.empty()) problems.push_back("row " + std::string(row.label) + " offers no values");
  }
  return problems;
}

}  // namespace kamata::host
