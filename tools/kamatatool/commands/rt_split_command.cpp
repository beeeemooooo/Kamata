#include "commands/rt_split_command.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "assets/game_files.h"
#include "assets/geometry/course_geometry.h"
#include "assets/release.h"
#include "command.h"
#include "parse_number.h"

namespace kamata::tool {
namespace {

namespace geo = assets::geometry;
using Mesh = geo::Mesh<geo::CourseVertex>;

struct Variant {
  unsigned sub = 0;
  std::uint16_t entry = 0;
  geo::CourseGeometry course;
};

// The texture of each vertex of a mesh, as an index into `keys` (the first range that names the vertex wins; a vertex no range names, or an untextured one, is key 0).
std::vector<std::uint32_t> keysOf(const Mesh& mesh, std::map<geo::TextureKey, std::uint32_t>& keys) {
  std::vector<std::uint32_t> out(mesh.vertices.size(), 0);
  std::vector<bool> set(mesh.vertices.size(), false);
  for (const geo::DrawRange& range : mesh.ranges) {
    std::uint32_t id = 0;
    if (range.material.primitive.textured) {
      auto it = keys.try_emplace(range.material.texture, static_cast<std::uint32_t>(keys.size() + 1)).first;
      id = it->second;
    }
    for (std::uint32_t i = range.firstIndex; i < range.firstIndex + range.indexCount && i < mesh.indices.size(); ++i) {
      const std::uint32_t v = mesh.indices[i];
      if (v < out.size() && !set[v]) {
        out[v] = id;
        set[v] = true;
      }
    }
  }
  return out;
}

bool samePositions(const Mesh& a, const Mesh& b) {
  return a.vertices.size() == b.vertices.size() &&
         std::all_of(a.vertices.begin(), a.vertices.end(), [&](const geo::CourseVertex& v) { return std::memcmp(v.position, b.vertices[&v - a.vertices.data()].position, sizeof v.position) == 0; });
}

bool sameRanges(const Mesh& a, const Mesh& b) {
  if (a.ranges.size() != b.ranges.size()) return false;
  for (std::size_t i = 0; i < a.ranges.size(); ++i) {
    if (a.ranges[i].firstIndex != b.ranges[i].firstIndex || a.ranges[i].indexCount != b.ranges[i].indexCount || !(a.ranges[i].material == b.ranges[i].material)) return false;
  }
  return true;
}

std::uint64_t meshHash(const Mesh& m) {
  std::uint64_t h = 1469598103934665603ull;
  const auto mix = [&h](const void* data, std::size_t bytes) {
    const auto* p = static_cast<const unsigned char*>(data);
    for (std::size_t i = 0; i < bytes; ++i) h = (h ^ p[i]) * 1099511628211ull;
  };
  for (const geo::CourseVertex& v : m.vertices) mix(v.position, sizeof v.position);
  mix(m.indices.data(), m.indices.size() * sizeof(std::uint32_t));
  return h;
}

float luminance(const float c[4]) { return (c[0] + c[1] + c[2]) / 3.0f; }

float median(std::vector<float>& v) {
  if (v.empty()) return 0.0f;
  std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
  return v[v.size() / 2];
}

// Per texture: the values (ratios, or luminances) seen.
using KeyValues = std::map<std::uint32_t, std::vector<float>>;

struct Spread {
  std::uint64_t vertices = 0, within10 = 0, within20 = 0;
};

// How many of the values lie within `tolerance` (relative) of their texture's median; `perKey` receives each texture's figures.
Spread spreadOf(KeyValues& values, std::map<std::uint32_t, std::array<double, 3>>* perKey) {
  Spread s;
  for (auto& [key, v] : values) {
    const float m = median(v);
    std::uint64_t n10 = 0, n20 = 0;
    for (float x : v) {
      const float rel = m > 0.0f ? std::fabs(x - m) / m : 1e9f;
      if (rel <= 0.10f) ++n10;
      if (rel <= 0.20f) ++n20;
    }
    s.vertices += v.size();
    s.within10 += n10;
    s.within20 += n20;
    if (perKey) (*perKey)[key] = {static_cast<double>(m), static_cast<double>(n10) / static_cast<double>(v.size()), static_cast<double>(v.size())};
  }
  return s;
}

double share(std::uint64_t a, std::uint64_t b) { return b ? 100.0 * static_cast<double>(a) / static_cast<double>(b) : 0.0; }

struct Normals {
  std::uint64_t faces = 0, degenerate = 0, positions = 0, groups30 = 0, groups45 = 0, split30 = 0, split45 = 0;
  double area = 0, areaUp = 0, areaDown = 0, areaSide = 0;   // by the normal's y component: up above 0.7, down below -0.7 (the course's own axes), the rest side
};

struct PosKey {
  std::uint32_t x, y, z;
  bool operator==(const PosKey& o) const { return x == o.x && y == o.y && z == o.z; }
};
struct PosHash {
  std::size_t operator()(const PosKey& k) const { return (static_cast<std::size_t>(k.x) * 73856093u) ^ (static_cast<std::size_t>(k.y) * 19349663u) ^ (static_cast<std::size_t>(k.z) * 83492791u); }
};

struct Face {
  float n[3];   // unit
  float area;
};

// Area-weighted vertex normals over welded positions, smoothing groups by a greedy pass: a face joins the first group of its position whose accumulated normal is within the crease angle of the face's.
void addNormals(const Mesh& mesh, Normals& out) {
  std::unordered_map<PosKey, std::uint32_t, PosHash> weld;
  std::vector<std::uint32_t> id(mesh.vertices.size());
  for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
    PosKey k;
    std::memcpy(&k, mesh.vertices[i].position, sizeof k);
    id[i] = weld.try_emplace(k, static_cast<std::uint32_t>(weld.size())).first->second;
  }
  std::vector<std::vector<Face>> at(weld.size());
  for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
    const auto& p0 = mesh.vertices[mesh.indices[t]].position;
    const auto& p1 = mesh.vertices[mesh.indices[t + 1]].position;
    const auto& p2 = mesh.vertices[mesh.indices[t + 2]].position;
    const double ux = p1[0] - p0[0], uy = p1[1] - p0[1], uz = p1[2] - p0[2], vx = p2[0] - p0[0], vy = p2[1] - p0[1], vz = p2[2] - p0[2];
    const double cx = uy * vz - uz * vy, cy = uz * vx - ux * vz, cz = ux * vy - uy * vx;
    const double len = std::sqrt(cx * cx + cy * cy + cz * cz);
    ++out.faces;
    if (!(len > 1e-9)) {
      ++out.degenerate;
      continue;
    }
    Face f{{static_cast<float>(cx / len), static_cast<float>(cy / len), static_cast<float>(cz / len)}, static_cast<float>(len * 0.5)};
    out.area += f.area;
    if (std::fabs(f.n[1]) > 0.7f) out.areaUp += f.area;   // (up or down: the sign of a face's normal is not known, see addNormals)
    else out.areaSide += f.area;
    for (int c = 0; c < 3; ++c) at[id[mesh.indices[t + static_cast<std::size_t>(c)]]].push_back(f);
  }
  const float cos30 = std::cos(30.0f * 3.14159265f / 180.0f), cos45 = std::cos(45.0f * 3.14159265f / 180.0f);
  for (auto& faces : at) {
    if (faces.empty()) continue;
    ++out.positions;
    std::sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.area > b.area; });
    for (int which = 0; which < 2; ++which) {
      const float cosine = which == 0 ? cos30 : cos45;
      std::vector<std::array<float, 3>> groups;
      for (const Face& f : faces) {
        bool joined = false;
        for (auto& g : groups) {
          const float gl = std::sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
          // (A strip's triangles alternate in winding, so a face's normal has no reliable sign: the test and the sum are over the line, the face's normal flipped to the group's side.)
          const float along = gl > 0 ? (g[0] * f.n[0] + g[1] * f.n[1] + g[2] * f.n[2]) / gl : 0.0f;
          if (gl > 0 && std::fabs(along) >= cosine) {
            const float sign = along < 0 ? -1.0f : 1.0f;
            for (int c = 0; c < 3; ++c) g[static_cast<std::size_t>(c)] += sign * f.n[c] * f.area;
            joined = true;
            break;
          }
        }
        if (!joined) groups.push_back({f.n[0] * f.area, f.n[1] * f.area, f.n[2] * f.area});
      }
      (which == 0 ? out.groups30 : out.groups45) += groups.size();
      if (groups.size() > 1) ++(which == 0 ? out.split30 : out.split45);
    }
  }
}

