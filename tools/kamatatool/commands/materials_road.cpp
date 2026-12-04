#include "commands/materials_road.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "assets/course_pack.h"
#include "assets/geometry/texture_key_text.h"
#include "command.h"
#include "commands/frame_source.h"
#include "file_io.h"
#include "load/disc_game.h"
#include "parse_number.h"
#include "render/frontend/prepare_scene.h"

namespace kamata::tool {
namespace {

constexpr unsigned kLiftThreads = 4;
constexpr float kNodeScale = 16.0f;           // the ring's nodes are in 1/16 of the course's units (the game's `positionScale`, docs/behaviour/view.md 9): the scene's positions are the nodes' times this
constexpr float kRoadHeight = 12.0f;          // a triangle is on the road when its centre is this close (world units) to the ring's height there
constexpr float kUpFacing = 0.85f;            // and its normal is this close to vertical
constexpr float kRoadShare = 0.2f;            // a key is drivable when at least this share of the area of its up-facing triangles is on the road (a road key also paves the city's other streets, which the ring does not run along)
constexpr float kRoadDominance = 0.05f;       // and its road area is at least this share of the course's road area in all (a kerb or a wall atlas touches the road, it does not make it)
constexpr std::size_t kMinRoadTriangles = 4;

struct Options {
  std::string disc, out;
  std::size_t course = 0;
  bool all = false, haveCourse = false, stats = false;
  unsigned threads = kLiftThreads;
};

bool parseOptions(std::span<const std::string_view> args, Options& o) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string a(args[i]);
    const bool hasValue = i + 1 < args.size();
    const std::string_view value = hasValue ? args[i + 1] : std::string_view();
    if (a == "--all") o.all = true;
    else if (a == "--stats") o.stats = true;
    else if (a == "--out" && hasValue) o.out = std::string(value), ++i;
    else if (a == "--course" && hasValue) { if (!parseWholeNumber(value, o.course)) return false; o.haveCourse = true; ++i; }
    else if (a == "--threads" && hasValue) { if (!parseWholeNumber(value, o.threads)) return false; ++i; }
    else if (o.disc.empty() && a.rfind("--", 0) != 0) o.disc = a;
    else return false;
  }
  return !o.disc.empty() && o.all != o.haveCourse;
}

// One segment of the ring as a corridor: its two end points and its half widths.
struct Corridor {
  float ax, ay, az, dx, dy, dz, len2, left, right;
};

std::vector<Corridor> corridorsOf(const assets::CoursePack& pack) {
  std::vector<Corridor> out;
  const std::size_t n = pack.nodes.size();
  for (std::size_t i = 0; i < n && i < pack.segments.size(); ++i) {
    const auto& a = pack.nodes[i].point;
    const auto& b = pack.nodes[(i + 1) % n].point;
    const assets::CourseSegment& s = pack.segments[i];
    const float dx = (b[0] - a[0]) * kNodeScale, dy = (b[1] - a[1]) * kNodeScale, dz = (b[2] - a[2]) * kNodeScale;
    out.push_back({a[0] * kNodeScale, a[1] * kNodeScale, a[2] * kNodeScale, dx, dy, dz, dx * dx + dz * dz, s.leftWidth * kNodeScale, s.rightWidth * kNodeScale});
  }
  return out;
}

// Whether the point is on the road: in the plan within a segment's width of its centre line (the side picks the width), and within `kRoadHeight` of the line's height there.
bool onRoad(const std::vector<Corridor>& road, const float p[3]) {
  for (const Corridor& c : road) {
    if (c.len2 <= 0.0f) continue;
    const float t = ((p[0] - c.ax) * c.dx + (p[2] - c.az) * c.dz) / c.len2;
    if (t < 0.0f || t > 1.0f) continue;
    const float cross = c.dx * (p[2] - c.az) - c.dz * (p[0] - c.ax);
    const float lateral = cross / std::sqrt(c.len2);
    if (std::fabs(lateral) > (lateral >= 0.0f ? c.right : c.left)) continue;
    if (std::fabs(p[1] - (c.ay + c.dy * t)) <= kRoadHeight) return true;
  }
  return false;
}

