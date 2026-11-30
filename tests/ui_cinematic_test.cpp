// The cinematic's machine, camera and screen (src/ui/cinematic) over a made-up plan: a short script of a 3 row camera shot with a flash, a 4 tick card, and a camera shot of 2 rows with a 2 tick pre-roll and a car.
// No byte of the game is in it; the real script's ticks are `kamatatool cinematic-run`'s. What is protected: the set-up's six ticks and the stream's poll, a shot lasting its rows plus its pre-roll (a card its length),
// the script going on in the tick after a shot ends, the End step's own tick, the Start skip as a level at the top of a tick, the view keys, the flash's decay, and the camera's look-at.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "check.h"
#include "ui/cinematic/cinematic_camera.h"
#include "ui/cinematic/cinematic_effects.h"
#include "ui/cinematic/cinematic_flare.h"
#include "ui/cinematic/cinematic_particles.h"
#include "ui/cinematic/cinematic_screen.h"

using namespace kamata;
using namespace kamata::ui;

int g_failures = 0;

namespace {

class Stream : public CinematicServices {
 public:
  explicit Stream(int polls) : polls_(polls) {}
  bool streamReady() override { return ++asked_ > polls_; }
  kamata::core::LibraryRandomStream& random() override { return stream; }
  kamata::core::LibraryRandomStream stream{0};
  int asked() const { return asked_; }