// The first variant's non-empty passes by the hash of their positions and indices, each with the exact matches still to be taken (the variants do not keep the same number of blocks, so a block is matched by what it
// holds, not by its place).
using PassIndex = std::unordered_map<std::uint64_t, std::vector<const Mesh*>>;

// What the variant pairing measured of one variant against the first.
struct PairingResult {
  std::uint64_t passes = 0, matched = 0, unmatched = 0, vertsA = 0, vertsB = 0, vertsMatched = 0;
  std::uint64_t alphaSame = 0, alphaTotal = 0, aligned = 0;
  KeyValues ratios;   // per texture: variant luminance over the first variant's, at the matched vertices
};

// The first variant's passes indexed by hash; counts its vertices into `result.vertsA`.
PassIndex indexPasses(const Variant& base, PairingResult& result) {
  PassIndex byHash;
  for (const geo::CourseBlock& block : base.course.blocks) {
    for (const geo::PassGeometry& pass : block.passes) {
      if (!pass.mesh.vertices.empty()) byHash[meshHash(pass.mesh)].push_back(&pass.mesh);
      result.vertsA += pass.mesh.vertices.size();
    }
  }
  return byHash;
}

// The unused pass of `index` equal to `o` in counts, positions, indices, draw ranges and textures, taken out of the index; null when there is none.
const Mesh* takeMatch(PassIndex& index, const Mesh& o) {
  auto it = index.find(meshHash(o));
  if (it == index.end()) return nullptr;
  for (std::size_t c = 0; c < it->second.size(); ++c) {
    const Mesh& a = *it->second[c];
    if (a.vertices.size() == o.vertices.size() && a.indices == o.indices && samePositions(a, o) && sameRanges(a, o)) {
      it->second.erase(it->second.begin() + static_cast<std::ptrdiff_t>(c));
      return &a;
    }
  }
  return nullptr;
}

