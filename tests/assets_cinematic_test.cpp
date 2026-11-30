// The opening cinematic's readers (src/assets/cinematic_*.h) over made-up data: a script and per-shot tables in a made-up executable image, a character pack with camera tracks, a city pack's sections, and
// the timeline of a short script. No byte of the game is in it; the real values are the disc test's (`kamatatool cinematic-survey`). What is protected: opcodes and arguments are decoded as the game's switch reads
// them and refused where it would spin or index outside, the tables are read from the places the release row names, a track is cut by its own header, and the timeline adds a shot's rows, its pre-roll and the End step's tick.
#include <bit>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/cinematic_cameras.h"
#include "assets/cinematic_city.h"
#include "assets/cinematic_script.h"
#include "assets/cinematic_shots.h"
#include "assets/cinematic_timeline.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

constexpr std::uint32_t kProgram = 0x200000;

std::uint32_t bits(float f) { return std::bit_cast<std::uint32_t>(f); }

// ---- the script
ReleaseInfo scriptRelease() {
  ReleaseInfo info;
  info.cinematic.script = kProgram + 0x40;
  return info;
}

ExecutableImage imageOfWords(const std::vector<std::uint16_t>& words, std::size_t bytes = 0x400) {
  std::vector<std::uint8_t> data(bytes, 0);
  for (std::size_t i = 0; i < words.size() && 0x40 + 2 * i + 2 <= bytes; ++i) load_test::put(data, 0x40 + 2 * i, words[i], 2);
  auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, data}}));
  CHECK(image.ok());
  return std::move(image.value);
}

void testScript() {
  const ReleaseInfo info = scriptRelease();
  const auto script = readCinematicScript(imageOfWords({0, 3, 3, 7, 2, 9, 4, 12, 5, 1, 2, 6}), info);
  CHECK(script.ok());
  if (script.ok()) {
    const auto& steps = script.value.steps;
    CHECK(steps.size() == 7);
    CHECK(steps[0].op == CinematicOp::SendChain && steps[0].arg == 3);
    CHECK(steps[1].op == CinematicOp::SetFlags && steps[1].arg == 7);
    CHECK(steps[2].op == CinematicOp::SelectScene && steps[2].arg == 9);
    CHECK(steps[3].op == CinematicOp::Shot && steps[3].arg == 12);
    CHECK(steps[4].op == CinematicOp::Wait && steps[4].arg == 0);
    CHECK(steps[5].op == CinematicOp::SendChainAlt && steps[5].arg == 2);
    CHECK(steps[6].op == CinematicOp::End);
  }
  CHECK(!readCinematicScript(imageOfWords({0, 3, 7}), info).ok());                // an opcode the game's switch has no case for
  CHECK(!readCinematicScript(imageOfWords({4, 0x8000, 6}), info).ok());           // a negative shot number
  CHECK(readCinematicScript(imageOfWords({3, 0x8000, 6}), info).ok());            // the flags word is unsigned
  CHECK(!readCinematicScript(imageOfWords({0, 3, 5}), info).ok());                // the image's zeros are opcode 0 with argument 0 for ever: no End within the bound
  CHECK(!readCinematicScript(imageOfWords({5, 5}, 0x44), info).ok());             // the image ends before an End
}

// ---- the shot tables
// Eight tables of 40 pointers and the records, laid out as the game's: the records are 24 bytes apart and the tables follow them.
struct TableImage {
  std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(0x4000, 0);
  ReleaseInfo info;
  static constexpr std::uint32_t kTables = 0x3000, kRecords = 0x100;

  std::uint32_t dofRecord(std::uint32_t view, std::uint32_t shot) const { return kProgram + kRecords + 48 * (40 * view + shot); }
  std::uint32_t gradeRecord(std::uint32_t view, std::uint32_t shot) const { return dofRecord(view, shot) + 24; }

