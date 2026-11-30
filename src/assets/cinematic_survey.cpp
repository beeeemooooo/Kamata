#include "assets/cinematic_survey.h"

#include <algorithm>
#include <string>

#include "assets/cinematic_cameras.h"
#include "assets/cinematic_city.h"
#include "assets/cinematic_script.h"
#include "assets/cinematic_shots.h"
#include "assets/cinematic_timeline.h"
#include "assets/geometry/geometry_hash.h"
#include "assets/r5_pack.h"
#include "core/float_bits.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kFirstTick = 366;  // the set-up ticks are 360 to 365 (`0x23DF50`); the script's first run is the next

bool sameNode(const CourseNode& a, const CourseNode& b) {
  if (a.point != b.point) return false;
  for (std::size_t i = 0; i < kCourseLanePoints; ++i) {
    if (a.lanePoints[i].offset != b.lanePoints[i].offset || a.lanePoints[i].flags != b.lanePoints[i].flags) return false;
  }
  return true;
}

bool sameSegment(const CourseSegment& a, const CourseSegment& b) {
  return a.lengthWord == b.lengthWord && a.roadAngle == b.roadAngle && a.leftWidth == b.leftWidth && a.rightWidth == b.rightWidth && a.leftRoom == b.leftRoom && a.rightRoom == b.rightRoom &&
         a.angle == b.angle && a.length == b.length && a.taper == b.taper && a.unread == b.unread;
}

const CinematicTimelineShot* shotNumbered(const CinematicTimeline& t, std::uint32_t number) {
  for (const CinematicTimelineShot& s : t.shots)
    if (s.shot == number) return &s;
  return nullptr;
}

// The nine anchors of the running game and the two totals (docs/behaviour/cinematic.md 1.3), checked against the timeline.
void checkAnchors(const CinematicTimeline& t, CinematicSurvey& out) {
  const auto add = [&out](const char* name, std::uint64_t measured, std::uint64_t found) { out.anchors.push_back({name, measured, found}); };
  const auto start = [&](std::uint32_t number) -> std::uint64_t {
    const CinematicTimelineShot* s = shotNumbered(t, number);
    return s ? s->firstTick : 0;
  };
  const CinematicTimelineShot* card3 = shotNumbered(t, 32);
  std::uint64_t firstCar = 0, lastCar = 0;
  for (const CinematicTimelineShot& s : t.shots) {
    if (s.cars == 0) continue;
    if (firstCar == 0) firstCar = s.firstTick;
    lastCar = s.lastTick();
  }
  add("shot_2_start", 846, start(2));
  add("card_0_start", 1383, start(6));
  add("first_car", 1503, firstCar);
  add("card_3_first", 2551, card3 ? card3->firstTick : 0);
  add("card_3_last", 2630, card3 ? card3->lastTick() : 0);
  add("last_car", 3002, lastCar);
  add("shot_37_start", 3003, start(37));
  add("shot_38_start", 3170, start(38));
  add("card_4_start", 3275, start(39));
  add("title_start", 3516, t.nextModeTick);
  add("camera_rows", 2529, t.cameraRows);
  add("three_d_ticks", 2549, t.threeDTicks);
}

}  // namespace

