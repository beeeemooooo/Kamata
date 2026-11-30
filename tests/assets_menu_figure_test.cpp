// The main menu's figure reader (src/assets/menu/menu_figure.h) over a pack made here: 16 sections of the forms the format page names (a part set of one rigid part with one strip, a hierarchy and two rest-offset
// sets of 61 bones, five rotation and five translation tracks of 2 + m frames, a camera track of 3 rows). No byte of the game is in it; the real counts are `assets_menu_figure_disc`'s. What is protected: each
// section is read from the place the format page gives it (motion m from sections 5 + m and 10 + m, the camera from 15), the strips are read with the parts, and a pack of another size, a motion whose two tracks
// differ in length or a section a reader refuses is refused, naming the section.
#include <bit>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/menu/menu_figure.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

void put16(Bytes& out, std::size_t at, std::uint32_t v) {
  out[at] = static_cast<std::uint8_t>(v);
  out[at + 1] = static_cast<std::uint8_t>(v >> 8);
}
void put32(Bytes& out, std::size_t at, std::uint32_t v) {
  put16(out, at, v & 0xFFFF);
  put16(out, at + 2, v >> 16);
}
std::size_t padded(std::size_t n) { return (n + 15) / 16 * 16; }

Bytes pack(const std::vector<Bytes>& sections) {
  Bytes out(4 + 4 * sections.size(), 0);
  put32(out, 0, static_cast<std::uint32_t>(sections.size()));
  std::uint32_t at = static_cast<std::uint32_t>(out.size());
  for (std::size_t i = 0; i < sections.size(); ++i) {
    put32(out, 4 + 4 * i, at);
    at += static_cast<std::uint32_t>(sections[i].size());
  }
  for (const Bytes& s : sections) out.insert(out.end(), s.begin(), s.end());
  return out;
}

// One rigid part of two vertices: one strip of two records, ending its batch (the form `assets_character_unit` checks in detail).
Bytes partSet() {
  Bytes b(256, 0);
  put16(b, 0, 0x5946);
  put16(b, 2, 1);
  put32(b, 8, std::bit_cast<std::uint32_t>(0.5f));   // the positions' scale
  put16(b, 16 + 4, 1);
  put16(b, 16 + 6, 1);
  put16(b, 16 + 8, 2);
  put16(b, 16 + 12, 2);
  put16(b, 16 + 14, 2);
  put32(b, 16 + 16, 160);
  put32(b, 16 + 20, 192);
  put32(b, 16 + 24, 128);
  put32(b, 16 + 28, 144);
  put16(b, 144, 4096);
  put16(b, 144 + 6, 4096);
  put16(b, 160, 2);
  put16(b, 160 + 8, 0x8000);
  put16(b, 160 + 10, 1);
  put16(b, 160 + 12, 1);
  put16(b, 160 + 14, 1);
  return b;
}

// 61 bones in a chain (each hangs on the one before), the first seven flagged.
Bytes hierarchy() {
  Bytes b(padded(8 + 8 * kMenuFigureBones), 0);
  put16(b, 0, kMenuFigureBones);
  for (std::uint32_t i = 0; i < kMenuFigureBones; ++i) {
    put16(b, 8 + 2 * i, i == 0 ? 0xFFFF : i - 1);
    put16(b, 8 + 2 * kMenuFigureBones + 2 * i, i < kMenuFigureTranslationEntries ? 1 : 0);
  }
  return b;
}

// Rest offsets whose bone 1 has y = `y`.
Bytes rest(float y) {
  Bytes b(16 + 16 * kMenuFigureBones, 0);
  put16(b, 0, kMenuFigureBones);
  put32(b, 16 + 16 + 4, std::bit_cast<std::uint32_t>(y));
  return b;
}

// A rotation track of `frames` frames whose first angle is `first`, and a translation track of as many.
Bytes rotation(std::uint32_t frames, std::uint16_t first) {
  Bytes b(padded(8 + std::size_t{frames} * kMenuFigureBones * 6), 0);
  put16(b, 0, kMenuFigureBones);
  put16(b, 2, frames);
  put16(b, 8, first);
  return b;
}
Bytes translation(std::uint32_t frames) {
  Bytes b(16 + std::size_t{frames} * kMenuFigureTranslationEntries * 16, 0);
  put16(b, 0, kMenuFigureTranslationEntries);
  put16(b, 2, frames);
  return b;
}

