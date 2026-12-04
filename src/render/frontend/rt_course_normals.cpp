#include "render/frontend/rt_course_normals.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace kamata::render {

namespace {

struct PositionKey {
  std::uint32_t bits[3];
  bool operator==(const PositionKey& o) const { return bits[0] == o.bits[0] && bits[1] == o.bits[1] && bits[2] == o.bits[2]; }
};
struct PositionHash {
  std::size_t operator()(const PositionKey& k) const {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (std::uint32_t b : k.bits) {
      h ^= b;
      h *= 0x100000001b3ull;
      h ^= h >> 29;
    }
    return static_cast<std::size_t>(h);
  }
};

struct Vec3 {
  float x = 0, y = 0, z = 0;
};
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float lengthOf(Vec3 a) { return std::sqrt(dot(a, a)); }

// One smoothing group at a welded position: the sum of its faces' area-weighted normals, each aligned to the sign the group started with.
struct Group {
  Vec3 sum;
  float area = 0.0f;   // the faces' summed weight (twice the area)
};


// The vertices welded by exact position: `weld[v]` is the welded position index of vertex v.
struct Welding {
  std::vector<std::uint32_t> weld;
  std::uint32_t count = 0;
};

Welding weldByPosition(std::span<const std::array<float, 3>> positions) {
  const std::size_t vertexCount = positions.size();
  Welding result;
  result.weld.resize(vertexCount);
  std::unordered_map<PositionKey, std::uint32_t, PositionHash> byPosition;
  byPosition.reserve(vertexCount);
  std::uint32_t welded = 0;
  for (std::size_t v = 0; v < vertexCount; ++v) {
    PositionKey key;
    std::memcpy(key.bits, positions[v].data(), sizeof key.bits);
    const auto [at, inserted] = byPosition.emplace(key, welded);
    if (inserted) ++welded;
    result.weld[v] = at->second;
  }
  result.count = welded;
  return result;
}

// Each triangle's area-weighted normal (twice the area long), and its corners listed by welded position, in the triangles' order.
struct Faces {
  std::vector<Vec3> normal;
  std::vector<bool> usable;
  std::vector<std::uint32_t> cornersOfPosition;   // start of each welded position's corners in `corners` (welded + 1 entries)
  std::vector<std::uint32_t> corners;             // (triangle * 3 + corner)
};

Faces collectFaces(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangleIndices, const Welding& welding, CourseNormalStats& local) {
  const std::size_t vertexCount = positions.size();
  const std::size_t triangleCount = triangleIndices.size() / 3;
  const std::uint32_t welded = welding.count;
  Faces faces;
  faces.normal.resize(triangleCount);
  faces.usable.assign(triangleCount, false);
  faces.cornersOfPosition.assign(welded + 1, 0);
  for (std::size_t t = 0; t < triangleCount; ++t) {
    const std::uint32_t i0 = triangleIndices[t * 3], i1 = triangleIndices[t * 3 + 1], i2 = triangleIndices[t * 3 + 2];
    if (i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount) continue;
    const Vec3 a{positions[i0][0], positions[i0][1], positions[i0][2]}, b{positions[i1][0], positions[i1][1], positions[i1][2]}, c{positions[i2][0], positions[i2][1], positions[i2][2]};
    const Vec3 n = cross(b - a, c - a);
    if (!(lengthOf(n) > 1e-9f)) {
      ++local.degenerateTriangles;
      continue;
    }
    faces.normal[t] = n;
    faces.usable[t] = true;
    for (std::size_t k = 0; k < 3; ++k) ++faces.cornersOfPosition[welding.weld[triangleIndices[t * 3 + k]] + 1];
  }
  for (std::size_t p = 0; p < welded; ++p) faces.cornersOfPosition[p + 1] += faces.cornersOfPosition[p];
  faces.corners.resize(faces.cornersOfPosition[welded]);
  std::vector<std::uint32_t> fill(faces.cornersOfPosition.begin(), faces.cornersOfPosition.end() - 1);
  for (std::size_t t = 0; t < triangleCount; ++t) {
    if (!faces.usable[t]) continue;
    for (std::size_t k = 0; k < 3; ++k) faces.corners[fill[welding.weld[triangleIndices[t * 3 + k]]]++] = static_cast<std::uint32_t>(t * 3 + k);
  }
  return faces;
}

// The smoothing groups of each position: a face joins the first group its normal (as a line) is within the crease of, added with the sign that agrees with the group's; else it starts one. `groupOfCorner` is the
// group (an index into `groups`) of each triangle corner.
struct Grouping {
  std::vector<Group> groups;
  std::vector<std::uint32_t> groupOfCorner;
};

Grouping buildGroups(const Faces& faces, std::uint32_t welded, std::size_t triangleCount, float creaseCosine, CourseNormalStats& local) {
  Grouping grouping;
  std::vector<Group>& groups = grouping.groups;
  grouping.groupOfCorner.assign(triangleCount * 3, 0xFFFFFFFFu);
  for (std::uint32_t p = 0; p < welded; ++p) {
    const std::size_t first = groups.size();
    for (std::uint32_t e = faces.cornersOfPosition[p]; e < faces.cornersOfPosition[p + 1]; ++e) {
      const std::uint32_t triangle = faces.corners[e] / 3;
      const Vec3 n = faces.normal[triangle];
      const float weight = lengthOf(n);
      std::size_t joined = groups.size();
      float sign = 1.0f;
      for (std::size_t g = first; g < groups.size(); ++g) {
        const float along = dot(n, groups[g].sum);
        const float cosine = std::fabs(along) / (weight * lengthOf(groups[g].sum));
        if (cosine >= creaseCosine) {
          joined = g;
          sign = along < 0.0f ? -1.0f : 1.0f;
          break;
        }
      }
      if (joined == groups.size()) groups.emplace_back();
      Group& group = groups[joined];
      group.sum.x += sign * n.x;
      group.sum.y += sign * n.y;
      group.sum.z += sign * n.z;
      group.area += weight;
      grouping.groupOfCorner[faces.corners[e]] = static_cast<std::uint32_t>(joined);
    }
    if (groups.size() - first > 1) ++local.splitPositions;
  }
  return grouping;
}

// Each vertex takes the group that holds the most of its own faces' area.
std::vector<std::array<float, 3>> pickVertexNormals(std::span<const std::uint32_t> triangleIndices, std::size_t vertexCount, const Faces& faces, const Grouping& grouping, CourseNormalStats& local) {
  struct Tally {
    std::uint32_t group;
    float area;
  };
  const std::size_t triangleCount = triangleIndices.size() / 3;
  std::vector<std::uint32_t> cornersOfVertex(vertexCount + 1, 0);
  for (std::size_t t = 0; t < triangleCount; ++t) {
    if (!faces.usable[t]) continue;
    for (std::size_t k = 0; k < 3; ++k) ++cornersOfVertex[triangleIndices[t * 3 + k] + 1];
  }
  for (std::size_t v = 0; v < vertexCount; ++v) cornersOfVertex[v + 1] += cornersOfVertex[v];
  std::vector<std::uint32_t> vertexCorners(cornersOfVertex[vertexCount]);
  {
    std::vector<std::uint32_t> fill(cornersOfVertex.begin(), cornersOfVertex.end() - 1);
    for (std::size_t t = 0; t < triangleCount; ++t) {
      if (!faces.usable[t]) continue;
      for (std::size_t k = 0; k < 3; ++k) vertexCorners[fill[triangleIndices[t * 3 + k]]++] = static_cast<std::uint32_t>(t * 3 + k);
    }
  }
  std::vector<std::array<float, 3>> normals(vertexCount, std::array<float, 3>{0.0f, 0.0f, 0.0f});
  std::vector<Tally> tally;
  for (std::size_t v = 0; v < vertexCount; ++v) {
    tally.clear();
    for (std::uint32_t e = cornersOfVertex[v]; e < cornersOfVertex[v + 1]; ++e) {
      const std::uint32_t corner = vertexCorners[e];
      const std::uint32_t group = grouping.groupOfCorner[corner];
      const float weight = lengthOf(faces.normal[corner / 3]);
      auto found = std::find_if(tally.begin(), tally.end(), [&](const Tally& x) { return x.group == group; });
      if (found == tally.end()) tally.push_back({group, weight});
      else found->area += weight;
    }
    if (tally.empty()) continue;
    if (tally.size() > 1) ++local.straddlingVertices;
    std::size_t best = 0;
    for (std::size_t i = 1; i < tally.size(); ++i) {
      if (tally[i].area > tally[best].area) best = i;   // (a tie keeps the first: the triangles' order)
    }
    const Vec3 s = grouping.groups[tally[best].group].sum;
    const float length = lengthOf(s);
    if (length > 0.0f) normals[v] = {s.x / length, s.y / length, s.z / length};
  }
  return normals;
}

}  // namespace

