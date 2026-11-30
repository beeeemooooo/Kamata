// The camera-path reader (src/assets/camera_path.h) over made-up files: one shot of each kind, the four sections, and every refusal. No byte of the game is in it; the real files are read by the
// disc test of the survey (`kamatatool camera-path-survey`).
#include <bit>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/camera_path.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

void word(Bytes& out, std::uint32_t value) { out.resize(out.size() + 4), load_test::put(out, out.size() - 4, value, 4); }
void real(Bytes& out, float value) { word(out, std::bit_cast<std::uint32_t>(value)); }
void half(Bytes& out, std::uint16_t a, std::uint16_t b) { word(out, a | (std::uint32_t{b} << 16)); }
void vec(Bytes& out, float x, float y, float z, float w) { real(out, x), real(out, y), real(out, z), real(out, w); }

// A shot of the kind: the numbers tell the place they are read from (x of the eye A is 1, and so on), the point kinds are 2, 3, 4, 0 for a moving shot and 3, 1 for a static one.
Bytes shot(std::uint32_t kind, std::uint32_t effectsFlags = 0x0202) {
  Bytes out;
  if ((kind & 1) != 0) {
    word(out, 2), word(out, 3), word(out, 4), word(out, 0);
    vec(out, 1, 2, 3, 4), vec(out, 5, 6, 7, 8), vec(out, 9, 10, 11, 12), vec(out, 13, 14, 15, 16);
    real(out, 17), real(out, 2.5f), real(out, 0.25f), real(out, -0.5f);
  } else {
    word(out, 3), word(out, 1), real(out, 17), word(out, 0xDEAD);
    vec(out, 1, 2, 3, 4), vec(out, 5, 6, 7, 8);
  }
  if ((kind & 2) != 0) {
    half(out, static_cast<std::uint16_t>(effectsFlags), 0x0314);
    real(out, 6.25f), real(out, 256.0f), real(out, 65536.0f);
    vec(out, 3728.8f, 796.9f, -16.0f, 498.4f);
  }
  return out;
}

struct Record {
  std::uint16_t first = 0, second = 0;
  std::uint32_t kind = 0;
  Bytes shot;
};

// A section: the header, the records, then the shots in order, each at the offset the record names.
Bytes section(const std::vector<Record>& records) {
  Bytes out;
  word(out, 0x006D4143), word(out, 0), word(out, static_cast<std::uint32_t>(records.size())), word(out, 16);
  std::uint32_t at = 16 + 16 * static_cast<std::uint32_t>(records.size());
  Bytes shots;
  std::uint32_t index = 0;
  for (const Record& r : records) {
    half(out, r.first, r.second), word(out, index++), word(out, r.kind), word(out, at + static_cast<std::uint32_t>(shots.size()));
    shots.insert(shots.end(), r.shot.begin(), r.shot.end());
  }
  out.insert(out.end(), shots.begin(), shots.end());
  load_test::put(out, 4, out.size(), 4);
  return out;
}

Bytes file(const std::vector<Bytes>& sections, std::uint32_t count = 4) {
  Bytes out;
  word(out, count);
  std::uint32_t at = 4 + 4 * static_cast<std::uint32_t>(sections.size());
  for (const Bytes& s : sections) word(out, at), at += static_cast<std::uint32_t>(s.size());
  for (const Bytes& s : sections) out.insert(out.end(), s.begin(), s.end());
  return out;
}

std::vector<Bytes> goodSections() {
  const Bytes intro = section({{170, 170, 3, shot(3)}, {30, 200, 1, shot(1)}, {20, 220, 0, shot(0)}, {10, 230, 2, shot(2, 0x0004)}});
  const Bytes second = section({{1289, 1211, 1, shot(1)}});
  const Bytes third = section({});
  const Bytes fourth = section({{9, 7, 0, shot(0)}, {6, 3, 3, shot(3)}});
  return {intro, second, third, fourth};
}

bool refused(const Bytes& bytes, const char* part) {
  const auto result = parseCameraPath(bytes);
  if (result.ok()) return false;
  if (result.error.find(part) == std::string::npos) std::printf("refused with '%s', expected a mention of '%s'\n", result.error.c_str(), part);
  return result.error.find(part) != std::string::npos;
}

}  // namespace