 private:
  int polls_;
  int asked_ = 0;
};

// The words and tables of the five cards over made-up numbers (the executable's real ones are the lockstep's): the grid's steps and the ripple's rates, the size table of `0x244288`, and two pictures in the tables
// (card 0's grid block, picture 7, and card 4's first settling picture, picture 11). The other pictures are blank records; the lists have the lengths the draws index.
CinematicCardsPlan makeCards() {
  CinematicCardsPlan c;
  c.words.waveSlope = 0.0017453f;
  c.words.waveLimit = 2.3561945f;
  c.words.waveDamp = 0.8333333f;
  c.words.farPlane = 65535.0f;
  c.words.depthMax = 16777215.0f;
  c.words.gridTop = -784.7619f;
  c.words.columnStep = 85.33333f;
  c.words.rowStep = 76.19048f;
  c.words.looks[4] = {-0.025f, 0.0025f, 0.0f};
  c.words.sizeTable = {0.02f, 7.5f, 0.0f, 0.0f, 0.1f, 4.0f, 12.0f, 12.0f, 3.0f, 1.5f, 4.0f, 16.0f, 1.0f, 0.5f, 4.0f, 20.0f};
  for (std::size_t card = 0; card < c.tables.size(); ++card) {
    c.tables[card].coming.resize(1);
    c.tables[card].flying.resize((card == 1 || card == 3) ? 2 : 1);
    c.tables[card].settled.resize(card == 4 ? 3 : 2);
  }
  c.tables[0].grid = {7, 4128, 2784, 512, 512, 0, 0, 0, 0, 0};   // card 0's grid: its picture and the corner and size of the part of it the cells show
  c.tables[4].settled[1] = {11, 8, 16, 64, 32, 32, 16, 0x1400, 0x0700, 0};   // card 4's first settling picture
  return c;
}

float screenX(std::uint32_t word) { return static_cast<float>(static_cast<std::int32_t>(word) - 0x6C00) / 16.0f; }
float screenY(std::uint32_t word) { return static_cast<float>(static_cast<std::int32_t>(word) - 0x7900) / 8.0f; }

void testCards() {
  const CinematicCardsPlan plan = makeCards();
  using view::CinematicCardBlend;
  using view::CinematicCardShape;
  {   // card 4 at 40: the dark gradient, three bars, then its four pictures (the settling one, the normal blend one, two additive)
    const auto draws = cinematicCard(plan, 4, 40, 8);
    CHECK(draws.size() == 8);
    CHECK(draws[0].shape == CinematicCardShape::Strip && draws[0].blend == CinematicCardBlend::None && draws[0].vertices.size() == 4 && draws[0].source == view::CinematicCardSource::None);
    CHECK(draws[0].vertices[0].x == 0.0f && draws[0].vertices[0].y == 46.0f && draws[0].vertices[3].x == 640.0f && draws[0].vertices[3].y == 448.0f);
    CHECK((draws[0].vertices[0].colour == std::array<std::uint8_t, 4>{0, 0, 0, 0x80}));
    for (int i = 1; i <= 3; ++i) {   // `0x244140`: the previous picture again, the buffer's offset in the vertical words
      CHECK(draws[i].shape == CinematicCardShape::Sprite && draws[i].blend == CinematicCardBlend::Normal && draws[i].source == view::CinematicCardSource::PreviousFrame);
      CHECK(draws[i].vertices[0].x == -2.0f && draws[i].vertices[0].y == -1.0f && draws[i].vertices[1].x == 638.0f && draws[i].vertices[1].y == 447.0f);
      CHECK(draws[i].vertices[0].u == 0.5f && draws[i].vertices[0].v == 0.5f && draws[i].vertices[1].u == 640.5f && draws[i].vertices[1].v == 224.5f);
      CHECK((draws[i].vertices[0].colour == std::array<std::uint8_t, 4>{0xC0, 0xC0, 0xC0, 0x30}));
    }
    const auto& settle = draws[4];   // the picture at scale 1.0 about the centre column: 32 columns to either side, 8 half lines above and below
    CHECK(settle.shape == CinematicCardShape::Sprite && settle.blend == CinematicCardBlend::Additive && settle.source == view::CinematicCardSource::Picture && settle.picture == 11);
    CHECK(settle.vertices[0].x == screenX(0x7FE0) && settle.vertices[1].x == screenX(0x8020));
    CHECK(settle.vertices[0].y == screenY(0x7DE8) && settle.vertices[1].y == screenY(0x7DF8));
    CHECK(settle.vertices[0].u == 0.5f && settle.vertices[0].v == 1.0f && settle.vertices[1].u == 4.5f && settle.vertices[1].v == 3.0f);
    CHECK((settle.vertices[0].colour == std::array<std::uint8_t, 4>{0x80, 0x80, 0x80, 0x80}));
    CHECK(draws[5].blend == CinematicCardBlend::Normal && draws[6].blend == CinematicCardBlend::Additive && draws[7].blend == CinematicCardBlend::Additive);
    CHECK(draws[7].vertices[0].colour[3] == 80);   // ((0x48 - 40) * 0x30 >> 5, plus 0x70) / 2
  }
  {   // the buffer's offset only moves the bars
    const auto a = cinematicCard(plan, 4, 40, 0), b = cinematicCard(plan, 4, 40, 8);
    CHECK(a.size() == b.size() && a[1].vertices[0].y == -2.0f && b[1].vertices[0].y == -1.0f && a[4].vertices[0].y == b[4].vertices[0].y);
  }
  {   // card 0 at 0: the gradient, the grid's 15 strips of 22 rows, the fade, four bars; no picture has come on yet
    const auto draws = cinematicCard(plan, 0, 0, 0);
    CHECK(draws.size() == 21);
    CHECK((draws[0].vertices[0].colour == std::array<std::uint8_t, 4>{0x00, 0x10, 0x30, 0x80}) && (draws[0].vertices[3].colour == std::array<std::uint8_t, 4>{0x00, 0xC0, 0xF0, 0x80}));
    for (int i = 1; i <= 15; ++i) {
      CHECK(draws[i].shape == CinematicCardShape::Strip && draws[i].blend == CinematicCardBlend::Additive && draws[i].source == view::CinematicCardSource::Picture && draws[i].picture == 7 && draws[i].vertices.size() == 44);
      CHECK(!draws[i].vertices[0].kick && !draws[i].vertices[1].kick);   // the first two vertices of a strip start no triangle
      CHECK(draws[i].vertices[0].u == 260.0f && draws[i].vertices[0].v == 179.0f && draws[i].vertices[1].u == 288.0f && draws[i].vertices[1].v == 179.0f);
      CHECK((draws[i].vertices[0].colour == std::array<std::uint8_t, 4>{0x00, 0x14, 0x38, 0x60}));
    }
    CHECK(draws[16].shape == CinematicCardShape::Sprite && draws[16].blend == CinematicCardBlend::Subtractive && draws[16].vertices[0].x == 0.0f && draws[16].vertices[0].y == 0.0f && draws[16].vertices[1].x == 640.0f && draws[16].vertices[1].y == 448.0f);
    CHECK((draws[16].vertices[0].colour == std::array<std::uint8_t, 4>{0x80, 0x80, 0x80, 0xFF}));
    for (int i = 17; i < 21; ++i) CHECK(draws[i].source == view::CinematicCardSource::PreviousFrame);
  }
}

CinematicPlan makePlan() {
  CinematicPlan plan;
  plan.constants = {0.8f, 0.368f, 1.0f, 65535.0f};
  const auto step = [](CinematicOp op, std::uint16_t arg = 0) { return CinematicStep{op, arg}; };
  plan.steps = {step(CinematicOp::SendChain, 3), step(CinematicOp::SetFlags, 7), step(CinematicOp::SelectScene, 2), step(CinematicOp::Shot, 1), step(CinematicOp::Wait),
                step(CinematicOp::SetFlags, 8), step(CinematicOp::Shot, 6), step(CinematicOp::Wait), step(CinematicOp::SetFlags, 7), step(CinematicOp::Shot, 7), step(CinematicOp::Wait),
                step(CinematicOp::End)};
  const auto rows = [](int n) {
    std::vector<CinematicCameraRow> out(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) out[static_cast<std::size_t>(i)] = {{float(i), 0.0f, 0.0f}, 530.0f, {float(i), 0.0f, 100.0f}, {float(i), 5.0f, 0.0f}};
    return out;
  };
  plan.shots[1] = {CinematicShotKind::Camera, 0, 0, 0, 6, rows(3)};
  plan.shots[6] = {CinematicShotKind::Card, 0, 0, 0, 0, {}};
  plan.shots[7] = {CinematicShotKind::Camera, 0, 2, 1, 0, rows(2)};
  plan.cardTicks = {4, 80, 80, 80, 240};
  plan.cards = makeCards();
  for (std::uint32_t v = 0; v < kCinematicViews; ++v) {
    for (std::uint32_t s : {1u, 7u}) {
      CinematicShotView& view = plan.views[v][s];
      view.present = true;
      view.rectangle = {100.0f + float(s), 10.0f, 5000.0f, 160.0f};
      view.roundTrips = 3;
      view.gain = {0.8f + 0.01f * float(v), 0.7f, 0.6f};
      view.blend = 0.55f;
      view.curveA = -0.75f;
      view.curveB = 1.5f;
    }
  }
  return plan;
}

void testSetup() {
  const CinematicPlan plan = makePlan();
  CHECK(checkCinematicPlan(plan).ok());
  {
    CinematicScreen screen(plan);
    Stream stream(0);   // ready at the first poll
    for (std::uint32_t t = 0; t < 6; ++t) {
      const view::CinematicFrame& f = screen.step({}, stream);
      CHECK(f.tick == t && f.phase == view::CinematicPhase::Setup);
      if (t == 4) CHECK(f.sounds.size() == 1 && f.sounds[0] == view::CinematicSound::PrepareStream);
      else if (t == 5) CHECK(f.sounds.size() == 1 && f.sounds[0] == view::CinematicSound::StartStream);
      else CHECK(f.sounds.empty());
    }
    const view::CinematicFrame& first = screen.step({}, stream);
    CHECK(first.tick == 6 && first.phase == view::CinematicPhase::Script && first.shot == 1);   // the script's first run is the seventh tick (366 in the game's)
    CHECK(first.chains.size() == 1 && first.chains[0] == 3 && first.sceneChunk == 2 && first.flags == 7);
  }
  {
    CinematicScreen screen(plan);
    Stream stream(3);   // not ready for three polls: the last case is repeated
    for (std::uint32_t t = 0; t < 8; ++t) screen.step({}, stream);
    CHECK(stream.asked() == 3);   // polls at ticks 5, 6 and 7: not ready
    const view::CinematicFrame& ready = screen.step({}, stream);
    CHECK(ready.tick == 8 && ready.phase == view::CinematicPhase::Setup && ready.sounds.size() == 1 && ready.sounds[0] == view::CinematicSound::StartStream);
    const view::CinematicFrame& f = screen.step({}, stream);
    CHECK(f.tick == 9 && f.phase == view::CinematicPhase::Script);   // the script starts the tick after the ready one
  }
}

void testRun() {
  const CinematicPlan plan = makePlan();
  CinematicScreen screen(plan);
  Stream stream(0);
  for (int t = 0; t < 6; ++t) screen.step({}, stream);
  // Shot 1: three rows, ticks 6 to 8; the flash starts at 127 with the step 6.
  const float levels[3] = {127.0f, 121.0f, 115.3f};
  for (std::uint32_t i = 0; i < 3; ++i) {
    const view::CinematicFrame& f = screen.step({}, stream);
    CHECK(f.tick == 6 + i && f.shot == 1 && f.shotKind == view::CinematicShot::Camera && f.shotTick == i && f.scene && f.letterbox && !f.preroll && f.cars == 0);
    CHECK(f.flashStrength == static_cast<std::uint8_t>(levels[i]));
    CHECK(f.depthOfField.roundTrips == 3 && f.depthOfField.rect[0] == 101.0f && f.grade.blend == 0.55f);
    CHECK(view::isPosed(f.camera) && f.camera.pose.row[3].x == static_cast<float>(i));   // the row i's eye
  }
  // Card 0: four ticks (9 to 12), flags 8: no scene, no bars.
  for (std::uint32_t i = 0; i < 4; ++i) {
    const view::CinematicFrame& f = screen.step({}, stream);
    CHECK(f.tick == 9 + i && f.shot == 6 && f.shotKind == view::CinematicShot::Card && f.shotTick == i && !f.scene && !f.letterbox && f.flags == 8 && f.card == 0);
    CHECK(!view::isPosed(f.camera));
  }
  // Shot 7: two pre-roll ticks (13, 14: bars only), two rows (15, 16), the first car.
  for (std::uint32_t i = 0; i < 4; ++i) {
    const view::CinematicFrame& f = screen.step({}, stream);
    CHECK(f.tick == 13 + i && f.shot == 7 && f.cars == 1 && f.letterbox && f.preroll == (i < 2) && f.scene == (i >= 2) && f.sceneChunk == 2);
  }
  // The End step takes the next tick, ends the script and stops the stream; later calls stay ended.
  const view::CinematicFrame& end = screen.step({}, stream);
  CHECK(end.tick == 17 && end.phase == view::CinematicPhase::Ended && end.exit == view::CinematicExit::Title && end.done());
  CHECK(end.sounds.size() == 1 && end.sounds[0] == view::CinematicSound::StopStream);
  CHECK(screen.step({}, stream).done());
}

void testFlash() {
  const CinematicPlan plan = makePlan();
  CinematicMachine machine(plan);
  Stream stream(0);
  for (int t = 0; t < 6; ++t) machine.step({}, stream);
  // 127, then falling by the step (6, 5.7, 5.415, ...): the strength is the level's integer part; the step never falls below 0.5 and the level never below 0.
  float level = 127.0f, stepSize = 6.0f;
  CinematicTick tick = machine.step({}, stream);
  CHECK(tick.frame.flashStrength == 127 && tick.row == 0);
  level -= stepSize;
  stepSize = (stepSize * 19.0f) / 20.0f;
  tick = machine.step({}, stream);
  CHECK(tick.frame.flashStrength == static_cast<std::uint8_t>(static_cast<int>(level)) && tick.row == 1);
}

void testSkip() {
  const CinematicPlan plan = makePlan();
  {
    CinematicScreen screen(plan);
    Stream stream(0);
    for (int t = 0; t < 8; ++t) screen.step({}, stream);   // set-up and the first shot's first tick
    CinematicInput start;
    start.start = true;
    const view::CinematicFrame& f = screen.step(start, stream);
    CHECK(f.tick == 8 && f.phase == view::CinematicPhase::Ended && f.exit == view::CinematicExit::Title && !f.scene && !f.letterbox);
    CHECK(f.sounds.size() == 1 && f.sounds[0] == view::CinematicSound::StopStream && f.flashStrength == 0);
  }
  {
    CinematicScreen screen(plan);   // Start in the set-up is not read: the skip is the script step's
    Stream stream(0);
    CinematicInput start;
    start.start = true;
    for (int t = 0; t < 6; ++t) CHECK(screen.step(start, stream).phase == view::CinematicPhase::Setup);
    CHECK(screen.step(start, stream).done());
  }
}

void testViewKeys() {
  const CinematicPlan plan = makePlan();
  CinematicScreen screen(plan);
  Stream stream(0);
  for (int t = 0; t < 6; ++t) screen.step({}, stream);
  CHECK(screen.step({}, stream).view == 0);
  CinematicInput next, back, both;
  next.viewNext = true;
  back.viewBack = true;
  both.viewNext = both.viewBack = true;
  const view::CinematicFrame& a = screen.step(next, stream);   // 0 -> 1: the view's tables are read: gain 0.81
  CHECK(a.view == 1 && std::fabs(a.grade.gain[0] - 0.81f) < 1e-6f);
  CHECK(screen.step(both, stream).view == 1);                   // one on, one back: no change
  CHECK(screen.step(back, stream).view == 1);                   // the shot ended (3 rows): this is card 0's first tick, no view key is read (the view is kept)
}

void testCamera() {
  CinematicConstants c{0.8f, 0.368f, 1.0f, 65535.0f};
  const CinematicCameraRow row{{10.0f, 20.0f, 30.0f}, 530.0f, {10.0f, 20.0f, 130.0f}, {10.0f, 25.0f, 30.0f}};
  const view::CameraFacts f = cinematicCameraFacts(row, c);
  // The direction is +z; the vector `eye - reference` is (0, -5, 0); x = up cross direction normalised = (-1, 0, 0); y = z cross x = (0, -1, 0).
  CHECK(f.pose.row[2].x == 0.0f && f.pose.row[2].y == 0.0f && f.pose.row[2].z == 1.0f);
  CHECK(f.pose.row[0].x == -1.0f && f.pose.row[0].y == 0.0f && f.pose.row[0].z == 0.0f);
  CHECK(f.pose.row[1].x == 0.0f && f.pose.row[1].y == -1.0f && f.pose.row[1].z == 0.0f);
  CHECK(f.pose.row[3].x == 10.0f && f.pose.row[3].y == 20.0f && f.pose.row[3].z == 30.0f && f.pose.row[3].w == 1.0f);
  CHECK(f.nearDistance == 1.0f && f.farDistance == 65535.0f);
  CHECK(std::fabs(f.verticalFieldOfView - 2.0f * std::atan(112.0f / (0.368f * 530.0f))) < 1e-3f && std::fabs(f.horizontalFieldOfView - 2.0f * std::atan(320.0f / (0.8f * 530.0f))) < 1e-3f);
  CHECK(view::isPosed(f));
  // An oblique direction still gives an orthonormal frame.
  const CinematicCameraRow oblique{{0.0f, 0.0f, 0.0f}, 400.0f, {30.0f, 10.0f, 40.0f}, {0.0f, 7.0f, 1.0f}};
  const view::CameraFacts g = cinematicCameraFacts(oblique, c);
  const auto dot = [](const core::Vec4& a, const core::Vec4& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
  CHECK(std::fabs(dot(g.pose.row[0], g.pose.row[0]) - 1.0f) < 1e-5f && std::fabs(dot(g.pose.row[1], g.pose.row[1]) - 1.0f) < 1e-5f && std::fabs(dot(g.pose.row[2], g.pose.row[2]) - 1.0f) < 1e-5f);
  CHECK(std::fabs(dot(g.pose.row[0], g.pose.row[1])) < 1e-5f && std::fabs(dot(g.pose.row[1], g.pose.row[2])) < 1e-5f && std::fabs(dot(g.pose.row[0], g.pose.row[2])) < 1e-5f);
  const CinematicCameraRow diagonal{{0.0f, 0.0f, 0.0f}, 400.0f, {1.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}};
  CHECK(std::fabs(cinematicHeading(diagonal) - 0.7853982f) < 1e-5f);
}

void testBanner() {
  CHECK(cinematicBannerAlpha(0) == 0 && cinematicBannerAlpha(119) == 0 && cinematicBannerAlpha(120) == 0);
  CHECK(cinematicBannerAlpha(150) == 64 && cinematicBannerAlpha(179) == 125 && cinematicBannerAlpha(180) == 128);
  CHECK(cinematicBannerAlpha(300) == 128 && cinematicBannerAlpha(419) == 128 && cinematicBannerAlpha(420) == 128);
  CHECK(cinematicBannerAlpha(450) == 64 && cinematicBannerAlpha(479) == 2 && cinematicBannerAlpha(480) == 0 && cinematicBannerAlpha(1000) == 0);
  // The machine hands it over in shot 1 with the row index as the counter.
  CinematicPlan plan = makePlan();
  std::vector<CinematicCameraRow> rows(200, {{0.0f, 0.0f, 0.0f}, 530.0f, {0.0f, 0.0f, 100.0f}, {0.0f, 5.0f, 0.0f}});
  plan.shots[1].rows = rows;
  CinematicScreen screen(plan);
  Stream stream(0);
  for (int t = 0; t < 6 + 150; ++t) screen.step({}, stream);
  CHECK(screen.step({}, stream).bannerAlpha == 64);   // the 151st tick of shot 1 has the row 150
  CHECK(screen.frame().rings.empty() && screen.frame().ringFlashAlpha == 0);
}

void testRings() {
  CinematicConstants c{0.8f, 0.368f, 1.0f, 65535.0f, 0.0003743557f, 858993472.0f, 0.05235988f, 0.46f};
  core::LibraryRandomStream random{12345};
  core::LibraryRandomStream reference{0x80};   // the rings reseed with 0x80
  std::uint64_t draws = 0;
  const CinematicRingsOut out = cinematicRings(0, c, random, draws);
  CHECK(out.rings.size() == 9 && draws == 1728 && out.flashAlpha == 128);
  CHECK(out.rings[0].alpha == 38 && out.rings[1].alpha == 48 && out.rings[8].alpha == 118);
  for (int i = 0; i < 1728; ++i) reference.value();
  CHECK(random.state == reference.state);   // exactly 1,728 draws
  // The geometry: every step is a sprite of the 16 by 16 picture, square on the screen (the half sizes 128 and 64 of the chip's columns and field lines over 16 and 8 are equal), and the four steps of a particle shrink as
  // the game's depth 0x1900 - 0x40 k falls over the same w. The first step's corners are what the code gives (a regression pin read once from the run: [measured against nothing]).
  for (const view::CinematicRing& ring : out.rings) {
    for (const view::CinematicRingParticle& particle : ring.particles) {
      for (const view::CinematicRingSprite& step : particle.steps) CHECK(std::abs((step.x1 - step.x0) - (step.y1 - step.y0)) < 0.2f && step.x1 > step.x0);
    }
  }
  const view::CinematicRingSprite first = out.rings[0].particles[0].steps[0];
  CHECK(first.x0 == 457.0625f && first.y0 == 196.25f && first.x1 == 467.0f && first.y1 == 206.125f);
  // Past the 128th count there are no rings and no draws; the flash lasts 31 counts and ends at zero.
  const CinematicRingsOut late = cinematicRings(128, c, random, draws);
  CHECK(late.rings.empty() && draws == 1728 && late.flashAlpha == 0);
  CHECK(cinematicRings(30, c, random, draws).flashAlpha == 0 && cinematicRings(31, c, random, draws).flashAlpha == 0);
  draws = 0;
  // A whole shot 37 of 167 rows: 128 counts of 1,728 draws.
  CinematicPlan plan = makePlan();
  plan.constants = c;
  plan.shots[37] = {CinematicShotKind::Camera, 0, 0, 0, 0, std::vector<CinematicCameraRow>(167, {{0.0f, 0.0f, 0.0f}, 530.0f, {0.0f, 0.0f, 100.0f}, {0.0f, 5.0f, 0.0f}})};
  for (auto& v : plan.views) v[37] = plan.views[0][1];
  plan.steps = {{CinematicOp::SetFlags, 7}, {CinematicOp::SelectScene, 9}, {CinematicOp::Shot, 37}, {CinematicOp::Wait, 0}, {CinematicOp::End, 0}};
  CHECK(checkCinematicPlan(plan).ok());
  CinematicMachine machine(plan);
  Stream stream(0);
  for (int t = 0; t < 6 + 167; ++t) machine.step({}, stream);
  CHECK(machine.randomDraws() == 128u * 1728u);   // 221,184: the draws the study counted in shot 37
}

// The particle system (docs/behaviour/cinematic.md 4.4): the clip matrix sends a point straight ahead to the chip's centre, a start draws its 504 values, the draws and the drawn particles are a function of the
// stream and the feed, and an emitter ends at 60 ticks. The disc's real run is `cinematic_fx_lockstep` (bit-equal to the oracle's emitters).
void testParticles() {
  CinematicConstants c{0.8f, 0.368f, 1.0f, 65535.0f};
  c.particles = {530.0f, -1.3f, 0.09f, 65535.0f, 131070.0f, 0.3f, 1.0f, 0.46f};
  ParticleFeed feed;
  feed.shot = 13;
  feed.lens = 500.0f;
  feed.eye = {0.0f, 0.0f, 0.0f};
  feed.heading = 0.0f;
  const core::Mat4 clip = particleClipMatrix(feed, c);
  const ProjectedPoint ahead = projectParticle(clip, {0.0f, 0.0f, 1000.0f});
  CHECK(ahead.x == 2048 * 16 && ahead.y == 2048 * 16 && ahead.w == 32);   // x = z * 2048 / lens over w = z / lens; w is kept times 16
  const ProjectedPoint right = projectParticle(clip, {100.0f, 0.0f, 1000.0f});
  CHECK(right.x == 32768 + 800 && right.y == 32768);   // an x scale of 1.0: x * lens / z = 50 columns
  // The first start: 72 particles of 7 draws each (two for the place, five for the spawn); then the first update's draws: a death roll each and a respawn roll for each particle drawn.
  CinematicParticles particles;
  core::LibraryRandomStream random{1};
  std::uint64_t draws = 0;
  std::vector<view::CinematicParticle> out;
  feed.counter = 10;
  feed.point = {0.0f, 0.0f, 1000.0f};
  particles.step(feed, c, random, draws, out);   // the previous point is zero: the direction is the point's opposite, the particles are in front of the camera
  CHECK(particles.emitters()[0].active && particles.emitters()[0].age == 1);
  CHECK(draws >= 72u * 7u + 72u);
  CHECK(!out.empty() && out.size() <= 72u);
  const std::uint64_t first = draws;
  // Determinism: the same feed from the same state gives the same draws and particles.
  CinematicParticles again;
  core::LibraryRandomStream randomAgain{1};
  std::uint64_t drawsAgain = 0;
  std::vector<view::CinematicParticle> outAgain;
  again.step(feed, c, randomAgain, drawsAgain, outAgain);
  CHECK(drawsAgain == first && randomAgain.state == random.state && outAgain.size() == out.size());
  // 60 ticks end the emitter whatever happens to its particles; reset empties all.
  feed.counter = 0;
  for (int t = 0; t < 70; ++t) particles.step(feed, c, random, draws, out);
  CHECK(!particles.emitters()[0].active);
  particles.reset();
  CHECK(!particles.emitters()[0].active && particles.emitters()[0].particles[0].state == 0);
}

// Shot 2's flare (docs/behaviour/cinematic.md 4.5): a light straight ahead projects to the centre, so the last picture is at (320, 224) at its largest and white, and the thirteen along the line are on the centre too.
// The real run is `cinematic_fx_lockstep` (212 ticks of 14 pictures, equal to the oracle's arguments).
void testFlare() {
  CinematicConstants c{0.8f, 0.368f, 1.0f, 65535.0f};
  CinematicFlarePlan plan;
  plan.light = {0.0f, 0.0f, 1000.0f};
  for (std::size_t i = 0; i < plan.colours.size(); ++i) {
    plan.colours[i] = {static_cast<std::uint16_t>(i), 2, 3};
    plan.pictures[i] = static_cast<std::uint16_t>(0x100u + i);
  }
  plan.pictures[13] = 0x200;
  core::Mat4 pose = core::identity();
  const auto out = cinematicFlare(plan, c, 500.0f, pose);
  CHECK(out.size() == 14);
  CHECK(out.back().x == 320.0f && out.back().y == 224.0f && out.back().colour[0] == 255 && out.back().strength == 70 && out.back().halfWidth == 193.0f);
  CHECK(out[0].x == 320.0f && out[0].y == 224.0f && out[0].colour[0] == 0 && out[5].colour[0] == 5 && out[5].picture == 0x105u && out.back().picture == 0x200 && out[0].halfWidth == 4.0f && out[7].halfWidth == 28.0f);
  CHECK(out[0].strength == 28 && out[12].strength == 28);   // the light on the centre: the level is over the limit
  const core::Mat4 clip = flareClipMatrix(500.0f, c);
  CHECK(clip.row[0].x == 400.0f && clip.row[2].x == 2048.0f && clip.row[2].w == 1.0f);
}

void testPlanRefusals() {
  const CinematicPlan good = makePlan();
  CinematicPlan p = good;
  p.steps.pop_back();
  CHECK(!checkCinematicPlan(p).ok());   // no End
  p = good;
  p.steps[3].arg = 20;
  CHECK(!checkCinematicPlan(p).ok());   // a shot with no case
  p = good;
  p.steps.insert(p.steps.begin() + 4, p.steps[3]);
  CHECK(!checkCinematicPlan(p).ok());   // a shot before the last is waited for
  p = good;
  p.shots[1].rows.clear();
  CHECK(!checkCinematicPlan(p).ok());   // a camera shot with no rows
  p = good;
  p.views[2][7].present = false;
  CHECK(!checkCinematicPlan(p).ok());   // no record in a view
  p = good;
  p.cardTicks[0] = 0;
  CHECK(!checkCinematicPlan(p).ok());
  p = good;
  p.steps[2].arg = 10;
  CHECK(!checkCinematicPlan(p).ok());   // scene chunk 10
  p = makePlan();
  p.cards.tables[0].coming.clear();
  CHECK(!checkCinematicPlan(p).ok());   // a card with no tables of pictures
}

}  // namespace

int main() {
  testSetup();
  testRun();
  testFlash();
  testSkip();
  testViewKeys();
  testCamera();
  testBanner();
  testRings();
  testParticles();
  testFlare();
  testCards();
  testPlanRefusals();
  if (g_failures == 0) std::printf("ui_cinematic_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}