// A camera track of `rows` rows whose first eye x is 100 + r.
Bytes camera(std::uint16_t rows) {
  Bytes b(16 + 64 * std::size_t{rows}, 0);
  put16(b, 0, 4);
  put16(b, 2, rows);
  put16(b, 4, 15);
  for (std::uint16_t r = 0; r < rows; ++r) put32(b, 16 + 64 * std::size_t{r}, std::bit_cast<std::uint32_t>(100.0f + r));
  return b;
}

std::vector<Bytes> sections() {
  std::vector<Bytes> s(kMenuFigureSections, Bytes(16, 0));
  s[kMenuFigurePartSet] = partSet();
  s[kMenuFigureHierarchy] = hierarchy();
  s[kMenuFigureRestOffsets] = rest(-20.0f);
  s[kMenuFigureRestPositions] = rest(7.0f);
  for (std::uint32_t m = 0; m < kMenuFigureMotions; ++m) {
    s[kMenuFigureFirstRotation + m] = rotation(2 + m, static_cast<std::uint16_t>(1000 + m));
    s[kMenuFigureFirstTranslation + m] = translation(2 + m);
  }
  s[kMenuFigureCamera] = camera(3);
  return s;
}

bool refusedNaming(const std::vector<Bytes>& s, const std::string& what) {
  const auto figure = readMenuFigure(pack(s));
  return !figure.ok() && figure.error.find(what) != std::string::npos;
}

void testReads() {
  const auto figure = readMenuFigure(pack(sections()));
  CHECK(figure.ok());
  if (!figure.ok()) {
    std::printf("%s\n", figure.error.c_str());
    return;
  }
  const MenuFigure& f = figure.value;
  CHECK(f.parts.size() == 1 && f.parts[0].strips.size() == 1 && f.parts[0].strips[0].records.size() == 2);   // the strips read with the parts
  CHECK(f.partSetHeader.positionScale == 0.5f);
  CHECK(f.hierarchy.parent.size() == kMenuFigureBones && f.hierarchy.parent[0] == -1 && f.hierarchy.parent[60] == 59);
  CHECK(f.restOffsets[1][1] == -20.0f && f.restPositions[1][1] == 7.0f);   // section 3 the offsets, 4 the positions
  for (std::uint32_t m = 0; m < kMenuFigureMotions; ++m) {
    CHECK(f.rotations[m].frames == 2 + m && f.translations[m].frames == 2 + m);
    CHECK(f.rotations[m].angles[0][0] == static_cast<std::int16_t>(1000 + m));   // motion m from section 5 + m
    CHECK(f.translations[m].entries == kMenuFigureTranslationEntries);
  }
  CHECK(f.camera.rows.size() == 3 && f.camera.rows[2].eye[0] == 102.0f);
}

void testRefusals() {
  {
    std::vector<Bytes> s = sections();
    s.pop_back();
    CHECK(refusedNaming(s, "15 sections"));
  }
  {
    std::vector<Bytes> s = sections();
    s[kMenuFigureFirstTranslation + 3] = translation(4);   // motion 3 has 5 rotation frames
    CHECK(refusedNaming(s, "section 8"));
  }
  {
    std::vector<Bytes> s = sections();
    s[kMenuFigureCamera] = camera(0);
    CHECK(refusedNaming(s, "section 15"));
  }
  {
    std::vector<Bytes> s = sections();
    s[kMenuFigureHierarchy] = Bytes(32, 0);
    CHECK(refusedNaming(s, "section 2"));
  }
  {
    std::vector<Bytes> s = sections();
    put16(s[kMenuFigurePartSet], 160 + 10, 5);   // a strip record beyond the part's vertices
    CHECK(refusedNaming(s, "section 0"));
  }
}

}  // namespace

int main() {
  testReads();
  testRefusals();
  if (g_failures != 0) std::printf("%d failure(s)\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