  TableImage() {
    for (std::uint32_t view = 0; view < kCinematicViews; ++view) {
      info.cinematic.dofTables[view] = kProgram + kTables + 0x140 * view;
      info.cinematic.gradeTables[view] = kProgram + kTables + 0x140 * view + 0xA0;
      for (std::uint32_t shot = 0; shot < kCinematicShotSlots; ++shot) {
        if (cinematicShotRule(shot).kind != CinematicShotKind::Camera) continue;
        load_test::put(bytes, kTables + 0x140 * view + 4 * shot, dofRecord(view, shot), 4);
        load_test::put(bytes, kTables + 0x140 * view + 0xA0 + 4 * shot, gradeRecord(view, shot), 4);
        const std::uint32_t at = kRecords + 48 * (40 * view + shot);
        const float dof[5] = {100.0f + static_cast<float>(shot), 10.0f + static_cast<float>(view), 5000.0f, 160.0f, 3.0f};
        for (int i = 0; i < 5; ++i) load_test::put(bytes, at + 4 * static_cast<std::uint32_t>(i), bits(dof[i]), 4);
        const float grade[6] = {0.8f, 0.7f, 0.6f, 0.55f + static_cast<float>(view), -0.75f, 1.5f};
        for (int i = 0; i < 6; ++i) load_test::put(bytes, at + 24 + 4 * static_cast<std::uint32_t>(i), bits(grade[i]), 4);
      }
    }
  }
  void putWord(std::uint32_t address, std::uint32_t value) { load_test::put(bytes, address - kProgram, value, 4); }
  ExecutableImage image(std::size_t size = 0x4000) const {
    auto image = ExecutableImage::parse(load_test::makeElf({{kProgram, std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size))}}));
    CHECK(image.ok());
    return std::move(image.value);
  }
};

void testShotRules() {
  std::uint32_t cameras = 0, cards = 0, none = 0;
  std::uint32_t lastSection = 0;
  for (std::uint32_t shot = 0; shot < kCinematicShotSlots; ++shot) {
    const CinematicShotRule& rule = cinematicShotRule(shot);
    switch (rule.kind) {
      case CinematicShotKind::Camera:
        ++cameras;
        CHECK(rule.section >= kCameraFirstSection && rule.section < kCameraFirstSection + kCameraTracks && rule.section > lastSection);  // distinct, in shot order
        lastSection = rule.section;
        break;
      case CinematicShotKind::Card:
        ++cards;
        CHECK(rule.section >= kCardFirstSection && rule.section < kCardFirstSection + kCinematicCards && rule.preroll == 0 && rule.cars == 0);
        break;
      case CinematicShotKind::None:
        ++none;
        CHECK(rule.section == 0 && rule.preroll == 0 && rule.cars == 0);
        break;
    }
  }
  CHECK(cameras == 31 && cards == 5 && none == 4);
  CHECK(cinematicShotRule(28).preroll == 6 && cinematicShotRule(7).preroll == 2 && cinematicShotRule(8).preroll == 0);
  CHECK(cinematicShotRule(9).cars == 3 && cinematicShotRule(7).cars == 1 && cinematicShotRule(12).cars == 0);
  CHECK(cinematicShotRule(1).flashDecay == 6 && cinematicShotRule(2).flashDecay == 10 && cinematicShotRule(3).flashDecay == 12 && cinematicShotRule(5).flashDecay == 12 && cinematicShotRule(18).flashDecay == 12 && cinematicShotRule(38).flashDecay == 12);
  CHECK(cinematicShotRule(4).flashDecay == 0 && cinematicShotRule(17).flashDecay == 0);
  CHECK(cinematicShotRule(1000).kind == CinematicShotKind::None);  // past the table
}