std::vector<std::array<float, 3>> weldedVertexNormals(std::span<const std::array<float, 3>> positions, std::span<const std::uint32_t> triangleIndices, float creaseCosine, CourseNormalStats* stats) {
  const std::size_t vertexCount = positions.size();
  const std::size_t triangleCount = triangleIndices.size() / 3;
  CourseNormalStats local;
  local.vertices = vertexCount;
  local.triangles = triangleCount;

  const Welding welding = weldByPosition(positions);
  local.weldedPositions = welding.count;
  const Faces faces = collectFaces(positions, triangleIndices, welding, local);
  const Grouping grouping = buildGroups(faces, welding.count, triangleCount, creaseCosine, local);
  std::vector<std::array<float, 3>> normals = pickVertexNormals(triangleIndices, vertexCount, faces, grouping, local);
  if (stats != nullptr) *stats = local;
  return normals;
}

CourseNormalStats addCourseNormals(Scene& scene, float creaseCosine) {
  // The course's meshes in the order the blocks name them (each mesh once), their vertices one after the other.
  std::vector<std::size_t> meshes;
  std::vector<std::uint32_t> firstVertex(scene.meshes.size(), 0xFFFFFFFFu);
  std::uint32_t total = 0;
  for (const std::array<MeshDraws, 2>& block : scene.courseBlocks) {
    for (const MeshDraws& pass : block) {
      const auto mesh = static_cast<std::size_t>(pass.mesh);
      if (mesh >= scene.meshes.size() || firstVertex[mesh] != 0xFFFFFFFFu) continue;
      firstVertex[mesh] = total;
      total += static_cast<std::uint32_t>(scene.meshes[mesh].vertices.size());
      meshes.push_back(mesh);
    }
  }
  std::vector<std::array<float, 3>> positions;
  positions.reserve(total);
  for (std::size_t mesh : meshes) {
    for (const SceneVertex& v : scene.meshes[mesh].vertices) positions.push_back({v.position[0], v.position[1], v.position[2]});
  }
  // The triangles of the items that are not billboards, each triangle of a mesh once.
  std::vector<std::uint32_t> triangles;
  std::vector<std::vector<bool>> seen(scene.meshes.size());
  for (const std::array<MeshDraws, 2>& block : scene.courseBlocks) {
    for (const MeshDraws& pass : block) {
      const auto mesh = static_cast<std::size_t>(pass.mesh);
      if (mesh >= scene.meshes.size()) continue;
      const SceneMesh& m = scene.meshes[mesh];
      if (seen[mesh].empty()) seen[mesh].assign(m.indices.size() / 3, false);
      for (const MeshItem& item : pass.items) {
        if (item.indexCount < 3 || scene.materials[static_cast<std::size_t>(item.material)].billboard) continue;
        for (std::uint32_t i = item.firstIndex; i + 2 < item.firstIndex + item.indexCount && i + 2 < m.indices.size(); i += 3) {
          if (seen[mesh][i / 3]) continue;
          seen[mesh][i / 3] = true;
          for (std::uint32_t k = 0; k < 3; ++k) triangles.push_back(firstVertex[mesh] + m.indices[i + k]);
        }
      }
    }
  }
  CourseNormalStats stats;
  const std::vector<std::array<float, 3>> normals = weldedVertexNormals(positions, triangles, creaseCosine, &stats);
  // Only a vertex that a non-billboard triangle uses is written (a billboard's `normal` is its corner's offset).
  std::vector<bool> used(total, false);
  for (std::uint32_t index : triangles) used[index] = true;
  for (std::size_t mesh : meshes) {
    std::vector<SceneVertex>& vertices = scene.meshes[mesh].vertices;
    for (std::size_t v = 0; v < vertices.size(); ++v) {
      const std::uint32_t at = firstVertex[mesh] + static_cast<std::uint32_t>(v);
      if (!used[at]) continue;
      for (std::size_t k = 0; k < 3; ++k) vertices[v].normal[k] = normals[at][k];
    }
  }
  return stats;
}

}  // namespace kamata::render
