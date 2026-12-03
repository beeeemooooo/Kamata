#include "host/settings_schema.h"

#include <cstdlib>
#include <string_view>

#include "host/rate_choice.h"

namespace kamata::host {

namespace {

bool readBool(const std::string& text, bool& out) {
  const std::string v = lowerAscii(text);
  if (v == "true" || v == "1" || v == "yes" || v == "on") out = true;
  else if (v == "false" || v == "0" || v == "no" || v == "off") out = false;
  else return false;
  return true;
}

bool readCount(const std::string& text, std::uint64_t& out) {
  char* end = nullptr;
  const unsigned long long v = std::strtoull(text.c_str(), &end, 10);
  if (text.empty() || text[0] == '-' || end != text.c_str() + text.size()) return false;
  out = v;
  return true;
}

// One key: where it lives, how its value reads into the settings (false with `why` set: it does not), and the lines a fresh file shows for it.
struct Key {
  std::string_view section, key;
  bool (*read)(const std::string&, PlayerSettings&, std::string&);
  std::string_view comment;        // the comment lines above it (each starts with "; ")
  std::string_view defaultValue;   // as written in a fresh file
};

const std::vector<Key>& keys() {
  static const std::vector<Key> table = {
      {"game", "disc", [](const std::string& v, PlayerSettings& s, std::string&) { s.disc = v; return true; },
       "; The game's files: a folder of your disc's files or a CHD. Empty: not set up yet; the first start asks for your\n"
       "; Ridge Racer V (USA) CHD, unpacks it into the folder \"disc\" beside kamata.exe and writes disc = disc here.\n"
       "; A relative path is from this file's folder. KAMATA_DISC_FOLDER, KAMATA_DISC_CHD and --disc win over it.",
       ""},
      {"game", "career", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "the career file needs a name"; s.career = v; return !v.empty(); },
       "; Your career (the saves), relative to this file's folder unless a full path is given.", "career.kcar"},
      {"display", "fullscreen", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "fullscreen is true or false"; return readBool(v, s.fullScreen); },
       "; true: the game covers the display (borderless); false: a window of window_size. Alt+Enter or F11 switches while it runs.\n"
       "; --fullscreen, --windowed and --size win over it.",
       "true"},
      {"display", "window_size",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "window_size is WIDTHxHEIGHT, each 1 to 16384 (for example 1280x720)";
         const std::size_t x = v.find('x');
         std::uint64_t w = 0, h = 0;
         if (x == std::string::npos || !readCount(v.substr(0, x), w) || !readCount(v.substr(x + 1), h) || w == 0 || h == 0 || w > 16384 || h > 16384) return false;
         s.windowWidth = static_cast<std::uint32_t>(w);
         s.windowHeight = static_cast<std::uint32_t>(h);
         return true;
       },
       "; The window's size when fullscreen is false (--size wins over it).", "1280x720"},
      {"display", "rate",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "rate is " + std::string(kRateProblem);
         return readRate(v, s.rate);
       },
       "; Pictures a second: 0 follows the display's refresh; 60 to 1000 is that many on Kamata's own clock; uncapped draws as fast as the computer goes, with tearing (it needs a system that allows\n"
       "; tearing, else the display's refresh is used). The game runs at 60 ticks a second whatever you choose. --rate wins over it; --rate 0 sets it back.", "0"},
      {"display", "vrr", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "vrr is true or false"; return readBool(v, s.vrr); },
       "; true for a variable-refresh (G-Sync, FreeSync) display: pictures are presented on Kamata's own clock (--vrr and --no-vrr win over it).", "false"},
      {"display", "adapter", [](const std::string& v, PlayerSettings& s, std::string&) { s.adapter = v; return true; },
       "; The graphics adapter, by its number or part of its name; empty: the best graphics card that can run Kamata, as Windows ranks them; `adapter = Intel` (or its number) picks a specific card, for example the integrated one to save battery (--adapter wins over it; --adapter \"\" is the empty value).", ""},
      {"display", "frame_latency",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "frame_latency is auto, 1 or 2";
         const auto setting = frameLatencySettingNamed(lowerAscii(v));
         if (!setting) return false;
         s.frameLatency = *setting;
         return true;
       },
       "; How many pictures the computer may prepare ahead of the display. auto: 2 under Proton or Wine (the Steam Deck), 1 on Windows. 1: the lowest input latency, the processor waits for the graphics card.\n"
       "; 2: smoother on the Steam Deck, whose graphics clock idles between pictures, at up to one picture more input latency (--frame-latency wins over it).", "auto"},
      {"display", "draw_distance",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "draw_distance is 0 (the game's) to 16";
         std::uint64_t n = 0;
         if (!readCount(v, n) || n > kMaxDrawDistance) return false;
         s.view.drawDistance = static_cast<unsigned>(n);
         return true;
       },
       "; How far the course is drawn, so that its buildings and trees do not appear as you come to them. 0: the game's own (it draws what it listed for the section you are in). 1 to 16: the lists of that many sections on each side of yours are drawn too; more costs more time to draw (--draw-distance N wins over it).", "0"},
      {"graphics", "ray_shadows", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "ray_shadows is off or on"; return readBool(v, s.rayShadows); },
       "; on: ray-traced sun shadows (needs a graphics card with ray queries; changes at the next race). Off: the game's own shadows alone. (--ray-shadows and --no-ray-shadows win over it.)", "off"},
      {"graphics", "ray_reflections", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "ray_reflections is off or on"; return readBool(v, s.rayReflections); },
       "; on: ray-traced reflections on the cars and the scenery (needs a graphics card with ray queries; changes at the next race). Off: the game's own reflections alone. (--ray-reflections and --no-ray-reflections win over it.)", "off"},
      {"graphics", "anti_aliasing",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "anti_aliasing is taa, dlaa or fsr";
         const auto aa = antiAliasingNamed(lowerAscii(v));
         if (!aa) return false;
         s.antiAliasing = *aa;
         return true;
       },
       "; taa: Kamata's own temporal anti-aliasing; dlaa (NVIDIA RTX cards) or fsr (any card): the vendor's, at the picture's own size (--anti-aliasing wins over it).", "taa"},
      {"sound", "sound",[](const std::string& v, PlayerSettings& s, std::string& why) { why = "sound is true or false"; return readBool(v, s.sound); },
       "; false: no sound device is opened (--sound and --no-sound win over it).", "true"},
      {"controls", "rumble", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "rumble is true or false"; return readBool(v, s.rumble); },
       "; false: the controller never vibrates (--rumble and --no-rumble win over it).", "true"},
      {"controls", "pad_layout",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "pad_layout is game or analog";
         const auto layout = padLayoutNamed(v);
         if (!layout) return false;
         s.padLayout = *layout;
         return true;
       },
       "; game: a gamepad as the game's DualShock (Cross and Square the pedals, L2 and R2 look back, Triangle the view in a race and back in the menus); analog: the triggers are analog pedals (R2 the throttle, L2 the brake) and Circle looks back (--pad-layout wins over it).",
       "game"},
      {"performance", "threads",
       [](const std::string& v, PlayerSettings& s, std::string& why) {
         why = "threads is auto or a count from 1 to 64";
         if (lowerAscii(v) == "auto") {
           s.threads = kAutomaticThreads;
           return true;
         }
         std::uint64_t n = 0;
         if (!readCount(v, n) || n == 0 || n > 64) return false;
         s.threads = static_cast<unsigned>(n);
         return true;
       },
       "; The threads that load a race and the menus. auto: as many as this computer's processor runs at once, at most 8; or a count from 1 to 64 (--threads wins over it).", "auto"},
      {"log", "log_file", [](const std::string& v, PlayerSettings& s, std::string& why) { why = "log_file is true or false"; return readBool(v, s.logFile); },
       "; true: Kamata started with no terminal writes what it says to kamata.log beside this file (the last run's is kamata.prev.log).", "true"},
  };
  return table;
}

}  // namespace