// (1): each non-empty pass of `other` is matched to the first variant's by what it holds; the matched vertices give the colour ratios and the alpha agreement.
PairingResult pairVariants(const Variant& base, const Variant& other, std::map<geo::TextureKey, std::uint32_t>& keys) {
  PairingResult r;
  PassIndex byHash = indexPasses(base, r);
  for (const geo::CourseBlock& block : other.course.blocks) {
    for (const geo::PassGeometry& pass : block.passes) {
      const Mesh& o = pass.mesh;
      r.vertsB += o.vertices.size();
      if (o.vertices.empty()) continue;
      ++r.passes;
      const Mesh* match = takeMatch(byHash, o);
      if (!match) {
        ++r.unmatched;
        continue;
      }
      ++r.matched;
      r.vertsMatched += o.vertices.size();
      const auto k = keysOf(*match, keys);
      for (std::size_t i = 0; i < o.vertices.size(); ++i) {
        const float la = luminance(match->vertices[i].colour), lo = luminance(o.vertices[i].colour);
        ++r.alphaTotal;
        r.alphaSame += match->vertices[i].colour[3] == o.vertices[i].colour[3];
        if (la > 0.02f) {
          r.ratios[k[i]].push_back(lo / la);
          ++r.aligned;
        }
      }
    }
  }
  return r;
}

// The median of all the values of `values` and how many lie within a tenth of it.
struct GlobalSpread {
  float median = 0.0f;
  std::uint64_t within = 0, count = 0;
};

GlobalSpread globalSpreadOf(const KeyValues& values) {
  std::vector<float> all;
  for (const auto& [key, v] : values) all.insert(all.end(), v.begin(), v.end());
  GlobalSpread g;
  g.median = median(all);
  g.count = all.size();
  for (float r : all) g.within += std::fabs(r - g.median) <= 0.10f * g.median;
  return g;
}

