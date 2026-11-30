#pragma once
// The course card's 3D scenes (K8 U6; docs/formats/COURSE_CARD.md): the view the Grand Prix's course card draws behind its text, `0x27E0B8`. One file a course and direction, named by the executable's table
// at `MenuRelease::courseCardTable` (8-byte rows: the archive entry, then -1; row `course + 7 * reverse`), loaded by the card's loader `0x27DA68` (states 0 to 4). The file is a pack of five sections:
//
//   0  the camera path: a course node table in the race's own format (`parseCourseNodeTable`; installed by `0x20A1C8`, the race's installer), whose node count is the camera's ring length (`0x334D44`);
//   1  the route (`0x1E30888`): the course's line, drawn by `0x258D08` (part 0), its vertices int16 x, y, z and a spare halfword (8 bytes), no colour (the draw makes it from the depth);
//   2  the visibility table (`0x335038`): a row count, the camera points a row covers, then 16 bytes a row: the near cut and the fade (`0x259098`'s third and fourth arguments, eased by
//      `0x27E0B8` through `0x334BDC` and `0x334BE0`), then 14 flags, one for each part of section 4;
//   3  the base model (`0x1E308AC`): its parts 0 to 2 drawn every tick by `0x259098`;
//   4  the parts model (`0x1E308B0`): 14 parts, each drawn when the camera's row flags it.
//
// A model is relocated by `0x251680` (a count of parts, then each part's offset from the model's start); a part is a halfword count of strips and a spare halfword, then the strips, each a word count of
// vertices and the vertices, 16 bytes each: x, y, z as floats and a colour word whose bytes 0 to 2 are red, green and blue (`0x259098` reads them; its alpha is the vertex's depth). Plain CPU data.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/course_pack.h"
#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kCourseCardScenes = 14;   // 7 courses, each in both directions
inline constexpr std::size_t kCourseCardParts = 14;      // the parts of section 4 a visibility row flags

struct CourseCardVertex {
  std::array<float, 3> position{};
  std::array<std::uint8_t, 3> colour{};   // red, green, blue
};
struct CourseCardStrip {
  std::vector<CourseCardVertex> vertices;   // a triangle strip
};
struct CourseCardPart {
  std::vector<CourseCardStrip> strips;
};

// Section 1's vertices (`0x258D08` loads x and y from the first word's halves and z from the second word's low half).
struct CourseCardRouteVertex {
  std::array<std::int16_t, 3> position{};
};
struct CourseCardRouteStrip {
  std::vector<CourseCardRouteVertex> vertices;   // a triangle strip
};
struct CourseCardRoutePart {
  std::vector<CourseCardRouteStrip> strips;
};

struct CourseCardVisibilityRow {
  std::uint8_t nearCut = 0;                                 // the near cut `0x334BDC` eases towards (the value it holds is in quarters of this)
  std::uint8_t fade = 0;                                    // the fade `0x334BE0` eases towards (the same)
  std::array<std::uint8_t, kCourseCardParts> parts{};       // 1: the part is drawn while the camera is in this row
};

struct CourseCardScene {
  std::uint32_t entry = 0;
  CourseNodeTable path;                         // the camera's ring: its nodes' points
  std::uint32_t pointsPerRow = 0;               // the camera points a visibility row covers
  std::vector<CourseCardVisibilityRow> rows;
  std::vector<CourseCardRoutePart> route;       // section 1
  std::vector<CourseCardPart> base;             // section 3
  std::vector<CourseCardPart> parts;            // section 4
};

// The places of the course card's name letters (`0x2B6088(x, which)`, docs/formats/COURSE_CARD.md 7): one record of 0x100 bytes a name (`which` 0 to 6 the courses, from 7 the rounds), 16 bytes a letter:
// x, y (added to the pose's screen position, x plus the call's) and the scale (the pose's +0x18), then a spare word. A letter past the name's end is not read.
inline constexpr std::size_t kCourseNameLetters = 16;
struct CourseNameLetter {
  float x = 0, y = 0, scale = 0;
};
using CourseNameLayout = std::array<CourseNameLetter, kCourseNameLetters>;
core::Outcome<std::vector<CourseNameLayout>> parseCourseNameLayouts(std::span<const std::uint8_t> bytes);
core::Outcome<std::vector<CourseNameLayout>> readCourseNameLayouts(GameFiles& game);

// The archive entry of scene `slot` (course + 7 * reverse) from the executable's table. Fails for a slot past the table or an unreadable row.
core::Outcome<std::uint32_t> courseCardEntry(const GameFiles& game, const ExecutableImage& image, std::uint32_t slot);

// Parses one scene file. Fails, naming the section and the value, when a section does not have the sizes its counts give.
core::Outcome<CourseCardScene> parseCourseCardScene(std::span<const std::uint8_t> pack);

// The scene of `slot`, read from the disc.
core::Outcome<CourseCardScene> readCourseCardScene(GameFiles& game, const ExecutableImage& image, std::uint32_t slot);

}  // namespace kamata::assets
