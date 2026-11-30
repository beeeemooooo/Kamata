// The scenery objects' data over the user's own disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD; docs/behaviour/scenery-objects.md 1): every table of events of the 7 course groups in both directions, race and replay
// (28 tables) reads; every course of the disc, in both directions, loads its scenery data through `DiscGame::viewData` (the events' skeletons, animations and wing-beat tracks lift, the light nodes lie in the course's
// light), and the replay's table of each course loads too. Prints the counts BASELINES.md records. Exit 77 (skipped, never passed) without a disc.
//
//   kamata_scenery_disc_tests
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <set>
#include <vector>
#include <string>

#include "assets/game_files.h"
#include "assets/scenery_events.h"
#include "assets/scenery_models.h"
#include "assets/scenery_pack.h"
#include "check.h"
#include "load/disc_game.h"
#include "load/scenery_data_load.h"
#include "sim/scenery_data.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace load = kamata::load;
namespace sim = kamata::sim;

constexpr int kExitSkip = 77;
constexpr std::size_t kExpectedTables = 28, kExpectedCourses = 15;

}  // namespace

int main() {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty()) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER or KAMATA_DISC_CHD\n");
    return kExitSkip;
  }
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) {
    std::printf("ERROR: %s\n", game.error.c_str());
    return 2;
  }
  const assets::ReleaseInfo& release = game.value->release();

  // The 28 tables, read straight from the executable.
  std::size_t tables = 0, events = 0, ranged = 0;
  std::set<std::int16_t> types;
  for (std::uint32_t group = 0; group < 7; ++group) {
    for (const bool other : {false, true}) {
      for (const bool replay : {false, true}) {
        const auto read = assets::readSceneryEvents(game.value->image(), release, group, other, replay);
        if (!read.ok()) {
          std::printf("FAIL group %u other %d replay %d: %s\n", group, other ? 1 : 0, replay ? 1 : 0, read.error.c_str());
          ++g_failures;
          continue;
        }
        ++tables;
        events += read.value.size();
        for (const assets::SceneryEventRecord& e : read.value) {
          ranged += e.ranged ? 1 : 0;
          types.insert(e.type);
        }
      }
    }
  }
  std::printf("tables %zu, events %zu (%zu ranged), types %zu\n", tables, events, ranged, types.size());
  CHECK(tables == kExpectedTables);

  // Every course in both directions through the whole view data (the race's table), then the replay's table of the same course.
  std::size_t courses = 0, withEvents = 0, animations = 0, objectsOfEvents = 0, beacons = 0, mostLamps = 0;
  for (std::int32_t group = 0; group < 7; ++group) {
    for (std::int32_t sub = 0; sub < 3; ++sub) {
      if (!assets::courseIndexOf(release, group, sub).ok()) continue;
      for (const bool other : {false, true}) {
        load::RaceSelection selection;
        selection.group = group;
        selection.courseSub = sub;
        selection.reverse = other;
        const auto view = game.value->viewData(selection);
        if (!view.ok()) {
          std::printf("FAIL view data of group %d sub %d other %d: %s\n", group, sub, other ? 1 : 0, view.error.c_str());
          ++g_failures;
          continue;
        }
        ++courses;
        withEvents += view.value.scenery.empty() ? 0 : 1;
        animations += view.value.scenery.animations.size();
        objectsOfEvents += view.value.scenery.events.size();
        // 4: the lamps' words and the beacon's are the executable's (the values the game's start function and `0x23B7A0` read), and the beacon is the course's.
        const sim::SceneryData& scenery = view.value.scenery;
        CHECK(scenery.beacon.present == sim::sceneryBeaconOn(group, sub));
        beacons += scenery.beacon.present ? 1 : 0;
        // The most lamps that could show at once: every event of the table alive together and every lamp of its type on the course's nibble (an upper bound; the glow's room is checked against it below).
        std::size_t lamps = scenery.beacon.present ? 2 : 0;   // the beacon is two glows
        for (const sim::SceneryEvent& event : scenery.events) {
          if (((event.courses >> (4 * sub)) & 0xF) == 0) continue;
          const sim::SceneryLampSet& set = scenery.lamps[static_cast<std::size_t>(event.type)];
          for (std::size_t k = 0; k < set.count; ++k) lamps += ((set.lamps[k].courses >> (4 * sub)) & 0xF) != 0 ? 1 : 0;
        }
        mostLamps = std::max(mostLamps, lamps);
        CHECK(scenery.beacon.step == 0.05235987901687622f && scenery.beacon.halfTurn == 3.1415927410125732f && scenery.beacon.fullTurn == 6.2831854820251465f && scenery.beacon.x == 4923.2001953125f);
        CHECK(scenery.beacon.z == 3101.60009765625f && scenery.beacon.arm == 54.400001525878906f && scenery.beacon.facing == 0.800000011920929f);
        CHECK((scenery.beacon.colour == std::array<std::uint8_t, 4>{255, 255, 255, 128}));
        CHECK(scenery.lamps[0].count == 5 && scenery.lamps[0].lamps[0].place[0] == 25.92f && scenery.lamps[0].lamps[1].place[0] == -25.92f && scenery.lamps[1].lamps[0].place[0] == 164.8f && scenery.lamps[0x13].count == 2);
        CHECK(scenery.lamps[3].lamps[0].place[0] == -503.84f && scenery.lamps[4].lamps[1].place[0] == 503.84f && scenery.lamps[8].lamps[0].place[0] == -12.48f && scenery.lamps[8].lamps[0].sizeMin == 1.2f && scenery.lamps[2].count == 0);
        const auto pack = game.value->files().archive().readUnpacked(release.scenery.firstPackEntry + static_cast<std::uint32_t>(group));
        CHECK(pack.ok());
        if (!pack.ok()) continue;
        const load::SceneryRequest replay{static_cast<std::uint32_t>(group), static_cast<std::uint32_t>(sub), other, true, view.value.draw.light.nodeCount};
        const auto again = load::loadSceneryData(release, game.value->image(), pack.value, replay);
        if (!again.ok()) {
          std::printf("FAIL replay table of group %d sub %d other %d: %s\n", group, sub, other ? 1 : 0, again.error.c_str());
          ++g_failures;
        }
      }
    }
  }
  std::printf("courses x directions %zu loaded, %zu with events, %zu events in all, %zu animations lifted\n", courses, withEvents, objectsOfEvents, animations);
  CHECK(courses == 2 * kExpectedCourses);
  CHECK(withEvents == courses);
  std::printf("%zu course x direction pairs carry the beacon\n", beacons);
  // Each lamp is three glow calls of 108 indices into the frame's own geometry, which holds 131072 and is shared with the sparks, the trails, the course lamps and the cars' glow (D531).
  std::printf("the most lamps that could show at once on any course: %zu (%zu indices of 131072)\n", mostLamps, mostLamps * 3 * 108);
  CHECK(mostLamps * 3 * 108 < 131072 / 2);

  // 2.3: every type an event of any table of a group names has its textures written by its own chain, and the pack's part set and the types' pictures lift. The tables of both directions and both kinds are
  // joined, so a type any of them names is checked.
  std::size_t typeChecks = 0, sampled = 0, unwritten = 0, unwrittenPalettes = 0, texturedRanges = 0;
  for (std::uint32_t group = 0; group < 7; ++group) {
    std::set<std::uint32_t> named;
    std::vector<assets::SceneryTypeRequest> requests;
    for (const bool other : {false, true}) {
      for (const bool replay : {false, true}) {
        const auto each = load::sceneryTypeRequests(release, game.value->image(), group, other, replay);
        CHECK(each.ok());
        if (!each.ok()) continue;
        for (const assets::SceneryTypeRequest& request : each.value) {
          if (named.insert(request.type).second) requests.push_back(request);
        }
      }
    }
    std::sort(requests.begin(), requests.end(), [](const assets::SceneryTypeRequest& a, const assets::SceneryTypeRequest& b) { return a.type < b.type; });
    const auto packBytes = game.value->files().archive().readUnpacked(release.scenery.firstPackEntry + group);
    CHECK(packBytes.ok());
    if (!packBytes.ok()) continue;
    const auto pack = assets::SceneryPack::parse(packBytes.value);
    CHECK(pack.ok());
    if (!pack.ok()) continue;
    const auto coverage = assets::checkSceneryTextures(pack.value, requests);
    if (!coverage.ok()) {
      std::printf("FAIL group %u coverage: %s\n", group, coverage.error.c_str());
      ++g_failures;
    } else {
      for (const assets::SceneryTextureCoverage& type : coverage.value) {
        ++typeChecks;
        sampled += type.sampledTexels;
        unwritten += type.unwrittenTexels;
        unwrittenPalettes += type.unwrittenPaletteEntries;
        if (type.unwrittenTexels != 0 || type.unwrittenPaletteEntries != 0) {
          std::printf("FAIL group %u type %u: %zu of %zu sampled texels and %zu palette entries not written by its own chain\n", group, type.type, type.unwrittenTexels, type.sampledTexels, type.unwrittenPaletteEntries);
          ++g_failures;
        }
      }
    }
    const auto lifted = assets::liftScenery(pack.value, requests, 4);
    if (!lifted.ok()) {
      std::printf("FAIL group %u scenery lift: %s\n", group, lifted.error.c_str());
      ++g_failures;
      continue;
    }
    // Every textured range of every part a type draws names a key the type's pictures hold (the scene refuses a key it lacks, which would end the load of the race).
    for (const assets::RenderSceneryType& type : lifted.value.types) {
      for (std::uint32_t i = 0; i < type.parts; ++i) {
        for (const assets::geometry::CarRange& range : lifted.value.parts[type.firstPart + i].mesh.ranges) {
          if (!range.draw.material.primitive.textured) continue;
          ++texturedRanges;
          if (type.textures.find(range.draw.material.texture) == nullptr) {
            std::printf("FAIL group %u type %u part %u: a textured range names a key the type's pictures lack\n", group, type.type, type.firstPart + i);
            ++g_failures;
          }
        }
      }
    }
  }
  std::printf("scenery types checked %zu (group x type), %zu texels sampled, %zu not written by the type's own chain, %zu palette entries not written; %zu textured ranges, each naming a picture its type holds\n", typeChecks, sampled, unwritten, unwrittenPalettes, texturedRanges);

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("ok\n");
  return 0;
}