void testShotTables() {
  TableImage good;
  const auto shots = readCinematicShots(good.image(), good.info);
  CHECK(shots.ok());
  if (shots.ok()) {
    const CinematicShotTables& t = shots.value.at(2, 5);
    CHECK(t.present && t.depthOfField.rectangle[0] == 105.0f && t.depthOfField.rectangle[1] == 12.0f && t.depthOfField.rectangle[2] == 5000.0f && t.depthOfField.roundTrips == 3);
    CHECK(t.grade.gain[0] == 0.8f && t.grade.blend == 2.55f && t.grade.curveA == -0.75f && t.grade.curveB == 1.5f);
    CHECK(!shots.value.at(0, 6).present && !shots.value.at(3, 0).present && !shots.value.at(3, 39).present);  // a card, and numbers with no case
    CHECK(shots.value.at(3, 38).present);
  }
  {
    TableImage nullCamera;  // a 3D shot with no depth-of-field record
    nullCamera.putWord(nullCamera.info.cinematic.dofTables[1] + 4 * 7, 0);
    CHECK(!readCinematicShots(nullCamera.image(), nullCamera.info).ok());
  }
  {
    TableImage cardWithRecord;  // a card that has one
    cardWithRecord.putWord(cardWithRecord.info.cinematic.gradeTables[0] + 4 * 6, cardWithRecord.gradeRecord(0, 7));
    CHECK(!readCinematicShots(cardWithRecord.image(), cardWithRecord.info).ok());
  }
  {
    TableImage fraction;  // round trips that are not a whole number, too many, or a rectangle that is not finite
    fraction.putWord(fraction.dofRecord(0, 1) + 16, bits(2.5f));
    CHECK(!readCinematicShots(fraction.image(), fraction.info).ok());
    TableImage many;
    many.putWord(many.dofRecord(0, 1) + 16, bits(17.0f));
    CHECK(!readCinematicShots(many.image(), many.info).ok());
    TableImage nan;
    nan.putWord(nan.dofRecord(0, 1), 0x7FC00000u);
    CHECK(!readCinematicShots(nan.image(), nan.info).ok());
  }
  CHECK(!readCinematicShots(good.image(0x3100), good.info).ok());  // the image ends inside the tables
}

// ---- the character pack's camera tracks
using Bytes = std::vector<std::uint8_t>;

void put32(Bytes& out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}
void put16(Bytes& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v));
  out.push_back(static_cast<std::uint8_t>(v >> 8));
}

Bytes pack(const std::vector<Bytes>& sections) {
  Bytes out;
  put32(out, static_cast<std::uint32_t>(sections.size()));
  std::uint32_t at = 4 + 4 * static_cast<std::uint32_t>(sections.size());
  for (const Bytes& s : sections) {
    put32(out, at);
    at += static_cast<std::uint32_t>(s.size());
  }
  for (const Bytes& s : sections) out.insert(out.end(), s.begin(), s.end());
  return out;
}

// A track of `rows` rows, the first float of row r being 1000 * index + r and word w of the row w for the others.
Bytes track(std::uint32_t index, std::uint16_t rows, std::uint16_t kind = 4, std::uint16_t constant = 15) {
  Bytes out;
  put16(out, kind);
  put16(out, rows);
  put16(out, constant);
  put16(out, 0);
  put32(out, 0);
  put32(out, 0);
  for (std::uint16_t r = 0; r < rows; ++r) {
    for (std::uint32_t w = 0; w < 16; ++w) put32(out, bits(w == 0 ? static_cast<float>(1000 * index + r) : static_cast<float>(w)));
  }
  return out;
}

// A pack of 148 sections whose camera sections are tracks of 2 + i rows.
std::vector<Bytes> characterSections() {
  std::vector<Bytes> sections(kCharacterPackSections, Bytes(32, 0));
  for (std::uint32_t i = 0; i < kCameraTracks; ++i) sections[kCameraFirstSection + i] = track(i, static_cast<std::uint16_t>(2 + i));
  return sections;
}