// (3) the spread of the vertex colours within a texture, one line per variant.
void printColourSpread(const std::vector<Variant>& variants) {
  for (const Variant& v : variants) {
    std::map<geo::TextureKey, std::uint32_t> keys;
    KeyValues lum;
    for (const geo::CourseBlock& block : v.course.blocks) {
      for (const geo::PassGeometry& pass : block.passes) {
        const auto k = keysOf(pass.mesh, keys);
        for (std::size_t i = 0; i < pass.mesh.vertices.size(); ++i) {
          const float l = luminance(pass.mesh.vertices[i].colour);
          if (l > 0.02f) lum[k[i]].push_back(l);
        }
      }
    }
    const Spread s = spreadOf(lum, nullptr);
    std::printf("   s%u colour within its texture's median: 10%% %.1f %%, 20%% %.1f %% of %llu vertices (%zu textures)\n", v.sub, share(s.within10, s.vertices), share(s.within20, s.vertices),
                static_cast<unsigned long long>(s.vertices), keys.size());
  }
}

// The first variant's vertices by position: each position's (texture, luminance) entries.
using BasePoints = std::unordered_map<PosKey, std::vector<std::pair<std::uint32_t, float>>, PosHash>;

BasePoints pointsOf(const Variant& base, std::map<geo::TextureKey, std::uint32_t>& keys) {
  BasePoints basePoints;
  for (const geo::CourseBlock& block : base.course.blocks) {
    for (const geo::PassGeometry& pass : block.passes) {
      const auto k = keysOf(pass.mesh, keys);
      for (std::size_t i = 0; i < pass.mesh.vertices.size(); ++i) {
        PosKey pk;
        std::memcpy(&pk, pass.mesh.vertices[i].position, sizeof pk);
        basePoints[pk].push_back({k[i], luminance(pass.mesh.vertices[i].colour)});
      }
    }
  }
  return basePoints;
}

// (2) by position: are the same points there, even where the packing differs? A vertex of the variant is matched to the first variant's vertices at the same position with the same texture.
void printPositionMatch(const Variant& base, const Variant& other, std::map<geo::TextureKey, std::uint32_t>& keys) {
  const BasePoints basePoints = pointsOf(base, keys);
  std::uint64_t total = 0, positionFound = 0, textureFound = 0;
  KeyValues byPos;
  for (const geo::CourseBlock& block : other.course.blocks) {
    for (const geo::PassGeometry& pass : block.passes) {
      const auto k = keysOf(pass.mesh, keys);
      for (std::size_t i = 0; i < pass.mesh.vertices.size(); ++i) {
        ++total;
        PosKey pk;
        std::memcpy(&pk, pass.mesh.vertices[i].position, sizeof pk);
        auto it = basePoints.find(pk);
        if (it == basePoints.end()) continue;
        ++positionFound;
        double sum = 0;
        int n = 0;
        for (const auto& e : it->second) {
          if (e.first == k[i]) {
            sum += e.second;
            ++n;
          }
        }
        if (n == 0) continue;
        ++textureFound;
        const float lo = luminance(pass.mesh.vertices[i].colour);
        if (sum / n > 0.02) byPos[k[i]].push_back(lo / static_cast<float>(sum / n));
      }
    }
  }
  const GlobalSpread g = globalSpreadOf(byPos);
  const Spread s = spreadOf(byPos, nullptr);
  std::printf("      by position: %.1f %% of s%u's vertices sit at a position of s%u, %.1f %% at one with the same texture; their colour ratio: median %.3f, within 10 %% of their texture's median %.1f %%, within 20 %% %.1f %%, within 10 %% of the global median %.1f %% (%llu vertices)\n",
              share(positionFound, total), other.sub, base.sub, share(textureFound, total), g.median, share(s.within10, s.vertices), share(s.within20, s.vertices), share(g.within, g.count),
              static_cast<unsigned long long>(s.vertices));
}

// The totals over every pair of every group.
struct SplitTotals {
  std::uint64_t aligned = 0, within10 = 0, pairs = 0, pairsSame = 0;
};