int main() {
  const Bytes good = file(goodSections());
  const auto parsed = parseCameraPath(good);
  CHECK(parsed.ok());
  if (!parsed.ok()) {
    std::printf("%s\n", parsed.error.c_str());
    return 1;
  }
  const CameraPath& path = parsed.value;
  CHECK(path.intro.size() == 4 && path.demo[0].size() == 1 && path.demo[1].empty() && path.demo[2].size() == 2);

  // Kind 3: a moving shot with the effects record. The words are where the format puts them.
  const CameraIntroShot& moving = path.intro[0];
  CHECK(moving.duration == 170 && moving.endFrame == 170);
  CHECK(moving.shot.moving && moving.shot.effects.has_value());
  CHECK(moving.shot.from.eyeKind == CameraPointKind::Absolute && moving.shot.from.targetKind == CameraPointKind::Course);
  CHECK(moving.shot.to.eyeKind == CameraPointKind::CourseOfCar && moving.shot.to.targetKind == CameraPointKind::Car);
  CHECK(moving.shot.from.eye.x == 1 && moving.shot.from.eye.w == 4 && moving.shot.from.target.x == 5 && moving.shot.from.target.w == 8);
  CHECK(moving.shot.to.eye.x == 9 && moving.shot.to.eye.w == 12 && moving.shot.to.target.z == 15 && moving.shot.to.target.w == 16);
  CHECK(moving.shot.nodeHint == 17 && moving.shot.easeA == 0.25f && moving.shot.easeB == -0.5f);
  CHECK(moving.shot.tailWord == std::bit_cast<std::uint32_t>(2.5f) && shotKindOf(moving.shot) == 3);
  if (moving.shot.effects) {
    const CameraEffects& e = *moving.shot.effects;
    CHECK(e.flags == 0x0202 && e.options == 0x0314 && e.k == 6.25f && e.min == 256.0f && e.max == 65536.0f);
    CHECK(e.rect[0] == 3728.8f && e.rect[1] == 796.9f && e.rect[2] == -16.0f && e.rect[3] == 498.4f);
    CHECK(e.depthOfField() && !e.shake() && !e.autoFocal() && e.shakeLevel() == 3);
  }

  // Kind 1: moving, no effects. Kind 0: static, the second keyframe is the first, no ease, and the words the game does not read are not kept. Kind 2: static with the effects, here with the shake bit.
  CHECK(path.intro[1].shot.moving && !path.intro[1].shot.effects && path.intro[1].shot.to.eye.x == 9);
  const CameraShot& still = path.intro[2].shot;
  CHECK(!still.moving && !still.effects && still.nodeHint == 17 && still.easeA == 0 && still.easeB == 0);
  CHECK(still.tailWord == 0xDEAD && shotKindOf(still) == 0 && shotKindOf(path.intro[1].shot) == 1 && shotKindOf(path.intro[3].shot) == 2);
  CHECK(still.from.eyeKind == CameraPointKind::Course && still.from.targetKind == CameraPointKind::CarTurned);
  CHECK(still.from.eye.x == 1 && still.from.eye.w == 4 && still.from.target.y == 6 && still.from.target.w == 8);
  CHECK(still.to.eye.x == still.from.eye.x && still.to.target.w == still.from.target.w && still.to.eyeKind == still.from.eyeKind);
  const CameraShot& stillEffects = path.intro[3].shot;
  CHECK(!stillEffects.moving && stillEffects.effects && stillEffects.effects->shake() && !stillEffects.effects->depthOfField());
  CHECK(stillEffects.effects && stillEffects.effects->rect[3] == 498.4f);

  // Sections 1 to 3 hold node ranges.
  CHECK(path.demo[0][0].highNode == 1289 && path.demo[0][0].lowNode == 1211 && path.demo[0][0].shot.moving);
  CHECK(path.demo[2][0].highNode == 9 && path.demo[2][0].lowNode == 7 && !path.demo[2][0].shot.moving);
  CHECK(path.demo[2][1].shot.effects.has_value());

  // Refusals. The file's head:
  CHECK(refused(file(goodSections(), 5), "section count"));
  CHECK(refused(Bytes(good.begin(), good.begin() + 12), "section table"));
  {
    Bytes bytes = good;
    load_test::put(bytes, 8, 2, 4);   // the second section starts before the first
    CHECK(refused(bytes, "do not rise"));
    bytes = good;
    load_test::put(bytes, 4, 8, 4);   // the first starts inside the table
    CHECK(refused(bytes, "inside the section table"));
    bytes = good;
    load_test::put(bytes, 16, bytes.size() + 4, 4);   // the last starts past the end of the file, so the one before it ends past it
    CHECK(refused(bytes, "ends past the end"));
    bytes = good;
    bytes.insert(bytes.end(), 8, 0);   // bytes after the last section belong to it, and its size does not say so
    CHECK(refused(bytes, "its size says"));
    CHECK(refused(Bytes(good.begin(), good.begin() + 2), "section count"));
  }
  // A section's header.
  {
    std::vector<Bytes> sections = goodSections();
    sections[1][0] = 'X';
    CHECK(refused(file(sections), "magic"));
    sections = goodSections();
    load_test::put(sections[1], 4, sections[1].size() + 1, 4);
    CHECK(refused(file(sections), "size"));
    sections = goodSections();
    load_test::put(sections[0], 12, 32, 4);
    CHECK(refused(file(sections), "start at 32"));
    sections = goodSections();
    load_test::put(sections[2], 8, 99, 4);   // a count whose records run past the section
    CHECK(refused(file(sections), "records run past"));
    sections = goodSections();
    sections[2].resize(8);
    load_test::put(sections[2], 4, 8, 4);
    CHECK(refused(file(sections), "shorter than its header"));
  }
  // A record and its shot.
  {
    std::vector<Bytes> sections = goodSections();
    load_test::put(sections[0], 16 + 8, 4, 4);   // record 0 of the intro: shot kind 4
    CHECK(refused(file(sections), "shot kind 4"));
    sections = goodSections();
    load_test::put(sections[0], 16 + 16 + 4, 5, 4);   // record 1 of the intro is numbered 5
    CHECK(refused(file(sections), "numbered 5"));
    sections = goodSections();
    load_test::put(sections[0], 16 + 12, sections[0].size() - 8, 4);   // its shot starts too near the end
    CHECK(refused(file(sections), "runs past the section"));
    sections = goodSections();
    load_test::put(sections[0], 16 + 12, 0xFFFFFFF0u, 4);
    CHECK(refused(file(sections), "runs past the section"));
    sections = goodSections();
    const std::size_t firstShot = 16 + 16 * 4;
    load_test::put(sections[0], firstShot, 5, 4);   // a point kind of 5
    CHECK(refused(file(sections), "point kind 5"));
    sections = goodSections();
    load_test::put(sections[0], firstShot + 0x10, 0x7FC00000u, 4);   // a NaN in the first eye
    CHECK(refused(file(sections), "not finite"));
    sections = goodSections();
    load_test::put(sections[0], firstShot + 0x60 + 4, 0x7F800000u, 4);   // an infinity in the effects record's k
    CHECK(refused(file(sections), "not finite"));
  }

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("camera path: ok\n");
  return 0;
}