void testCameras() {
  const auto cameras = readCinematicCameras(pack(characterSections()));
  CHECK(cameras.ok());
  if (cameras.ok()) {
    CHECK(cameras.value.track(0x6C).rows.size() == 2 && cameras.value.track(0x8B).rows.size() == 33);
    const CinematicCameraRow& row = cameras.value.track(0x70).rows[3];
    CHECK(row.eye[0] == 4003.0f && row.eye[1] == 1.0f && row.eye[2] == 2.0f && row.lens == 3.0f);
    CHECK(row.target[0] == 4.0f && row.target[2] == 6.0f && row.reference[0] == 8.0f && row.reference[2] == 10.0f);  // words 4 to 6 and 8 to 10; 7 and 11 to 15 are not read
  }
  {
    auto sections = characterSections();
    sections.pop_back();
    CHECK(!readCinematicCameras(pack(sections)).ok());  // 147 sections
  }
  {
    auto sections = characterSections();
    sections[0x75] = track(9, 4, 3, 15);
    CHECK(!readCinematicCameras(pack(sections)).ok());  // a header that is not 4
    sections[0x75] = track(9, 4, 4, 14);
    CHECK(!readCinematicCameras(pack(sections)).ok());  // ... or 15
    sections[0x75] = track(9, 0);
    CHECK(!readCinematicCameras(pack(sections)).ok());  // no rows
    sections[0x75] = track(9, 4);
    sections[0x75].push_back(0);
    CHECK(!readCinematicCameras(pack(sections)).ok());  // a size that is not 16 and 64 a row
    sections[0x75] = track(9, 4);
    sections[0x75][16 + 3] = 0x7F;  // the first row's eye x is not finite
    sections[0x75][16 + 2] = 0x80;
    CHECK(!readCinematicCameras(pack(sections)).ok());
  }
}

// ---- the city pack
void testCity() {
  std::vector<Bytes> sections(kCityPackSections);
  for (std::uint32_t i = 0; i < sections.size(); ++i) sections[i] = Bytes(16 + i, static_cast<std::uint8_t>(i));
  const Bytes bytes = pack(sections);
  const auto city = splitCinematicCity(bytes);
  CHECK(city.ok());
  if (city.ok()) {
    CHECK(city.value.nodeTable.size() == 16 && city.value.reserve.size() == 17 && city.value.textureChain.size() == 18);
    CHECK(city.value.models[0].size() == 19 && city.value.models[9].size() == 28 && city.value.skies[0].size() == 29 && city.value.skies[9].size() == 38);
    CHECK(city.value.models[4][0] == 7 && city.value.skies[4][0] == 17);
  }
  sections.pop_back();
  CHECK(!splitCinematicCity(pack(sections)).ok());
  CHECK(!splitCinematicCity(Bytes{1}).ok());

  // The script's arguments are pack words, and word 0 is the count: word n is section n - 1.
  CHECK(cinematicPackWordSection(3).ok() && cinematicPackWordSection(3).value == 2);
  CHECK(cinematicPackWordSection(23).ok() && cinematicPackWordSection(23).value == 22);
  CHECK(!cinematicPackWordSection(0).ok() && !cinematicPackWordSection(24).ok());
}

// A section 0 of `count` nodes and segments, in the course pack's form (a header of four words, 64 bytes of node, 40 of segment, padded to 16).
Bytes nodeTable(std::uint32_t count) {
  Bytes out;
  put32(out, count);
  put32(out, bits(100.0f));
  put32(out, 16);
  put32(out, 16 + 64 * count);
  for (std::uint32_t i = 0; i < count; ++i) {
    for (std::uint32_t w = 0; w < 4; ++w) put32(out, bits(static_cast<float>(i + w)));
    for (int p = 0; p < 24; ++p) put16(out, static_cast<std::uint16_t>(p));
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    put32(out, i);
    for (int w = 0; w < 9; ++w) put32(out, bits(static_cast<float>(w)));
  }
  while (out.size() % 16 != 0) out.push_back(0);
  return out;
}

void testNodeTable() {
  const auto table = parseCourseNodeTable(nodeTable(3));
  CHECK(table.ok());
  if (table.ok()) {
    CHECK(table.value.totalLength == 100.0f && table.value.nodes.size() == 3 && table.value.segments.size() == 3);
    CHECK(table.value.nodes[2].point[1] == 3.0f && table.value.nodes[1].lanePoints[0].flags == 3 && table.value.segments[2].lengthWord == 2 && table.value.segments[1].length == 6.0f);
  }
  Bytes cut = nodeTable(3);
  cut.resize(cut.size() - 16);
  CHECK(!parseCourseNodeTable(cut).ok());
  CHECK(!parseCourseNodeTable(Bytes(8, 0)).ok());
}

