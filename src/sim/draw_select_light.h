#pragma once
// A car's light and tint (docs/behaviour/draw-select.md 4; ledger `docs/ledger/select-ledger.tsv`): 0x22AC88 with 0x22A888, 0x22AA48, 0x22ABF8 and 0x22AC08. Where the car is on
// the course (its node, how far across the road it is, a blend of its own) picks two records of each of the course's two light tables by run-length tables, weighs them by
// nibble tables at five stations across the road, and blends them; the tint is made from the result. Pure functions over `LightData`; nothing here knows an address.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "sim/draw_data.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// What a car is lit with: the two matrices the original leaves at 0x1DE0EB0 (directions) and 0x1DE0D60 (colours) for its draw, and the tint it keeps at +0x460 (`Car::tint`: the
// three colour values particles are made with, and a fourth lane the original also stores).
struct CarLight {
  core::Mat4 directions;
  core::Mat4 colours;
  std::array<std::int32_t, 4> tint{};
};

namespace light_detail {

// 0x22A888, one run-length table: the pairs (value, length) cover the nodes in turn; the values of the run holding `node` and of the run holding the next node (the first
// run's, past the last node). A node outside the table is the original's read past its end: refused.
struct RunValues {
  std::uint32_t at = 0;
  std::uint32_t next = 0;
};

inline RunValues runValues(const std::vector<std::uint8_t>& table, std::uint32_t nodeCount, std::uint32_t node) {
  if (nodeCount == 0 || node >= nodeCount || table.size() < 2) throw SimFault("light 0x22A888: a node outside the course");
  std::size_t entry = 0;
  std::uint32_t end = table[1];
  while (end <= node) {
    if (entry + 3 >= table.size()) throw SimFault("light 0x22A888: the run table ends before the node");
    entry += 2;
    end += table[entry + 1];
  }
  RunValues out;
  out.at = table[entry];
  if (node + 1 < end) out.next = table[entry];
  else if (node + 1 == nodeCount) out.next = table[0];
  else if (entry + 2 < table.size()) out.next = table[entry + 2];
  else throw SimFault("light 0x22A888: the run table ends before the next node");
  return out;
}

// 0x22AA48: the weights of one station at a node and at the next (the first node after the last): a nibble over 15.
struct StationWeights {
  float at = 0;
  float next = 0;
};

inline StationWeights stationWeights(const std::vector<std::uint8_t>& table, std::uint32_t nodeCount, std::uint32_t node) {
  const std::size_t byte = node / 2;
  const bool last = node + 1 == nodeCount;
  if (node >= nodeCount || byte >= table.size() || (!last && (node & 1) != 0 && byte + 1 >= table.size())) throw SimFault("light 0x22AA48: a node outside the station table");
  std::uint32_t atNibble, nextNibble;
  if (node + 1 == nodeCount) {
    atNibble = (node & 1) == 0 ? table[byte] & 0xFu : static_cast<std::uint32_t>(table[byte] >> 4);
    nextNibble = table[0] & 0xFu;
  } else if ((node & 1) == 0) {
    atNibble = table[byte] & 0xFu;
    nextNibble = static_cast<std::uint32_t>(table[byte] >> 4);
  } else {
    atNibble = static_cast<std::uint32_t>(table[byte] >> 4);
    nextNibble = table[byte + 1] & 0xFu;
  }
  return {static_cast<float>(atNibble) / 15.0f, static_cast<float>(nextNibble) / 15.0f};
}

// 0x22ABF8.
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }

// 0x22AC08: every lane of the four rows of `a` times (1 - t) plus the same of `b` times t, t held at 1.
inline core::Mat4 blend(float t, const core::Mat4& a, const core::Mat4& b) {
  if (1.0f < t) t = 1.0f;
  const float rest = 1.0f - t;
  core::Mat4 out;
  for (int row = 0; row < 4; ++row) {
    const core::Vec4& p = a.row[row];
    const core::Vec4& q = b.row[row];
    out.row[row] = {p.x * rest + q.x * t, p.y * rest + q.y * t, p.z * rest + q.z * t, p.w * rest + q.w * t};
  }
  return out;
}

inline const core::Mat4& record(const std::vector<core::Mat4>& table, std::uint32_t index) {
  if (index >= table.size()) throw SimFault("light 0x22AC88: a record the light table does not have");
  return table[index];
}

