#include "assets/cinematic_shots.h"

#include <cmath>
#include <string>

#include "core/status.h"

namespace kamata::assets {
namespace {

using Kind = CinematicShotKind;

// Immediates of `0x234300`: the cases of its switch by shot number (the camera track and card sections in `0x2315D0`'s calls, the pre-roll and the car slots in the stores to `0x334EB8`, `0x334E98` and `0x334E8C`).
constexpr std::array<CinematicShotRule, kCinematicShotSlots> kRules = {{
    {CinematicShotKind::None, 0x00, 0, 0, 0},  // 0
    {CinematicShotKind::Camera, 0x6C, 0, 0, 6},  // 1
    {CinematicShotKind::Camera, 0x6D, 0, 0, 10},  // 2
    {CinematicShotKind::Camera, 0x6E, 0, 0, 12},  // 3
    {CinematicShotKind::Camera, 0x6F, 0, 0, 0},  // 4
    {CinematicShotKind::Camera, 0x70, 0, 0, 12},  // 5
    {CinematicShotKind::Card, 0x8E, 0, 0, 0},  // 6
    {CinematicShotKind::Camera, 0x71, 2, 1, 0},  // 7
    {CinematicShotKind::Camera, 0x72, 0, 0, 0},  // 8
    {CinematicShotKind::Camera, 0x73, 0, 3, 0},  // 9
    {CinematicShotKind::Card, 0x8F, 0, 0, 0},  // 10
    {CinematicShotKind::Camera, 0x74, 0, 1, 0},  // 11
    {CinematicShotKind::Camera, 0x75, 0, 0, 0},  // 12
    {CinematicShotKind::Camera, 0x76, 0, 1, 0},  // 13
    {CinematicShotKind::Camera, 0x77, 0, 0, 0},  // 14
    {CinematicShotKind::Card, 0x90, 0, 0, 0},  // 15
    {CinematicShotKind::Camera, 0x78, 0, 3, 0},  // 16
    {CinematicShotKind::Camera, 0x79, 2, 0, 0},  // 17
    {CinematicShotKind::Camera, 0x7A, 0, 0, 12},  // 18
    {CinematicShotKind::Camera, 0x7B, 0, 0, 0},  // 19
    {CinematicShotKind::None, 0x00, 0, 0, 0},  // 20
    {CinematicShotKind::Camera, 0x7C, 2, 0, 0},  // 21
    {CinematicShotKind::Camera, 0x7D, 2, 1, 0},  // 22
    {CinematicShotKind::Camera, 0x7E, 2, 0, 0},  // 23
    {CinematicShotKind::None, 0x00, 0, 0, 0},  // 24
    {CinematicShotKind::Camera, 0x80, 2, 1, 0},  // 25
    {CinematicShotKind::Camera, 0x81, 2, 3, 0},  // 26
    {CinematicShotKind::None, 0x00, 0, 0, 0},  // 27
    {CinematicShotKind::Camera, 0x82, 6, 3, 0},  // 28
    {CinematicShotKind::Camera, 0x83, 0, 0, 0},  // 29
    {CinematicShotKind::Camera, 0x84, 0, 0, 0},  // 30
    {CinematicShotKind::Camera, 0x85, 0, 0, 0},  // 31
    {CinematicShotKind::Card, 0x91, 0, 0, 0},  // 32
    {CinematicShotKind::Camera, 0x86, 0, 0, 0},  // 33
    {CinematicShotKind::Camera, 0x87, 0, 0, 0},  // 34
    {CinematicShotKind::Camera, 0x88, 0, 0, 0},  // 35
    {CinematicShotKind::Camera, 0x89, 0, 1, 0},  // 36
    {CinematicShotKind::Camera, 0x8A, 0, 0, 0},  // 37
    {CinematicShotKind::Camera, 0x8B, 0, 0, 12},  // 38
    {CinematicShotKind::Card, 0x92, 0, 0, 0},  // 39
}};

constexpr std::uint32_t kPointerBytes = 4;
constexpr std::uint32_t kMaxRoundTrips = 16;

core::Status readDepthOfField(ImageReader& reader, std::uint32_t at, CinematicDepthOfField& out) {
  for (std::uint32_t i = 0; i < 4; ++i) out.rectangle[i] = reader.f32(at + 4 * i);
  const float trips = reader.f32(at + 16);
  if (!reader.status().ok()) return reader.status();
  for (const float f : out.rectangle) {
    if (!std::isfinite(f)) return core::failed("a depth-of-field rectangle word is not finite");
  }
  if (!(trips >= 0.0f && trips <= static_cast<float>(kMaxRoundTrips)) || trips != std::floor(trips)) return core::failed("the depth of field's round trips are not a whole number from 0 to 16");
  out.roundTrips = static_cast<std::uint32_t>(trips);
  return core::done();
}

core::Status readGrade(ImageReader& reader, std::uint32_t at, CinematicGrade& out) {
  for (std::uint32_t i = 0; i < 3; ++i) out.gain[i] = reader.f32(at + 4 * i);
  out.blend = reader.f32(at + 12);
  out.curveA = reader.f32(at + 16);
  out.curveB = reader.f32(at + 20);
  if (!reader.status().ok()) return reader.status();
  for (const float f : {out.gain[0], out.gain[1], out.gain[2], out.blend, out.curveA, out.curveB}) {
    if (!std::isfinite(f)) return core::failed("a grade word is not finite");
  }
  return core::done();
}

}  // namespace

const CinematicShotRule& cinematicShotRule(std::uint32_t shot) {
  static constexpr CinematicShotRule kNone{};
  return shot < kRules.size() ? kRules[shot] : kNone;
}

core::Outcome<CinematicShots> readCinematicShots(const ExecutableImage& image, const ReleaseInfo& release) {
  using Result = core::Outcome<CinematicShots>;
  ImageReader reader(image);
  CinematicShots out;
  for (std::uint32_t view = 0; view < kCinematicViews; ++view) {
    for (std::uint32_t shot = 0; shot < kCinematicShotSlots; ++shot) {
      const std::string where = "the cinematic's view " + std::to_string(view) + ", shot " + std::to_string(shot) + ": ";
      const std::uint32_t dofAt = reader.u32(release.cinematic.dofTables[view] + kPointerBytes * shot);
      const std::uint32_t gradeAt = reader.u32(release.cinematic.gradeTables[view] + kPointerBytes * shot);
      if (!reader.status().ok()) return Result::failure(where + reader.status().error);
      CinematicShotTables& tables = out.views[view][shot];
      const bool wanted = cinematicShotRule(shot).kind == Kind::Camera;
      if ((dofAt != 0) != wanted || (gradeAt != 0) != wanted) return Result::failure(where + (wanted ? "a 3D shot has no records" : "a shot with no camera has records"));
      if (!wanted) continue;
      tables.present = true;
      if (auto status = readDepthOfField(reader, dofAt, tables.depthOfField); !status.ok()) return Result::failure(where + status.error);
      if (auto status = readGrade(reader, gradeAt, tables.grade); !status.ok()) return Result::failure(where + status.error);
    }
  }
  return Result::success(out);
}

}  // namespace kamata::assets