// What a key's up-facing triangles came to.
struct KeyArea {
  double flat = 0, road = 0;
  std::size_t roadTriangles = 0;
};

// Adds every up-facing triangle of the course's draws to the area of its texture's key.
void measure(const render::Scene& scene, const std::vector<Corridor>& road, std::size_t keyCount, std::vector<KeyArea>& areas) {
  const auto visit = [&](const render::MeshDraws& draws) {
    const render::SceneMesh& mesh = scene.meshes[static_cast<std::size_t>(draws.mesh)];
    for (const render::MeshItem& item : draws.items) {
      const std::size_t t = static_cast<std::size_t>(scene.materials[static_cast<std::size_t>(item.material)].texture);
      if (t >= keyCount) continue;
      for (std::uint32_t k = 0; k + 2 < item.indexCount; k += 3) {
        const float* p0 = mesh.vertices[mesh.indices[item.firstIndex + k]].position;
        const float* p1 = mesh.vertices[mesh.indices[item.firstIndex + k + 1]].position;
        const float* p2 = mesh.vertices[mesh.indices[item.firstIndex + k + 2]].position;
        const float ux = p1[0] - p0[0], uy = p1[1] - p0[1], uz = p1[2] - p0[2], vx = p2[0] - p0[0], vy = p2[1] - p0[1], vz = p2[2] - p0[2];
        const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len <= 0.0f || std::fabs(ny) / len < kUpFacing) continue;
        const float centre[3] = {(p0[0] + p1[0] + p2[0]) / 3.0f, (p0[1] + p1[1] + p2[1]) / 3.0f, (p0[2] + p1[2] + p2[2]) / 3.0f};
        areas[t].flat += 0.5 * len;
        if (onRoad(road, centre)) areas[t].road += 0.5 * len, ++areas[t].roadTriangles;
      }
    }
  };
  for (const auto& passes : scene.courseBlocks)
    for (const render::MeshDraws& pass : passes) visit(pass);
}

core::Outcome<assets::CoursePack> packOf(load::DiscGame& game, std::size_t course) {
  using Result = core::Outcome<assets::CoursePack>;
  const assets::ReleaseInfo& release = game.release();
  if (course >= release.geometry.courseEntries.size()) return Result::failure("no such course");
  const std::uint32_t group = (release.geometry.courseEntries[course] - release.entries.courseFileFirst) / release.entries.coursesPerGroup;
  const auto file = game.files().archive().readUnpacked(release.entries.coursePackFirst + group);
  if (!file.ok()) return Result::failure(file.error);
  return assets::parseCoursePack(file.value, group);
}

