// Playtest 4 (O2): the status report's car lamps (host/turntable_lamps.h, docs/formats/TURNTABLE_PATH.md 3).
//   (no argument) host_turntable_lamps_unit: a made-up path: the reset at frame 0 by the start bytes' mode (`0x2288F8`), an event of a later frame setting the byte of its field (`0x229B38`: field n is byte 1 + n) and the
//     levels stepping by 0x20 a frame from the next draw on (`0x2289F8`), the table the record makes (`0x228CF0`).
//   --oracle host_turntable_lamps_oracle: the oracle's W7 walk to the car half's end with no Start tap (run `pt4-w7-lamps`: blocks 1E30800:100, 1DE0EF0:2C0, 1DE6540:70): at every tick of the car half that draws
//     (1,200 frames, the lamp events 510, 735, 965 and 1135 among them), the lamp record of car 0 (every level, the flag bytes, the amount and the ramp) and the seven table colours equal what Kamata's replay of the
//     disc's car path 0 gives for the frame the tick drew. Skipped (77) without KAMATA_DISC_FOLDER or KAMATA_MENU_TRACES (the folder that holds pt4-w7-lamps/menu.kmtr).
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/turntable_path.h"
#include "check.h"
#include "host/turntable_lamp_record.h"
#include "host/turntable_lamps.h"
#include "load/game_constants_load.h"
#include "menu/trace_reader.h"

int g_failures = 0;

using namespace kamata;

namespace {

std::int32_t intAt(const std::vector<std::uint8_t>& block, std::size_t at) {
  std::int32_t v;
  std::memcpy(&v, block.data() + at, sizeof v);
  return v;
}

float realAt(const std::vector<std::uint8_t>& block, std::size_t at) {
  float v;
  std::memcpy(&v, block.data() + at, sizeof v);
  return v;
}

int unitRun() {
  assets::TurntablePath path;
  path.lampStart = {1, 0, 1};   // mode 1, not held, the fifth level rising
  path.lampEvents = {{5, 1, 1}, {9, 0, 0}};
  const float ceiling = 0.0f;
  // Frame 0: the reset of mode 1: the first level 0, the second 0xFF, the third 0 (not held) is 0x30 (mode not 0), the fourth 0, the fifth 0xFF.
  sim::PlayerStatus r = host::turntableLampRecord(path, 0, ceiling);
  CHECK(r.following == 1 && r.levelFlag == 0 && r.bitFlag == 1);
  CHECK(r.slotFirst == 0 && r.slotSecond == 0xFF && r.slotThird == 0x30 && r.slotFourth == 0 && r.slotFifth == 0xFF && r.slotSixth == 0 && r.slotCounter == 0);
  // Frame 1: a step (mode 1: the first at 0 stays, the second rises: stays at the top; the third rests at 0x30; the fifth rises: stays; the sixth falls: stays at 0).
  r = host::turntableLampRecord(path, 1, ceiling);
  CHECK(r.slotFirst == 0 && r.slotSecond == 0xFF && r.slotThird == 0x30 && r.slotFifth == 0xFF && r.slotSixth == 0);
  // Frame 5: the event sets byte 2 (field 1: held) before that frame's step: the third and fourth rise by 0x20.
  r = host::turntableLampRecord(path, 4, ceiling);
  CHECK(r.levelFlag == 0 && r.slotThird == 0x30 && r.slotFourth == 0);
  r = host::turntableLampRecord(path, 5, ceiling);
  CHECK(r.levelFlag == 1 && r.slotThird == 0x50 && r.slotFourth == 0x20);
  r = host::turntableLampRecord(path, 8, ceiling);
  CHECK(r.slotThird == 0xB0 && r.slotFourth == 0x80);
  // Frame 9: field 0 = 0 (mode 0): the first and second levels fall by 0x20 (the second from the top), the held levels rise.
  r = host::turntableLampRecord(path, 9, ceiling);
  CHECK(r.following == 0 && r.slotSecond == 0xFF - 0x20 && r.slotThird == 0xD0);
  // The table: a level's grey in the types 10 (first), 11 (third), 12 (fourth), 13 (fifth), 14 (second), 16 (sixth), alpha 0x80; type 15 white at the ramp over two.
  const auto colours = host::turntableLampColours(path, 9, ceiling);
  CHECK(colours[0].red == r.slotFirst && colours[1].green == r.slotThird && colours[2].blue == r.slotFourth && colours[3].red == r.slotFifth && colours[4].red == r.slotSecond && colours[6].red == r.slotSixth);
  CHECK(colours[0].alpha == 0x80 && colours[5].red == 0xFF && colours[5].alpha == 0);
  // The reset's other modes (`0x2288F8`) with a nonzero ceiling: mode 0 starts all three at 0; mode 2 starts the amount at the ceiling and both levels at 0xFF; a held record starts the third and fourth at 0xFF; another mode
  // leaves the amount and the two levels as they were (the record starts with 0 there).
  assets::TurntablePath modes;
  modes.lampStart = {0, 0, 0};
  r = host::turntableLampRecord(modes, 0, 2.0f);
  CHECK(r.slotAmount == 0.0f && r.slotFirst == 0 && r.slotSecond == 0 && r.slotThird == 0 && r.slotFourth == 0 && r.slotFifth == 0);
  modes.lampStart = {2, 1, 0};
  r = host::turntableLampRecord(modes, 0, 2.0f);
  CHECK(r.slotAmount == 2.0f && r.slotFirst == 0xFF && r.slotSecond == 0xFF && r.slotThird == 0xFF && r.slotFourth == 0xFF);
  modes.lampStart = {3, 0, 0};
  r = host::turntableLampRecord(modes, 0, 2.0f);
  CHECK(r.slotAmount == 0.0f && r.slotFirst == 0 && r.slotSecond == 0 && r.slotThird == 0x30 && r.slotFourth == 0);
  return g_failures == 0 ? 0 : 1;
}

int oracleRun() {
  const char* disc = std::getenv("KAMATA_DISC_FOLDER");
  const char* traces = std::getenv("KAMATA_MENU_TRACES");
  const std::string tracePath = traces != nullptr ? std::string(traces) + "/pt4-w7-lamps/menu.kmtr" : std::string();
  if (disc == nullptr || traces == nullptr || !std::filesystem::exists(tracePath)) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER and KAMATA_MENU_TRACES (the folder of the oracle run pt4-w7-lamps)\n");
    return 77;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(disc));
  CHECK(game.ok());
  if (!game.ok()) return 1;
  const assets::EntryNumbers& entries = game.value->release().entries;
  const auto carFile = game.value->archive().readUnpacked(entries.turntableCarPathFirst + 0);
  CHECK(carFile.ok());
  if (!carFile.ok()) return 1;
  const auto path = assets::parseTurntablePath(carFile.value, true);
  CHECK(path.ok());
  if (!path.ok()) return 1;
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  CHECK(bytes.ok());
  if (!bytes.ok()) return 1;
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  CHECK(image.ok());
  if (!image.ok()) return 1;
  assets::ImageReader reader(image.value);
  const float ceiling = reader.f32(load::kStatusCeilingTable);