SettingsRead readPlayerSettings(const IniDocument& doc) {
  SettingsRead out;
  for (const IniDocument::Entry& entry : doc.entries()) {
    const Key* known = nullptr;
    for (const Key& key : keys()) {
      if (key.section == entry.section && key.key == entry.key) known = &key;
    }
    if (known == nullptr) {
      out.warnings.push_back({entry.line, "no setting [" + entry.section + "] " + entry.key + ": it is ignored"});
      continue;
    }
    std::string why;
    if (!known->read(entry.value, out.settings, why)) out.problems.push_back({entry.line, why + ", not \"" + entry.value + "\""});
  }
  return out;
}

IniDocument repairedSettings(std::string_view text) {
  std::vector<IniProblem> notSettings;
  IniDocument doc = IniDocument::parse(text, notSettings);
  for (const IniProblem& line : notSettings) doc.commentOut(line.line);
  for (const IniDocument::Entry& entry : doc.entries()) {
    for (const Key& key : keys()) {
      if (key.section != entry.section || key.key != entry.key) continue;
      PlayerSettings scratch;
      std::string why;
      if (!key.read(entry.value, scratch, why)) doc.setValueAt(entry.line, key.defaultValue);   // that line, not the key's last one: a good duplicate keeps its value
    }
  }
  return doc;
}

std::vector<std::string> addMissingSettings(IniDocument& doc) {
  std::vector<std::string> added;
  for (const Key& key : keys()) {
    if (doc.value(key.section, key.key)) continue;
    doc.set(key.section, key.key, key.defaultValue, key.comment);
    added.push_back(std::string(key.key));
  }
  return added;
}

std::string defaultSettingsText() {
  std::string text =
      "; Kamata's settings. Edit them while Kamata is closed. A line you delete takes its default again.\n"
      "; A command-line switch wins over the setting it names. Lines starting with ; are comments.\n";
  std::string_view section;
  for (const Key& key : keys()) {
    if (key.section != section) {
      section = key.section;
      text += "\n[" + std::string(section) + "]\n";
    }
    text += std::string(key.comment) + "\n" + std::string(key.key) + " = " + std::string(key.defaultValue) + "\n";
  }
  return text;
}

}  // namespace kamata::host
