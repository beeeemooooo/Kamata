#include "host/race_start.h"

#include <optional>
#include <string>

#include "core/byte_io.h"
#include "core/race_mode.h"

namespace kamata::host {

namespace {

// The block's words, in file order, named once: the encoder and the decoder both walk this list (`raceStartWords`), so a word that joins the block is added in one place and the two
// cannot disagree. `visit.i32`, `.u32`, `.flag`, `.mode` and `.seed` take the word's name and the field; a visitor that writes reads the field, one that reads sets it.
template <class Visit>
void walkStartWords(RaceStart& s, Visit&& visit) {
  load::RaceSelection& r = s.selection;
  visit.mode("selection.mode", r.mode);
  visit.i32("selection.difficulty", r.difficulty);
  visit.i32("selection.classWord", r.classWord);
  visit.flag("selection.reverse", r.reverse);
  visit.i32("selection.group", r.group);
  visit.i32("selection.courseSub", r.courseSub);
  visit.i32("selection.carCount", r.carCount);
  visit.i32("selection.playerCount", r.playerCount);
  visit.i32("selection.computerCars", r.computerCars);
  visit.i32("selection.menuClass", r.menuClass);
  visit.i32("selection.menuRound", r.menuRound);
  for (std::size_t i = 0; i < r.players.size(); ++i) {
    load::PlayerMenu& p = r.players[i];
    const std::string at = "players[" + std::to_string(i) + "].";
    visit.i32(at + "carClass", p.carClass);
    visit.i32(at + "variant", p.variant);
    visit.i32(at + "bodyVariant", p.bodyVariant);
    visit.i32(at + "partSet", p.partSet);
    visit.i32(at + "colour", p.colour);
    visit.i32(at + "number", p.number);
    visit.i32(at + "manual", p.manual);
    for (std::size_t k = 0; k < p.ownColours.size(); ++k)
      for (std::size_t c = 0; c < p.ownColours[k].size(); ++c) visit.i32(at + "ownColours[" + std::to_string(k) + "][" + std::to_string(c) + "]", p.ownColours[k][c]);
  }
  sim::RaceConfig& c = s.config;
  visit.mode("config.mode", c.mode);
  visit.i32("config.difficulty", c.difficulty);
  visit.i32("config.classWord", c.classWord);
  visit.u32("config.reverse", c.reverse);
  visit.u32("config.surfaceWord", c.surfaceWord);
  visit.i32("config.courseSub", c.courseSub);
  visit.i32("config.lapThreshold", c.lapThreshold);
  visit.i32("config.carCount", c.carCount);
  visit.u32("config.rampWord", c.rampWord);
  visit.u32("config.rubberBandSwitch", c.rubberBandSwitch);
  visit.u32("config.checkpointRace", c.checkpointRace);
  for (std::size_t i = 0; i < c.bestSections.size(); ++i) visit.i32("config.bestSections[" + std::to_string(i) + "]", c.bestSections[i]);
  visit.i32("config.bestLap", c.bestLap);
  visit.i32("config.trackChoice", c.trackChoice);
  visit.u32("config.libraryRandom", c.libraryRandom);
  visit.seed("seed", s.seed);
  visit.u32("introTicks", s.introTicks);
  visit.u32("frameWordStart", s.frameWordStart);
}

struct WriteWords {
  core::ByteWriter w;
  void i32(const std::string&, std::int32_t& v) { w.u32(static_cast<std::uint32_t>(v)); }
  void u32(const std::string&, std::uint32_t& v) { w.u32(v); }
  void flag(const std::string&, bool& v) { w.u32(v ? 1 : 0); }
  void mode(const std::string&, core::RaceMode& v) { w.u32(static_cast<std::uint32_t>(core::word(v))); }
  void seed(const std::string&, std::uint16_t& v) { w.u32(v); }
};

struct ReadWords {
  core::ByteReader in;
  std::string error;
  void i32(const std::string&, std::int32_t& v) { v = static_cast<std::int32_t>(in.u32()); }
  void u32(const std::string&, std::uint32_t& v) { v = in.u32(); }
  void flag(const std::string& name, bool& v) {
    const std::uint32_t word = in.u32();
    if (word > 1 && error.empty()) error = "the " + name + " word is not 0 or 1";
    v = word == 1;
  }
  // The one place a start block's mode word becomes a mode: a word no writer of the hub produces (7, 9, a negative one, one above 9) is refused.
  void mode(const std::string& name, core::RaceMode& v) {
    const std::int32_t word = static_cast<std::int32_t>(in.u32());
    const std::optional<core::RaceMode> decoded = core::raceModeOfWord(word);
    if (!decoded) {
      if (error.empty()) error = "the " + name + " word " + std::to_string(word) + " is not a race mode that a menu or the demo starts (docs/research/k6-modes.md 2)";
      return;
    }
    v = *decoded;
  }
  void seed(const std::string& name, std::uint16_t& v) {
    const std::uint32_t word = in.u32();
    if (word > 0xFFFF && error.empty()) error = "the " + name + " does not fit 16 bits";
    v = static_cast<std::uint16_t>(word);
  }
};

struct NameWords {
  std::vector<std::string> names;
  void i32(const std::string& name, std::int32_t&) { names.push_back(name); }
  void u32(const std::string& name, std::uint32_t&) { names.push_back(name); }
  void flag(const std::string& name, bool&) { names.push_back(name); }
  void mode(const std::string& name, core::RaceMode&) { names.push_back(name); }
  void seed(const std::string& name, std::uint16_t&) { names.push_back(name); }
};

}  // namespace

std::vector<std::string> raceStartWordNames() {
  RaceStart s;
  NameWords names;
  walkStartWords(s, names);
  return names.names;
}

std::vector<std::uint8_t> encodeRaceStart(const RaceStart& s) {
  RaceStart copy = s;   // the walk takes fields by reference for the reader's sake; the writer only looks
  WriteWords out;
  const bool camera = s.extraChaseCamera;
  const bool steps = camera || s.soundSteps != core::kDefaultSoundSteps;
  out.w.u32(camera ? kRaceStartWordsWithCamera : steps ? kRaceStartWordsWithSteps : kRaceStartWords);
  walkStartWords(copy, out);
  if (steps) out.w.u32(std::uint32_t{s.soundSteps[0]} | std::uint32_t{s.soundSteps[1]} << 8 | std::uint32_t{s.soundSteps[2]} << 16);
  if (camera) out.w.u32(kExtraChaseCameraBit);
  return out.w.release();
}

core::Outcome<RaceStart> decodeRaceStart(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<RaceStart>;
  if (bytes.size() != 4u * kRaceStartWords && bytes.size() != 4u * kRaceStartWordsWithSteps && bytes.size() != 4u * kRaceStartWordsWithCamera)
    return Result::failure("race start: " + std::to_string(bytes.size()) + " bytes, expected " + std::to_string(4 * kRaceStartWords) + ", " + std::to_string(4 * kRaceStartWordsWithSteps) + " or " +
                           std::to_string(4 * kRaceStartWordsWithCamera));
  ReadWords reader{core::ByteReader(bytes), {}};
  const std::uint32_t count = reader.in.u32();
  if (count != kRaceStartWords && count != kRaceStartWordsWithSteps && count != kRaceStartWordsWithCamera)
    return Result::failure("race start: the word count is not " + std::to_string(kRaceStartWords) + ", " + std::to_string(kRaceStartWordsWithSteps) + " or " + std::to_string(kRaceStartWordsWithCamera));
  if (4u * count != bytes.size()) return Result::failure("race start: the word count " + std::to_string(count) + " does not match the block's " + std::to_string(bytes.size()) + " bytes");
  RaceStart s;
  walkStartWords(s, reader);
  if (count >= kRaceStartWordsWithSteps) {
    const std::uint32_t packed = reader.in.u32();
    if ((packed >> 24) != 0 || (packed & 0xFF) > 15 || ((packed >> 8) & 0xFF) > 15 || ((packed >> 16) & 0xFF) > 15) return Result::failure("race start: the volume steps word " + std::to_string(packed) + " holds a step beyond the 16 of the tables");
    s.soundSteps = {static_cast<std::uint8_t>(packed), static_cast<std::uint8_t>(packed >> 8), static_cast<std::uint8_t>(packed >> 16)};
  }
  if (count == kRaceStartWordsWithCamera) {
    const std::uint32_t options = reader.in.u32();
    if (options != kExtraChaseCameraBit) return Result::failure("race start: the camera options word is " + std::to_string(options) + ", not 1 (the extra chase camera, the only option)");
    s.extraChaseCamera = true;
  }
  if (!reader.in.ok()) return Result::failure("race start: truncated");
  if (!reader.error.empty()) return Result::failure("race start: " + reader.error);
  // The hub's words are held twice, in the selection (the loader reads them) and in the configuration (the simulation does): the mode, the class, the difficulty, the direction, the group and the
  // course within it (the surface word and the game state, where 2, the group's lit course, turns every car's lamps on: docs/behaviour/fields-race.md). A start whose copies differ would load one
  // race and simulate another (D62: one struct is the way out, K6 M2).
  if (s.config.mode != s.selection.mode) return Result::failure("race start: the race mode is " + std::to_string(core::word(s.selection.mode)) + " for the loader and " + std::to_string(core::word(s.config.mode)) + " for the simulation");
  if ((s.config.reverse != 0) != s.selection.reverse) return Result::failure("race start: the direction is " + std::to_string(s.selection.reverse ? 1 : 0) + " for the loader and " + std::to_string(s.config.reverse) + " for the simulation");
  if (s.config.classWord != s.selection.classWord) return Result::failure("race start: the class word is " + std::to_string(s.selection.classWord) + " for the loader and " + std::to_string(s.config.classWord) + " for the simulation");
  if (s.config.difficulty != s.selection.difficulty) return Result::failure("race start: the difficulty word is " + std::to_string(s.selection.difficulty) + " for the loader and " + std::to_string(s.config.difficulty) + " for the simulation");
  if (static_cast<std::int32_t>(s.config.surfaceWord) != s.selection.group) return Result::failure("race start: the course group is " + std::to_string(s.selection.group) + " for the loader and " + std::to_string(s.config.surfaceWord) + " for the simulation");
  if (s.config.courseSub != s.selection.courseSub) return Result::failure("race start: the course within the group is " + std::to_string(s.selection.courseSub) + " for the loader and " + std::to_string(s.config.courseSub) + " for the simulation");
  return Result::success(std::move(s));
}

sim::TickInput tickInput(const RaceStart& start, const sim::PadSamples& pads, std::uint64_t t) {
  sim::TickInput in;
  in.pads = pads;
  in.frameWord = start.frameWordStart + static_cast<std::uint32_t>(t);
  return in;
}

}  // namespace kamata::host
