#include "host/settings_menu.h"

#include <algorithm>
#include <string_view>

#include "host/file_bytes.h"
#include "host/ini_document.h"
#include "host/path_text.h"
#include "host/settings_schema.h"

namespace kamata::host {

namespace {

const std::vector<std::string_view> kPageNames = {"Display", "Graphics", "Controls", "Wheel", "FFB", "Buttons", "Other"};
constexpr int kSliderFrom = 10;   // a row with this many values or more is a slider (the draw distance's 17)

// A value's spelling as the ini reads it, so that "on", "1" and "true" are one value: the menu matches the file's text to a row's values by it.
std::string canonical(std::string_view text) {
  const std::string lower = lowerAscii(text);
  if (lower == "true" || lower == "yes" || lower == "on" || lower == "1") return "true";
  if (lower == "false" || lower == "no" || lower == "off" || lower == "0") return "false";
  return lower;
}

int matchingValue(const std::vector<SettingsValue>& values, const std::string& text) {
  const std::string wanted = canonical(text);
  for (std::size_t i = 0; i < values.size(); ++i) {
    if (canonical(values[i].written) == wanted) return static_cast<int>(i);
  }
  return -1;
}

// The `given` field a setting is behind, if any.
bool givenFor(std::string_view name, const GivenOnCommandLine& g) {
  if (name == "display.fullscreen") return g.fullScreen || g.size;
  if (name == "display.window_size") return g.size;
  if (name == "display.rate") return g.rate;
  if (name == "display.vrr") return g.vrr;
  if (name == "display.adapter") return g.adapter;
  if (name == "display.frame_latency") return g.frameLatency;
  if (name == "display.draw_distance") return g.drawDistance;
  if (name == "display.extra_chase_camera") return g.extraChaseCamera;
  if (name == "graphics.ray_shadows") return g.rayShadows;
  if (name == "graphics.ray_reflections") return g.rayReflections;
  if (name == "graphics.texture_filtering") return g.textureFiltering;
  if (name == "graphics.texture_compression") return g.textureCompression;
  if (name == "graphics.lighting") return g.lighting;
  if (name == "graphics.anti_aliasing") return g.antiAliasing || g.temporal;
  if (name == "sound.sound") return g.sound;
  if (name == "controls.rumble") return g.rumble;
  if (name == "controls.pad_layout") return g.padLayout;
  if (name == "performance.threads") return g.threads;
  return false;
}

}  // namespace

std::string settingName(std::string_view section, std::string_view key) { return std::string(section) + "." + std::string(key); }

std::map<std::string, std::string> writtenValuesOf(const IniDocument& doc) {
  std::map<std::string, std::string> out;
  for (const SchemaKey& key : schemaKeys()) out[settingName(key.section, key.key)] = doc.value(key.section, key.key).value_or(std::string(key.defaultValue));
  return out;
}

std::map<std::string, std::string> defaultWrittenValues() {
  std::map<std::string, std::string> out;
  for (const SchemaKey& key : schemaKeys()) out[settingName(key.section, key.key)] = std::string(key.defaultValue);
  return out;
}

std::vector<std::string> settingsGivenOnCommandLine(const GivenOnCommandLine& given) {
  std::vector<std::string> out;
  for (const SchemaKey& key : schemaKeys()) {
    const std::string name = settingName(key.section, key.key);
    if (givenFor(name, given)) out.push_back(name);
  }
  return out;
}

RaceOptions::SettingsMenuSetup settingsMenuSetupOf(const std::filesystem::path& iniFile, bool settingsShown, const GivenOnCommandLine& given) {
  RaceOptions::SettingsMenuSetup setup;
  setup.enabled = true;
  setup.iniFile = narrowPathOf(iniFile).value_or(std::string());   // a path the code page cannot hold: nothing is written (the menu still works)
  setup.firstStart = !settingsShown;
  setup.byCommandLine = settingsGivenOnCommandLine(given);
  setup.written = defaultWrittenValues();
  if (const auto text = readFileText(iniFile); text.ok()) {   // a file that is not there or does not read: the defaults are what the menu shows
    std::vector<IniProblem> problems;
    const IniDocument doc = IniDocument::parse(text.value, problems);
    if (problems.empty()) setup.written = writtenValuesOf(doc);
  }
  return setup;
}

SettingsMenu::SettingsMenu(SettingsMenuInit init) {
  const std::map<std::string, std::string> defaults = defaultWrittenValues();
  for (const SettingsRow& row : settingsRows()) {
    RowState state;
    state.row = &row;
    state.values = settingsValues(row, init.supplied);
    const std::string name = settingName(row.section, row.key);
    const auto written = init.written.find(name);
    state.text = state.initialText = written != init.written.end() ? written->second : defaults.at(name);
    state.chosen = state.initialChosen = state.runChosen = matchingValue(state.values, state.text);
    state.commandLine = std::find(init.byCommandLine.begin(), init.byCommandLine.end(), name) != init.byCommandLine.end();
    state.disabled = row.needsRayQueries && !init.rayQueries;
    rows_.push_back(std::move(state));
  }
}

std::vector<std::size_t> SettingsMenu::rowsOfPage(std::size_t page) const {
  std::vector<std::size_t> out;
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    if (static_cast<std::size_t>(rows_[i].row->page) == page) out.push_back(i);
  }
  return out;
}

void SettingsMenu::home() {
  page_ = 0;
  cursor_ = 0;
  binding_ = -1;
  ++revision_;
}