void printPairing(const Variant& base, const Variant& other, const PairingResult& r, SplitTotals& totals) {
  ++totals.pairs;
  const bool identical = base.course.blocks.size() == other.course.blocks.size() && r.unmatched == 0 && r.vertsA == r.vertsB;
  totals.pairsSame += identical;
  std::printf("   s%u against s%u: blocks %zu / %zu; non-empty passes of s%u %llu, matched exactly (positions, indices, ranges, textures) %llu = %.1f %%; vertices %llu of %llu matched (%.1f %%), s%u has %llu, s%u has %llu%s\n",
              other.sub, base.sub, base.course.blocks.size(), other.course.blocks.size(), other.sub, static_cast<unsigned long long>(r.passes), static_cast<unsigned long long>(r.matched), share(r.matched, r.passes),
              static_cast<unsigned long long>(r.vertsMatched), static_cast<unsigned long long>(r.vertsB), share(r.vertsMatched, r.vertsB), base.sub, static_cast<unsigned long long>(r.vertsA), other.sub,
              static_cast<unsigned long long>(r.vertsB), identical ? "  SAME GEOMETRY" : "  DIFFERENT GEOMETRY");
}

// The ratio statistics of a pairing: the global figures, the five biggest textures, and the TSV rows.
void printRatioStats(const Variant& base, const Variant& other, int group, PairingResult& r, SplitTotals& totals, std::FILE* tsv) {
  std::map<std::uint32_t, std::array<double, 3>> perKey;
  const GlobalSpread g = globalSpreadOf(r.ratios);
  const Spread s = spreadOf(r.ratios, &perKey);
  totals.aligned += s.vertices;
  totals.within10 += s.within10;
  std::printf("      colour ratio s%u/s%u over %llu aligned vertices: within 10 %% of their texture's median ratio: %.1f %%; within 20 %%: %.1f %%; global median ratio %.3f, within 10 %% of it: %.1f %%; alpha equal: %.1f %%\n",
              other.sub, base.sub, static_cast<unsigned long long>(s.vertices), share(s.within10, s.vertices), share(s.within20, s.vertices), g.median, share(g.within, g.count), share(r.alphaSame, r.alphaTotal));
  // The textures that hold most vertices: their median ratio and consistency.
  std::vector<std::pair<std::uint32_t, std::array<double, 3>>> rows(perKey.begin(), perKey.end());
  std::sort(rows.begin(), rows.end(), [](const auto& x, const auto& y) { return x.second[2] > y.second[2]; });
  for (std::size_t i = 0; i < rows.size() && i < 5; ++i) std::printf("      texture #%u: %.0f vertices, median ratio %.3f, %.1f %% within 10 %%\n", rows[i].first, rows[i].second[2], rows[i].second[0], 100.0 * rows[i].second[1]);
  if (tsv) {
    for (const auto& [key, f] : perKey) std::fprintf(tsv, "%d\ts%u/s%u\t#%u\t%.0f\t%.4f\t%.4f\n", group, other.sub, base.sub, key, f[2], f[0], f[1]);
  }
}

// (4) normals of the first variant (a variant with the same geometry has the same normals).
void printNormals(const Variant& base) {
  Normals n;
  for (const geo::CourseBlock& block : base.course.blocks) {
    for (const geo::PassGeometry& pass : block.passes) addNormals(pass.mesh, n);
  }
  std::printf("   normals (s%u): %llu faces, %.2f %% degenerate; %llu welded positions; smoothing groups per position at 30 degrees %.3f (%.1f %% of positions split), at 45 degrees %.3f (%.1f %% split); area of faces with |normal.y| above 0.7 (floors and ceilings) %.1f %%, the rest %.1f %%\n",
              base.sub, static_cast<unsigned long long>(n.faces), share(n.degenerate, n.faces), static_cast<unsigned long long>(n.positions), n.positions ? static_cast<double>(n.groups30) / static_cast<double>(n.positions) : 0.0,
              share(n.split30, n.positions), n.positions ? static_cast<double>(n.groups45) / static_cast<double>(n.positions) : 0.0, share(n.split45, n.positions), 100.0 * n.areaUp / std::max(n.area, 1e-9),
              100.0 * n.areaSide / std::max(n.area, 1e-9));
}