CinematicSurvey surveyCinematic(R5Archive& archive, const ExecutableImage& image, const ReleaseInfo& release, unsigned threads) {
  CinematicSurvey out;
  const auto fail = [&out](const std::string& what) {
    out.problems.push_back(what);
    return out;
  };

  const auto script = readCinematicScript(image, release);
  if (!script.ok()) return fail(script.error);
  out.scriptSteps = static_cast<std::uint32_t>(script.value.steps.size());

  const auto shots = readCinematicShots(image, release);
  if (!shots.ok()) return fail(shots.error);
  for (std::uint32_t shot = 0; shot < kCinematicShotSlots; ++shot) {
    if (shots.value.at(0, shot).present) ++out.shotTables;
  }
  out.views = kCinematicViews;

  const auto characterPack = archive.readUnpacked(release.cinematic.characterEntry);
  if (!characterPack.ok()) return fail(characterPack.error);
  const auto cameras = readCinematicCameras(characterPack.value);
  if (!cameras.ok()) return fail(cameras.error);
  std::uint64_t cameraDigest = core::kFnvOffset;
  for (const CinematicCameraTrack& track : cameras.value.tracks) {
    out.allTrackRows += static_cast<std::uint32_t>(track.rows.size());
    for (const CinematicCameraRow& row : track.rows) {
      const float words[10] = {row.eye[0], row.eye[1], row.eye[2], row.lens, row.target[0], row.target[1], row.target[2], row.reference[0], row.reference[1], row.reference[2]};
      for (const float w : words) {
        const std::uint32_t bits = core::floatToBits(w);
        cameraDigest = core::fnv1a64(&bits, sizeof bits, cameraDigest);
      }
    }
  }
  out.cameraDigest = cameraDigest;

  const auto timeline = buildCinematicTimeline(script.value, cameras.value, kFirstTick);
  if (!timeline.ok()) return fail(timeline.error);
  const CinematicTimeline& t = timeline.value;
  out.firstTick = kFirstTick;
  out.shots = static_cast<std::uint32_t>(t.shots.size());
  for (const CinematicTimelineShot& s : t.shots) (s.kind == CinematicShotKind::Camera ? out.cameraShots : out.cards)++;
  out.endTick = t.endTick;
  out.nextModeTick = t.nextModeTick;
  out.cameraRows = t.cameraRows;
  out.threeDTicks = t.threeDTicks;
  checkAnchors(t, out);

  const auto cityPack = archive.readUnpacked(release.cinematic.cityEntry);
  if (!cityPack.ok()) return fail(cityPack.error);
  const auto sections = splitCinematicCity(cityPack.value);
  if (!sections.ok()) return fail(sections.error);
  const auto city = liftCinematicCity(sections.value, threads);
  if (!city.ok()) return fail(city.error);
  for (std::uint32_t n = 0; n < kCinematicScenes; ++n) {
    bool seen = false;
    for (std::uint32_t m = 0; m < n && !seen; ++m) seen = std::ranges::equal(sections.value.skies[m], sections.value.skies[n]);
    if (!seen) ++out.citySkiesDistinct;
  }
  std::uint64_t digest = core::kFnvOffset;
  for (const CinematicScene& scene : city.value.scenes) {
    out.cityBlocks += static_cast<std::uint32_t>(scene.model.blocks.size());
    out.citySkyRecords += static_cast<std::uint32_t>(scene.sky.size());
    std::uint64_t hash = geometry::hashGeometry(scene.model);
    digest = core::fnv1a64(&hash, sizeof hash, digest);
    for (const geometry::PassGeometry& pass : scene.sky) {
      hash = geometry::hashGeometry(pass);
      digest = core::fnv1a64(&hash, sizeof hash, digest);
    }
  }
  out.cityDigest = digest;

  // The node table against group 2's own (the section of the pack at `coursePackFirst + 2`).
  const auto groupPack = archive.readUnpacked(release.entries.coursePackFirst + 2);
  if (!groupPack.ok()) return fail(groupPack.error);
  const auto groupSection = r5PackSection(groupPack.value, 0);
  if (!groupSection.ok()) return fail(groupSection.error);
  const auto group = parseCourseNodeTable(groupSection.value);
  if (!group.ok()) return fail("group 2's node table: " + group.error);
  out.cityNodes = static_cast<std::uint32_t>(city.value.nodes.nodes.size());
  if (group.value.nodes.size() != city.value.nodes.nodes.size()) return fail("the city's node table and group 2's differ in length");
  for (std::size_t i = 0; i < group.value.nodes.size(); ++i) {
    if (!sameNode(group.value.nodes[i], city.value.nodes.nodes[i])) ++out.cityNodesDifferent;
    if (!sameSegment(group.value.segments[i], city.value.nodes.segments[i])) ++out.citySegmentsDifferent;
  }
  return out;
}

}  // namespace kamata::assets
