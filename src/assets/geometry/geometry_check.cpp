#include "assets/geometry/geometry_check.h"

#include <cmath>

namespace kamata::assets::geometry {
namespace {

template <class Vertex>
void checkFinite(const std::vector<Vertex>& vertices, std::vector<std::string>& problems) {
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    const Vertex& v = vertices[i];
    bool finite = true;
    for (float f : v.position) finite &= std::isfinite(f);
    for (float f : v.colour) finite &= std::isfinite(f);
    for (float f : v.uv) finite &= std::isfinite(f);
    if constexpr (requires { v.normal; }) {
      for (float f : v.normal) finite &= std::isfinite(f);
    }
    if (!finite) {
      problems.push_back("vertex " + std::to_string(i) + " has a value that is not finite");
      return;
    }
  }
}

template <class RangeList, class FirstOf, class CountOf>
void checkRanges(const RangeList& ranges, std::size_t vertexCount, const std::vector<std::uint32_t>& indices, FirstOf firstOf, CountOf countOf,
                 std::vector<std::string>& problems) {
  const std::size_t indexCount = indices.size();
  if (indexCount % 3 != 0) problems.push_back("the index list is not a whole number of triangles");
  for (std::uint32_t i : indices) {
    if (i >= vertexCount) {
      problems.push_back("an index (" + std::to_string(i) + ") names no vertex (" + std::to_string(vertexCount) + " vertices)");
      break;
    }
  }
  std::size_t next = 0;
  for (std::size_t r = 0; r < ranges.size(); ++r) {
    if (firstOf(ranges[r]) != next) {
      problems.push_back("range " + std::to_string(r) + " does not start where the one before ends");
      return;
    }
    if (countOf(ranges[r]) % 3 != 0) {
      problems.push_back("range " + std::to_string(r) + " is not a whole number of triangles");
      return;
    }
    next += countOf(ranges[r]);
  }
  if (next != indexCount) problems.push_back("the ranges cover " + std::to_string(next) + " indices of " + std::to_string(indexCount));
}

}  // namespace

std::vector<std::string> checkInvariants(const PassGeometry& pass) {
  std::vector<std::string> problems;
  const auto& m = pass.mesh;
  checkFinite(m.vertices, problems);
  checkRanges(m.ranges, m.vertices.size(), m.indices, [](const DrawRange& r) { return r.firstIndex; },
              [](const DrawRange& r) { return r.indexCount; }, problems);
  std::size_t strips = 0, billboards = 0, redraws = 0, glows = 0, sprites = 0;
  for (const BatchRef& o : pass.order) {
    strips += o.kind == BatchKind::Strips;
    billboards += o.kind == BatchKind::Billboards;
    redraws += o.kind == BatchKind::Redraw;
    glows += o.kind == BatchKind::Glow;
    sprites += o.kind == BatchKind::Sprite;
  }
  if (strips != m.ranges.size() || billboards != pass.billboards.size() || redraws != pass.redraws.size() || glows != pass.glows.size() ||
      sprites != pass.sprites.size()) {
    problems.push_back("the batch order does not account for the strips, billboards, redraws, glows and sprites");
  }
  for (const RedrawBatch& r : pass.redraws) {
    if (r.redraws >= 0 && static_cast<std::size_t>(r.redraws) >= pass.order.size()) {
      problems.push_back("a redraw names a batch that does not exist");
      continue;
    }
    // The redraw's texture coordinates are one for each vertex of the strip batch it redraws: the draw gives the same triangles new coordinates. A redraw of a batch that is not strips redraws nothing.
    const auto base = redrawnBatch(pass, r);
    if (base && !m.ranges.empty() && m.ranges[pass.order[*base].item].indexCount != 0 && !redrawCovers(pass, m.ranges[pass.order[*base].item], r)) {
      problems.push_back("a redraw's texture coordinates do not cover the vertices of the batch it redraws");
    }
  }
  return problems;
}

std::vector<std::string> checkInvariants(const CarPart& part) {
  std::vector<std::string> problems;
  const CarMesh& m = part.mesh;
  checkFinite(m.vertices, problems);
  checkRanges(m.ranges, m.vertices.size(), m.indices, [](const CarRange& r) { return r.draw.firstIndex; },
              [](const CarRange& r) { return r.draw.indexCount; }, problems);
  return problems;
}

std::vector<std::string> checkCarModel(const CarModel& model, const CarLodTables& tables, unsigned modelNumber) {
  const NamedPartCounts named = namedPartCounts(tables, modelNumber);
  std::vector<std::string> problems;
  if (model.body.size() != named.body) {
    problems.push_back("the body set has " + std::to_string(model.body.size()) + " parts, the levels of detail name " + std::to_string(named.body));
  }
  if (model.wheels.size() != named.wheels) {
    problems.push_back("the wheel set has " + std::to_string(model.wheels.size()) + " parts, the levels of detail name " + std::to_string(named.wheels));
  }
  return problems;
}

}  // namespace kamata::assets::geometry