// Lifts every variant of `group` (a course of the group that the release lists); false, with a message, when one cannot be read.
bool loadVariants(assets::GameFiles& game, int group, std::vector<Variant>& variants) {
  const assets::ReleaseInfo& release = game.release();
  for (unsigned sub = 0; sub < release.entries.coursesPerGroup; ++sub) {
    auto index = assets::courseIndexOf(release, group, static_cast<std::int32_t>(sub));
    if (!index.ok()) continue;
    Variant v;
    v.sub = sub;
    v.entry = release.geometry.courseEntries[index.value];
    auto bytes = game.archive().readUnpacked(v.entry);
    if (!bytes.ok()) {
      std::fprintf(stderr, "kamatatool: entry %u: %s\n", v.entry, bytes.error.c_str());
      return false;
    }
    auto lifted = geo::liftCourse(geo::FileView::stored(bytes.value), 4);
    if (!lifted.ok()) {
      std::fprintf(stderr, "kamatatool: entry %u: %s\n", v.entry, lifted.error.c_str());
      return false;
    }
    v.course = std::move(lifted.value);
    variants.push_back(std::move(v));
  }
  return true;
}

// Every measurement of one group: the colour spread of each variant, each later variant against the first (pairing, position match, ratio statistics), the normals of the first.
void measureGroup(int group, const std::vector<Variant>& variants, SplitTotals& totals, std::FILE* tsv) {
  std::printf("== group %d: variants", group);
  for (const Variant& v : variants) std::printf(" s%u (entry %u, %zu blocks)", v.sub, v.entry, v.course.blocks.size());
  std::printf("\n");
  printColourSpread(variants);
  const Variant& base = variants.front();
  for (std::size_t vi = 1; vi < variants.size(); ++vi) {
    const Variant& other = variants[vi];
    std::map<geo::TextureKey, std::uint32_t> keys;
    PairingResult pairing = pairVariants(base, other, keys);
    printPositionMatch(base, other, keys);
    printPairing(base, other, pairing, totals);
    if (pairing.aligned > 0) printRatioStats(base, other, group, pairing, totals, tsv);
  }
  printNormals(base);
}

struct SplitOptions {
  std::string disc, tsvPath;
  int onlyGroup = -1;
};

// The command line; false (with the usage or a message) when it is not one.
bool parseSplitOptions(std::span<const std::string_view> args, SplitOptions& o) {
  const char* usage = "usage: kamatatool rt-split <disc: CHD or folder> [--group G] [--out file.tsv]\n";
  if (args.empty()) {
    std::fprintf(stderr, "%s", usage);
    return false;
  }
  o.disc = std::string(args[0]);
  for (std::size_t i = 1; i < args.size(); ++i) {
    if (args[i] == "--group" && i + 1 < args.size()) {
      int v = 0;
      if (!parseWholeNumber(args[++i], v)) return false;
      o.onlyGroup = static_cast<int>(v);
    } else if (args[i] == "--out" && i + 1 < args.size()) {
      o.tsvPath = std::string(args[++i]);
    } else {
      std::fprintf(stderr, "kamatatool: unknown argument '%s'\n%s", std::string(args[i]).c_str(), usage);
      return false;
    }
  }
  return true;
}

}  // namespace

int runRtSplit(std::span<const std::string_view> args) {
  SplitOptions options;
  if (!parseSplitOptions(args, options)) return kExitError;
  auto game = assets::GameFiles::open(std::filesystem::path(options.disc));
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  std::FILE* tsv = options.tsvPath.empty() ? nullptr : std::fopen(options.tsvPath.c_str(), "w");
  if (tsv) std::fprintf(tsv, "group\tvariant\ttexture\tvertices\tmedian_ratio\tshare_within_10pct\n");
  SplitTotals totals;
  for (int group = 0; group < 8; ++group) {
    if (options.onlyGroup >= 0 && group != options.onlyGroup) continue;
    std::vector<Variant> variants;
    if (!loadVariants(*game.value, group, variants)) return kExitError;
    if (variants.empty()) continue;
    measureGroup(group, variants, totals, tsv);
  }
  std::printf("== total: variant pairs with the same geometry %llu of %llu; aligned vertices %llu, %.1f %% within 10 %% of their texture's median ratio\n", static_cast<unsigned long long>(totals.pairsSame),
              static_cast<unsigned long long>(totals.pairs), static_cast<unsigned long long>(totals.aligned), share(totals.within10, totals.aligned));
  if (tsv) std::fclose(tsv);
  return kExitOk;
}

}  // namespace kamata::tool
