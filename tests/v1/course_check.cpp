// The course tables of a recording's snapshot against the disc's pack (docs/formats/COURSE.md 10).
//
// The snapshot holds what the original's loader made of the disc's bytes: `sim::Course` and `sim::StartGrid` as the K1 test loader (sim_data_load.h,
// setup_data_load.h) reads them from the machine. This check reads the pack of the snapshot's course group and the executable from the disc, makes the
// tables with `load::loadCourse` (src/load/course_load.h: the direction of hub +0x10, the shift of group 2, the ring of the length words) and compares them
// field by field, the floats by their bits.
//
//   v1_course_check <tree.kotr> [--ticks N]      (--ticks is accepted and ignored: the course is the same in every call)
// The disc is named by KAMATA_DISC_FOLDER or KAMATA_DISC_CHD. Exit 0 all equal, 1 a difference, 2 an error, 77 no snapshot file or no disc.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "assets/course_pack.h"
#include "assets/game_files.h"
#include "load/course_load.h"
#include "assets/executable_image.h"
#include "core/float_bits.h"
#include "oracle_import/oracle_tree.h"
#include "sim_data_load.h"
#include "setup_data_load.h"
#include "tree_machine.h"

namespace {

using kamata::oracle_import::TreeReader;
using kamata::oracle_import::TreeRecord;
using kamata::oracle_import::TreeRecordKind;
namespace sim = kamata::sim;
namespace assets = kamata::assets;
namespace load = kamata::load;

constexpr int kExitSkip = 77;

// The hub's words the loader tests (docs/formats/COURSE.md 1).
constexpr std::uint32_t kHubDirection = 0x1DBFCF0, kHubGroup = 0x1DBFCF8;

std::uint32_t wordAt(std::span<const std::uint8_t> ram, std::uint32_t address) {
  return std::uint32_t{ram[address]} | std::uint32_t{ram[address + 1]} << 8 | std::uint32_t{ram[address + 2]} << 16 | std::uint32_t{ram[address + 3]} << 24;
}

struct Tally {
  std::uint64_t compared = 0, differing = 0;
  void same(bool equal, const char* what, std::size_t index) {
    ++compared;
    if (equal) return;
    if (differing++ < 8) std::printf("DIFFERENT %s at %zu\n", what, index);
  }
  void floats(float a, float b, const char* what, std::size_t index) { same(kamata::core::floatToBits(a) == kamata::core::floatToBits(b), what, index); }
};

void compareCourse(const sim::Course& snapshot, const sim::Course& disc, Tally& t) {
  t.same(snapshot.nodes.size() == disc.nodes.size() && snapshot.segments.size() == disc.segments.size() && snapshot.lanes.size() == disc.lanes.size() &&
             snapshot.flags.size() == disc.flags.size(),
         "node count", 0);
  t.same(snapshot.ring == disc.ring, "ring", 0);
  if (snapshot.nodes.size() != disc.nodes.size() || snapshot.segments.size() != disc.segments.size() || snapshot.lanes.size() != disc.lanes.size() ||
      snapshot.flags.size() != disc.flags.size())
    return;
  for (std::size_t i = 0; i < snapshot.nodes.size(); ++i) {
    const sim::CourseNode &a = snapshot.nodes[i], &b = disc.nodes[i];
    t.floats(a.point.x, b.point.x, "node x", i);
    t.floats(a.point.y, b.point.y, "node y", i);
    t.floats(a.point.z, b.point.z, "node z", i);
    t.floats(a.point.w, b.point.w, "node w", i);
    for (std::size_t k = 0; k < a.lanePoints.size(); ++k) {
      t.same(a.lanePoints[k].offset == b.lanePoints[k].offset && a.lanePoints[k].flags == b.lanePoints[k].flags, "lane point", i * 6 + k);
    }
    const sim::CourseSegment &s = snapshot.segments[i], &d = disc.segments[i];
    t.same(s.lengthWord == d.lengthWord, "length word", i);
    t.floats(s.roadAngle, d.roadAngle, "road angle", i);
    t.floats(s.leftWidth, d.leftWidth, "left width", i);
    t.floats(s.rightWidth, d.rightWidth, "right width", i);
    t.floats(s.leftRoom, d.leftRoom, "left room", i);
    t.floats(s.rightRoom, d.rightRoom, "right room", i);
    t.floats(s.angle, d.angle, "segment angle", i);
    t.floats(s.length, d.length, "segment length", i);
    t.floats(s.taper, d.taper, "taper", i);
    const sim::CourseLane &la = snapshot.lanes[i], &lb = disc.lanes[i];
    t.same(la.shift == lb.shift, "lane shift", i);
    t.floats(la.angle, lb.angle, "lane angle", i);
    t.floats(la.base, lb.base, "lane base", i);
    t.floats(la.factor, lb.factor, "lane factor", i);
    t.floats(la.center, lb.center, "lane center", i);
    t.floats(la.left, lb.left, "lane left", i);
    t.floats(la.right, lb.right, "lane right", i);
    t.same(snapshot.flags[i] == disc.flags[i], "flag word", i);
  }
}

void compareStartGrid(const sim::StartGrid& snapshot, const sim::StartGrid& disc, Tally& t) {
  t.same(snapshot.firstWord == disc.firstWord, "start node", 0);
  t.same(snapshot.secondWord == disc.secondWord, "start step", 0);
  for (std::size_t i = 0; i < snapshot.gates.size(); ++i) t.same(snapshot.gates[i] == disc.gates[i], "gate node", i);
  for (std::size_t i = 0; i < snapshot.gaps.size(); ++i) t.same(snapshot.gaps[i] == disc.gaps[i], "slot gap", i);
  for (std::size_t i = 0; i < snapshot.slots.size(); ++i) {
    t.floats(snapshot.slots[i].x, disc.slots[i].x, "slot x", i);
    t.floats(snapshot.slots[i].z, disc.slots[i].z, "slot z", i);
    t.floats(snapshot.slots[i].heading, disc.slots[i].heading, "slot heading", i);
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("usage: v1_course_check <tree.kotr> [--ticks N]\n");
    return 2;
  }
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty()) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return kExitSkip;
  }
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::printf("SKIP: no snapshot file at %s\n", argv[1]);
    return kExitSkip;
  }
  const std::vector<std::uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto opened = TreeReader::open(file);
  if (!opened.ok()) {
    std::printf("ERROR: %s\n", opened.error.c_str());
    return 2;
  }
  TreeReader reader = std::move(opened.value);
  kamata::v1::TreeMachine machine;
  TreeRecord record;
  while (reader.next(record) && record.kind != TreeRecordKind::Entry) {
  }
  const char* why = nullptr;
  if (!reader.ok() || !machine.loadEntry(reader.ram(), reader.scratchpad(), record.registers, &why)) {
    std::printf("ERROR: no entry record in %s (%s)\n", argv[1], why ? why : reader.error().c_str());
    return 2;
  }
  const std::uint32_t group = wordAt(machine.ram(), kHubGroup);
  const bool reverse = wordAt(machine.ram(), kHubDirection) != 0;
  auto snapshot = std::make_unique<sim::SimData>();
  machine.withCall([&](kamata::v1::Call& call) {
    kamata::v1::loadTables(call, *snapshot);
    kamata::v1::loadSetupData(call, *snapshot);
  });
  if (group >= assets::kCourseGroups) {
    std::printf("ERROR: the snapshot's course group is %u\n", group);
    return 2;
  }

  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::printf("ERROR: %s\n", game.error.c_str());
    return 2;
  }
  const auto entry = game.value->archive().readUnpacked(game.value->release().entries.coursePackFirst + group);
  if (!entry.ok()) {
    std::printf("ERROR: %s\n", entry.error.c_str());
    return 2;
  }
  const auto pack = assets::parseCoursePack(entry.value, group);
  if (!pack.ok()) {
    std::printf("ERROR: %s\n", pack.error.c_str());
    return 2;
  }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) {
    std::printf("ERROR: %s\n", bytes.error.c_str());
    return 2;
  }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) {
    std::printf("ERROR: %s\n", image.error.c_str());
    return 2;
  }
  const auto loaded = load::loadCourse(pack.value, {group, reverse}, image.value);
  if (!loaded.ok()) {
    std::printf("ERROR: %s\n", loaded.error.c_str());
    return 2;
  }

  Tally tally;
  compareCourse(snapshot->course, loaded.value.course, tally);
  compareStartGrid(snapshot->startGrid, loaded.value.startGrid, tally);
  std::printf("%s: group %u, direction %u, %zu nodes: %llu fields compared, %llu differ\n", argv[1], group, reverse ? 1u : 0u, pack.value.nodeCount(),
              static_cast<unsigned long long>(tally.compared), static_cast<unsigned long long>(tally.differing));
  return tally.differing == 0 ? 0 : 1;
}
