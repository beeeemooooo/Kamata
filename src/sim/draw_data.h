#pragma once
// What the draw selection reads and no code writes (docs/behaviour/draw-select.md; K3 plan section 4, row S4): the course's visibility lists and the game's own data words
// the selection uses. Made by the loader from the disc (`load::loadDrawData`: the lists are lifted by `assets`, the words are the executable's) and held by the host beside `SimData` (`sim::step` never reads
// it), as `DrawSelection` is held beside `SimState`. The game's tables are the game's: nothing here is a function of the window or of a renderer setting
// (K3 plan, decisions of 2026-11-06).
#include <cstddef>
#include <cstdint>
#include <array>
#include <vector>

#include "core/vec4.h"
#include "sim/billboard_weight.h"
#include "sim/car_cull_data.h"

namespace kamata::sim {

inline constexpr std::size_t kVisibilityOctants = 8;
inline constexpr std::uint32_t kMaxVisibleBlocks = 256;   // the original clamps both counts of a list to 0x100 (0x21AF20)

// One list of the course's block numbers, nearest first, with the header's counts (docs/formats/COURSE_MODEL.md 7): which of them a view takes depends on the view's
// detail word (`selectBlocks`).
struct VisibilityList {
  std::uint32_t count = 0;
  std::uint8_t countView1 = 0;    // +4
  std::uint8_t countView23 = 0;   // +5
  std::uint8_t nearOther = 0;     // +6
  std::uint8_t nearView1 = 0;     // +7
  std::vector<std::uint16_t> blocks;
};

// The two words of the executable's data section that turn the camera's heading into an octant (`gp - 0x7928` and `gp - 0x7924`): 2 pi and pi / 4.
struct DrawConstants {
  float fullTurn = 0;
  float octantTurn = 0;
};

// What lights a car (docs/behaviour/draw-select.md 4), from the course's light file and the executable: the two tables of records (the directions, after the load's fix-up, and the colours),
// the two run-length tables that say which record each node starts from, the five station tables of nibbles (a weight per node at five places across the road) and the tint scale.
struct LightData {
  std::vector<core::Mat4> directions;
  std::vector<core::Mat4> colours;
  std::vector<std::uint8_t> runsA, runsB;                 // pairs (record, length) covering the course's nodes in turn
  std::array<std::vector<std::uint8_t>, 5> stations;      // a nibble per node, low half first
  core::Vec4 tintScale;                                   // the four floats at 0x2F57D0
  std::uint32_t nodeCount = 0;                            // the nodes the run-length tables cover (the course's: `load::loadLightData` checks both tables and the stations agree)
};

// One keyframe of a course's fog colour: from the node `key` back to the next keyframe (the keys fall along the table, the first is the course's end), the colour of the first three lanes
// is what a view in the race draws the fog with (the fourth lane is held and carried). `FogData::keys[0]` is the record the original reads before the table (a sentinel key above every node).
struct FogKey {
  std::int32_t key = 0;
  core::Vec4 colour;
  core::Vec4 splitColour;   // the column the split screen's views read (+0x20 of the record, `0x21EAE0` for the layouts 2 and 3; the one player's is +0x10): not the same colours (K6 M2)
};

// The fog of one course (docs/behaviour/draw-select.md 5), the row of the executable's tables its key names: the two distance words and the keyframes of the one-player view.
struct FogData {
  std::int32_t nearWord = 0;
  std::int32_t farWord = 0;
  std::int32_t splitNearWord = 0;   // the row's words (+0x14, +0x18) of the layouts 2 and 3, the two-player race's views (800 and 2,550 in every row of the stock executable)
  std::int32_t splitFarWord = 0;
  std::vector<FogKey> keys;   // [0] the sentinel, then the keyframes down to the one whose key is 0 or below
};

// The words of the executable that the cars' cull reads (docs/behaviour/draw-select.md 6): the projection's y scale and depth range, and the LOD rows of the profiles
// (the table at 0x2F5460: profile 0 in the driver's view, 2 in the chase view; 4 and 5 are the demo's, for the followed car and for the others: docs/behaviour/flow.md 5.4).
struct CarCullConstants {
  float projectionYScale = 0;    // 0x332688: the camera constants' word, put here by `DiscGame::viewData` (one load, one value)
  float projectionDepthMax = 0;  // 0x33268C
  float trailDepthBias = 0;      // 0x332F50 (gp - 0x7720): what the trail bank adds to the z of each ring matrix's translation, 12000 in the game (docs/behaviour/render-trails.md 1.3)
  std::array<LodRow, 6> lodRows{};
};

inline constexpr std::uint32_t kMaxReflectionMode = 3;   // the last entry of the word table at 0x2F5230 that 0x226460 indexes by the mode

// One row of a course's table of reflection modes (`0x226298`): from the position `start` to `end` (a node plus the car's fraction of it) a car's reflection map is built in `mode`
// (0 none, 1 the tunnel's, 2 the open road's sky, 3 as 2 with the third strip picture: D1104). The mode is the row's third word as an integer; the loader refuses one above `kMaxReflectionMode`.
struct ReflectionRow {
  float start = 0;
  float end = 0;
  std::uint32_t mode = 0;
};

// The executable's tables of rows, one for each surface word (the hub's word +0x18, 0 to 7: `0x226298` picks the table by it with `0x1DBFCF8`), as they lie in memory: `rows` holds every
// row of the region from the first table to the end of the last, `first[g]` the index of the first row of surface word g's table. The original's search walks on past a table's last
// row, and a position between two rows of a table is found in the rows that follow it (the next table's), so the search needs them in order.
inline constexpr std::size_t kReflectionGroups = 8;   // the most surface words the draw data keeps (the original's table has 8)
struct ReflectionData {
  std::vector<ReflectionRow> rows;
  std::vector<std::uint32_t> first;   // one for each surface word the release has (at most `kReflectionGroups`)
  [[nodiscard]] bool empty() const { return rows.empty(); }
};

// The cars' lamp glow (0x228D98, docs/behaviour/car-lamp-glow.md 2): for each status class (the status record's `index`, 0 to 17) the lamp's place in the car's own frame (the table at 0x2F5640, rows of
// x, y, z, 1) and how far the place moves along the car's z for the depth the glow is tested at (0x2F5760).
inline constexpr std::size_t kLampGlowClasses = 18;
struct LampGlowData {
  std::array<std::array<float, 3>, kLampGlowClasses> point{};
  std::array<float, kLampGlowClasses> push{};
};

struct DrawData {
  std::int32_t nodeShift = 0;               // the course's own shift of the viewed node (the word 0x334DA8: the visibility section's header, `0x21AFF0`; 0 for some courses, -311 for the demo's)
  std::vector<VisibilityList> visibility;   // section-major: [section * kVisibilityOctants + octant]; a section is a run of 20 nodes
  DrawConstants constants;
  CarCullConstants cull;
  LightData light;
  FogData fog;
  ReflectionData reflection;
  LampGlowData glow;
  BillboardTint billboard;   // the words the trees' colour weight reads, with the course's angle (`load::loadBillboardTint`; `DiscGame::viewData` fills it)
  [[nodiscard]] bool empty() const { return visibility.empty(); }
  [[nodiscard]] bool hasLight() const { return light.nodeCount != 0; }
  [[nodiscard]] bool hasFog() const { return fog.keys.size() > 1; }
  [[nodiscard]] bool hasReflection() const { return !reflection.empty(); }
  [[nodiscard]] std::size_t sections() const { return visibility.size() / kVisibilityOctants; }
};

}  // namespace kamata::sim