// The tint, from the vector unit's sequence at the end of 0x22AC88: the colours' fourth row plus its first three rows scaled by what the directions' fourth row has over its second
// (held at zero), held at 1 in every lane, times the tint scale, cut to integers.
inline std::array<std::int32_t, 4> tintOf(const core::Mat4& directions, const core::Mat4& colours, const core::Vec4& scale) {
  const auto above = [&](float a, float b) { return a - b > 0.0f ? a - b : 0.0f; };   // the vector unit's max against zero of the difference
  const float mx = above(directions.row[3].x, directions.row[1].x);
  const float my = above(directions.row[3].y, directions.row[1].y);
  const float mz = above(directions.row[3].z, directions.row[1].z);
  const auto lane = [&](float c0, float c1, float c2, float c3) {
    float sum = c3;
    sum = c0 * mx + sum;
    sum = c1 * my + sum;
    sum = c2 * mz + sum;
    return sum < 1.0f ? sum : 1.0f;
  };
  const core::Vec4& r0 = colours.row[0];
  const core::Vec4& r1 = colours.row[1];
  const core::Vec4& r2 = colours.row[2];
  const core::Vec4& r3 = colours.row[3];
  const core::Vec4 mixed{lane(r0.x, r1.x, r2.x, r3.x), lane(r0.y, r1.y, r2.y, r3.y), lane(r0.z, r1.z, r2.z, r3.z), lane(r0.w, r1.w, r2.w, r3.w)};
  return core::toIntegers(core::multiply(scale, mixed));
}

}  // namespace light_detail

// 0x22AC88: the light of a car at `node`, `acrossOverWidth` (`Car::acrossOverWidth`, +0x1D4: the distance across the road over the width of its side) and `carFraction` (+0x1D0).
// The node count is the light data's own (the course's, 0x334D44: the step checks they agree). The lateral position `t = 2 x` picks the pair of stations: below -1 stations 0 and 1, below 0 stations 1 and 2, below 1 stations 2 and 3,
// else 3 and 4, with `t` shifted into 0 to 1 by the pair.
inline CarLight carLight(const LightData& light, std::uint32_t node, float acrossOverWidth, float carFraction) {
  using namespace light_detail;
  const std::uint32_t nodeCount = light.nodeCount;
  float t = acrossOverWidth + acrossOverWidth;
  const RunValues first = runValues(light.runsA, nodeCount, node);
  const RunValues second = runValues(light.runsB, nodeCount, node);
  std::size_t lowStation, highStation;
  if (t < -1.0f) {
    t = t + 2.0f;
    lowStation = 0, highStation = 1;
  } else if (t < 0.0f) {
    t = t + 1.0f;
    lowStation = 1, highStation = 2;
  } else if (t < 1.0f) {
    lowStation = 2, highStation = 3;
  } else {
    t = t - 1.0f;
    lowStation = 3, highStation = 4;
  }
  const StationWeights low = stationWeights(light.stations[lowStation], nodeCount, node);
  const StationWeights high = stationWeights(light.stations[highStation], nodeCount, node);
  const float atNode = lerp(low.at, high.at, t);
  const float atNext = lerp(low.next, high.next, t);
  const core::Mat4 dirNode = blend(atNode, record(light.directions, first.at), record(light.directions, second.at));
  const core::Mat4 dirNext = blend(atNext, record(light.directions, first.next), record(light.directions, second.next));
  const core::Mat4 colNode = blend(atNode, record(light.colours, first.at), record(light.colours, second.at));
  const core::Mat4 colNext = blend(atNext, record(light.colours, first.next), record(light.colours, second.next));
  CarLight out;
  out.directions = blend(carFraction, dirNode, dirNext);
  out.colours = blend(carFraction, colNode, colNext);
  out.tint = tintOf(out.directions, out.colours, light.tintScale);
  return out;
}

// What lights a scenery object (docs/behaviour/scenery-objects.md 2.2; `0x22AF78` with `0x22A9A0`, `0x22AB58` and `0x22AC08`): the two matrices of `carLight` at the middle of the road and with no blend toward the
// next node: each is the blend of the records the two run tables name at `node`, weighed by the third station table's nibble over 15. There is no tint.
struct SceneryLight {
  core::Mat4 directions;
  core::Mat4 colours;
};

inline SceneryLight sceneryLight(const LightData& light, std::uint32_t node) {
  using namespace light_detail;
  const std::uint32_t nodeCount = light.nodeCount;
  const std::uint32_t first = runValues(light.runsA, nodeCount, node).at;
  const std::uint32_t second = runValues(light.runsB, nodeCount, node).at;
  const float weight = stationWeights(light.stations[2], nodeCount, node).at;
  return {blend(weight, record(light.directions, first), record(light.directions, second)), blend(weight, record(light.colours, first), record(light.colours, second))};
}

}  // namespace kamata::sim