bool roadCourse(const Options& o, load::DiscGame& game, std::size_t course, std::string& tsv) {
  auto source = loadFrameSource(o.disc, course, o.threads);
  if (!source.ok()) { std::fprintf(stderr, "kamatatool: course %zu: %s\n", course, source.error.c_str()); return false; }
  auto scene = render::prepareScene(source.value.assets);
  if (!scene.ok()) { std::fprintf(stderr, "kamatatool: course %zu: %s\n", course, scene.error.c_str()); return false; }
  const auto pack = packOf(game, course);
  if (!pack.ok()) { std::fprintf(stderr, "kamatatool: course %zu: the pack: %s\n", course, pack.error.c_str()); return false; }
  const std::vector<Corridor> road = corridorsOf(pack.value);
  const auto& keys = source.value.assets.courseTextures.keys();
  std::vector<KeyArea> areas(keys.size());
  measure(scene.value, road, keys.size(), areas);
  std::size_t drivable = 0;
  double roadArea = 0, totalRoad = 0;
  for (const KeyArea& a : areas) totalRoad += a.road;
  for (std::size_t t = 0; t < keys.size(); ++t) {
    const KeyArea& a = areas[t];
    if (a.roadTriangles < kMinRoadTriangles || a.road < kRoadShare * a.flat || a.road < kRoadDominance * totalRoad) continue;
    char numbers[64];
    std::snprintf(numbers, sizeof numbers, "%.0f\t%.2f", a.road, a.flat > 0 ? a.road / a.flat : 0.0);
    tsv += std::to_string(course) + '\t' + assets::geometry::textureKeyText(keys[t]) + '\t' + numbers + '\n';
    ++drivable;
    roadArea += a.road;
  }
  std::printf("course %zu: %zu ring segments, %zu of %zu keys drivable, %.0f area on the road\n", course, road.size(), drivable, keys.size(), roadArea);
  if (o.stats) {   // the keys with the most road area, drivable or not
    std::vector<std::size_t> order(keys.size());
    for (std::size_t t = 0; t < order.size(); ++t) order[t] = t;
    std::sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return areas[x].road > areas[y].road; });
    for (std::size_t r = 0; r < 8 && r < order.size(); ++r)
      std::printf("  road area %.0f of flat %.0f (%zu triangles): %s\n", areas[order[r]].road, areas[order[r]].flat, areas[order[r]].roadTriangles, assets::geometry::textureKeyText(keys[order[r]]).c_str());
  }
  if (o.stats && !road.empty()) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, nlo[3] = {1e30f, 1e30f, 1e30f}, nhi[3] = {-1e30f, -1e30f, -1e30f};
    for (const auto& passes : scene.value.courseBlocks)
      for (const render::MeshDraws& pass : passes)
        for (const render::SceneVertex& v : scene.value.meshes[static_cast<std::size_t>(pass.mesh)].vertices)
          for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.position[k]), hi[k] = std::max(hi[k], v.position[k]);
    const float* node[3] = {};
    for (const assets::CourseNode& n : pack.value.nodes)
      for (int k = 0; k < 3; ++k) nlo[k] = std::min(nlo[k], n.point[static_cast<std::size_t>(k)]), nhi[k] = std::max(nhi[k], n.point[static_cast<std::size_t>(k)]);
    (void)node;
    std::printf("  scene x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f; nodes (unscaled) x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f\n", static_cast<double>(lo[0]), static_cast<double>(hi[0]), static_cast<double>(lo[1]), static_cast<double>(hi[1]), static_cast<double>(lo[2]),
                static_cast<double>(hi[2]), static_cast<double>(nlo[0]), static_cast<double>(nhi[0]), static_cast<double>(nlo[1]), static_cast<double>(nhi[1]), static_cast<double>(nlo[2]), static_cast<double>(nhi[2]));
  }
  if (o.stats && !road.empty())
    std::printf("  segment 0: left %.1f right %.1f length %.1f, node y %.1f\n", static_cast<double>(road[0].left), static_cast<double>(road[0].right), std::sqrt(static_cast<double>(road[0].len2)), static_cast<double>(road[0].ay));
  return true;
}

}  // namespace

int runMaterialsRoad(std::span<const std::string_view> args) {
  Options o;
  if (!parseOptions(args, o)) {
    std::fputs(kRoadUsage, stderr);
    return kExitError;
  }
  auto game = load::DiscGame::open(o.disc);
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  std::size_t first = o.course, last = o.course + 1;
  if (o.all) first = 0, last = game.value->release().geometry.courseEntries.size();
  std::string tsv = "course\tkey\troad_area\tshare\n";
  for (std::size_t course = first; course < last; ++course)
    if (!roadCourse(o, *game.value, course, tsv)) return kExitError;
  if (!o.out.empty()) {
    if (auto written = writeFile(o.out, std::vector<std::uint8_t>(tsv.begin(), tsv.end())); !written.ok()) { std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str()); return kExitError; }
  }
  return kExitOk;
}

}  // namespace kamata::tool