// ---- the timeline
void testTimeline() {
  const auto cameras = readCinematicCameras(pack(characterSections()));  // section 0x6C + i has 2 + i rows
  CHECK(cameras.ok());
  if (!cameras.ok()) return;
  const auto step = [](CinematicOp op, std::uint16_t arg = 0) { return CinematicStep{op, arg}; };
  CinematicScript script;
  script.steps = {step(CinematicOp::SendChain, 3), step(CinematicOp::SetFlags, 7), step(CinematicOp::SelectScene, 2), step(CinematicOp::Shot, 1), step(CinematicOp::Wait),
                  step(CinematicOp::SetFlags, 8), step(CinematicOp::Shot, 6), step(CinematicOp::Wait), step(CinematicOp::SetFlags, 7), step(CinematicOp::Shot, 7), step(CinematicOp::Wait),
                  step(CinematicOp::End)};
  const auto timeline = buildCinematicTimeline(script, cameras.value, 100);
  CHECK(timeline.ok());
  if (timeline.ok()) {
    const auto& shots = timeline.value.shots;
    CHECK(shots.size() == 3);
    // Shot 1 is track 0x6C (2 rows); card 0 shows 120 ticks; shot 7 is track 0x71 (7 rows) and a pre-roll of 2.
    CHECK(shots[0].firstTick == 100 && shots[0].ticks == 2 && shots[0].lastTick() == 101 && shots[0].cameraRows == 2 && shots[0].sceneChunk == 2 && shots[0].flags == 7);
    CHECK(shots[1].kind == CinematicShotKind::Card && shots[1].firstTick == 102 && shots[1].ticks == 120 && shots[1].lastTick() == 221 && shots[1].cameraRows == 0 && shots[1].flags == 8);
    CHECK(shots[2].firstTick == 222 && shots[2].ticks == 9 && shots[2].preroll == 2 && shots[2].cars == 1);
    CHECK(timeline.value.endTick == 231 && timeline.value.nextModeTick == 232);  // the End step takes the tick after the last shot's
    CHECK(timeline.value.cameraRows == 9 && timeline.value.threeDTicks == 11);
  }
  const auto refused = [&](std::vector<CinematicStep> steps) {
    CinematicScript s;
    s.steps = std::move(steps);
    return !buildCinematicTimeline(s, cameras.value, 0).ok();
  };
  const CinematicStep flags3d = step(CinematicOp::SetFlags, 7), flags0 = step(CinematicOp::SetFlags, 0), flagsCard = step(CinematicOp::SetFlags, 8);
  const CinematicStep scene = step(CinematicOp::SelectScene, 0), shot = step(CinematicOp::Shot, 1), wait = step(CinematicOp::Wait), end = step(CinematicOp::End);
  CHECK(!refused({flags3d, scene, shot, wait, end}));
  CHECK(refused({scene, shot, wait, end}));                         // no flags set: the 3D tick does not run, the shot would never end
  CHECK(refused({flags0, scene, shot, wait, end}));
  CHECK(refused({flags3d, scene, step(CinematicOp::Shot, 6), wait, end}));   // a card under the 3D flags
  CHECK(!refused({flagsCard, scene, step(CinematicOp::Shot, 6), wait, end}));
  CHECK(refused({flagsCard, scene, shot, wait, end}));              // a 3D shot under the card's
  CHECK(refused({flags3d, scene, step(CinematicOp::Shot, 20), wait, end}));  // a number with no case
  CHECK(refused({flags3d, scene, shot, shot, wait, end}));                 // a shot starts before the last is waited for
  CHECK(refused({flags3d, scene, wait, end}));                             // a wait with no shot
  CHECK(refused({flags3d, scene, shot, end}));                             // the script ends inside a shot
  CHECK(refused({flags3d, shot, wait, end}));                              // a 3D shot with no scene
  CHECK(refused({flags3d, scene, shot, wait}));                            // no End
  CHECK(refused({step(CinematicOp::SelectScene, 10), end}));        // past the ten scenes
  CHECK(refused({step(CinematicOp::SendChain, 0), end}));           // pack word 0 is the count
  CHECK(refused({step(CinematicOp::SendChainAlt, 24), end}));
}

}  // namespace

int main() {
  testScript();
  testShotRules();
  testShotTables();
  testCameras();
  testCity();
  testNodeTable();
  testTimeline();
  if (g_failures == 0) std::printf("assets_cinematic_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