void SettingsMenu::turnPage(int by) {
  const int pages = static_cast<int>(kPageNames.size());
  page_ = static_cast<std::size_t>((static_cast<int>(page_) + by + pages) % pages);
  cursor_ = 0;
  ++revision_;
}

void SettingsMenu::moveCursor(int by) {
  const int count = static_cast<int>(rowsOfPage(page_).size());
  if (count == 0) return;
  cursor_ = static_cast<std::size_t>((static_cast<int>(cursor_) + by + count) % count);
  ++revision_;
}

SettingsMenu::Step SettingsMenu::change(std::size_t row, int by, bool wrap) {
  RowState& state = rows_[row];
  const int count = static_cast<int>(state.values.size());
  if (state.disabled || count < 2) return {};
  int next = state.chosen < 0 ? (by > 0 ? 0 : count - 1) : state.chosen + by;
  if (wrap) next = (next + count) % count;
  next = std::clamp(next, 0, count - 1);
  if (next == state.chosen) return {};
  state.chosen = next;
  state.text = state.values[static_cast<std::size_t>(next)].written;
  ++revision_;
  return {Action::Changed, row};
}

SettingsMenu::Step SettingsMenu::press(OverlayKey key) {
  if (binding_ >= 0) {   // waiting for a wheel button: Back or Select cancels, the other keys are not the game's
    if (key == OverlayKey::Back || key == OverlayKey::Select) {
      binding_ = -1;
      ++revision_;
    }
    return {};
  }
  switch (key) {
    case OverlayKey::Select:
    case OverlayKey::Back: return {Action::Close, 0};
    case OverlayKey::Up: moveCursor(-1); return {};
    case OverlayKey::Down: moveCursor(1); return {};
    case OverlayKey::PagePrevious: turnPage(-1); return {};
    case OverlayKey::PageNext: turnPage(1); return {};
    default: break;
  }
  const std::vector<std::size_t> onPage = rowsOfPage(page_);
  if (cursor_ >= onPage.size()) return {};
  const std::size_t row = onPage[cursor_];
  if (key == OverlayKey::Confirm && rows_[row].row->bindable) {   // Confirm starts the wait for a wheel button
    binding_ = static_cast<int>(row);
    ++revision_;
    return {};
  }
  if (key == OverlayKey::Left) return change(row, -1, false);
  if (key == OverlayKey::Right) return change(row, 1, false);
  return change(row, 1, true);   // Confirm: the next value, from the last to the first
}

SettingsMenu::Step SettingsMenu::bindWheelButton(int index) {
  if (binding_ < 0 || index < 0) return {};
  RowState& state = rows_[static_cast<std::size_t>(binding_)];
  const std::size_t row = static_cast<std::size_t>(binding_);
  binding_ = -1;
  const std::string written = std::to_string(index);
  for (std::size_t i = 0; i < state.values.size(); ++i) {
    if (state.values[i].written != written) continue;
    if (static_cast<int>(i) != state.chosen) {
      state.chosen = static_cast<int>(i);
      state.text = written;
      ++revision_;
      return {Action::Changed, row};
    }
    break;
  }
  ++revision_;   // the same button as before, or a number the row does not offer: the wait ends, nothing changed
  return {};
}

ui::pc_settings::PageRow SettingsMenu::pageRow(const RowState& state) const {
  ui::pc_settings::PageRow out;
  out.label = std::string(state.row->label);
  for (const SettingsValue& value : state.values) out.choices.push_back(value.label);
  out.chosen = state.chosen;
  out.custom = state.text;
  out.slider = state.row->kind == SettingsValueKind::Range && static_cast<int>(state.values.size()) >= kSliderFrom;
  out.greyed = state.disabled;
  if (state.commandLine) out.note = "set by the command line";
  else if (state.chosen != state.runChosen) out.note = "after restart";
  return out;
}

ui::pc_settings::PageView SettingsMenu::view() const {
  ui::pc_settings::PageView out;
  out.title = "PC SETTINGS";
  for (const std::string_view name : kPageNames) out.tabs.emplace_back(name);
  out.tab = static_cast<int>(page_);
  const std::vector<std::size_t> onPage = rowsOfPage(page_);
  for (const std::size_t row : onPage) out.rows.push_back(pageRow(rows_[row]));
  out.selected = static_cast<int>(cursor_);
  if (cursor_ < onPage.size()) {
    const RowState& selected = rows_[onPage[cursor_]];
    out.info = selected.disabled ? "This graphics card has no ray queries, so this cannot be turned on." : std::string(selected.row->description);
  }
  if (binding_ >= 0) {
    for (std::size_t i = 0; i < onPage.size(); ++i) {
      if (onPage[i] != static_cast<std::size_t>(binding_)) continue;
      out.rows[i].note = "press a button";
      out.selected = static_cast<int>(i);
      break;
    }
    out.info = "Press the wheel button for this action. Back cancels.";
  }
  return out;
}

std::vector<SettingWrite> SettingsMenu::changes() const {
  std::vector<SettingWrite> out;
  for (const RowState& state : rows_) {
    if (state.chosen == state.initialChosen) continue;
    out.push_back({std::string(state.row->section), std::string(state.row->key), state.text});
  }
  return out;
}

void SettingsMenu::commit() {
  for (RowState& state : rows_) {
    state.initialChosen = state.chosen;
    state.initialText = state.text;
  }
  ++revision_;
}

}  // namespace kamata::host