  menutest::MenuTrace trace;
  std::string error;
  CHECK(trace.open(tracePath, error));
  const int menu = trace.blockIndex(0x1E30800), records = trace.blockIndex(0x1DE0EF0), table = trace.blockIndex(0x1DE6540);
  CHECK(menu >= 0 && records >= 0 && table >= 0);
  if (menu < 0 || records < 0 || table < 0) return 1;
  std::vector<menutest::TraceTick> ticks;
  menutest::MenuTrace::Before before;
  CHECK(trace.readSpan(trace.firstTick(), trace.lastTick(), ticks, before, error));
  std::size_t drawn = 0, differ = 0, litFrames = 0;
  std::int32_t lastCounter = before.hasEntry ? intAt(before.entry.blocks[static_cast<std::size_t>(menu)], 0x1C) : 0;
  std::int32_t lastFrame = -1;
  for (const menutest::TraceTick& tick : ticks) {
    const auto& block = tick.blocks[static_cast<std::size_t>(menu)];
    const std::int32_t state = intAt(block, 4), flag = intAt(block, 8), counter = intAt(block, 0x1C);
    const bool drew = state == 6 && counter == lastCounter + 1;
    lastCounter = counter;
    if (!drew || flag != 1) continue;
    const std::int32_t frame = counter - 1;
    lastFrame = frame;
    ++drawn;
    const auto& rec = tick.blocks[static_cast<std::size_t>(records)];
    const sim::PlayerStatus mine = host::turntableLampRecord(path.value, frame, ceiling);
    bool same = rec[0] == 0 && static_cast<std::int8_t>(rec[1]) == mine.following && rec[2] == mine.levelFlag && rec[3] == mine.bitFlag && intAt(rec, 0x08) == mine.slotFirst && intAt(rec, 0x0C) == mine.slotSecond &&
                intAt(rec, 0x10) == mine.slotSixth && intAt(rec, 0x14) == mine.slotCounter && intAt(rec, 0x18) == mine.slotThird && intAt(rec, 0x1C) == mine.slotFourth && intAt(rec, 0x20) == mine.slotFifth &&
                realAt(rec, 0x24) == mine.slotAmount && intAt(rec, 0x28) == mine.ramp;
    const auto colours = host::turntableLampColours(path.value, frame, ceiling);
    const auto& t = tick.blocks[static_cast<std::size_t>(table)];
    for (std::size_t type = 0; type < colours.size(); ++type)
      same = same && t[type * 16] == colours[type].red && t[type * 16 + 4] == colours[type].green && t[type * 16 + 8] == colours[type].blue && t[type * 16 + 12] == colours[type].alpha;
    if (mine.slotThird != 0 || mine.slotFirst != 0 || mine.slotFourth != 0) ++litFrames;
    if (!same && differ++ < 5) std::printf("tick %u frame %d: record or table differs (first %d/%d third %d/%d)\n", tick.counter, frame, intAt(rec, 8), mine.slotFirst, intAt(rec, 0x18), mine.slotThird);
  }
  std::printf("host_turntable_lamps_oracle: %zu car ticks to frame %d (%zu with a lamp level up), %zu differ, ceiling %g\n", drawn, lastFrame, litFrames, differ, static_cast<double>(ceiling));
  CHECK(drawn == 1200 && lastFrame == 1199 && litFrames > 100 && differ == 0);
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]) == "--oracle") return oracleRun();
  return unitRun();
}
