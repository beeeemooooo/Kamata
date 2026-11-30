#include "render/menu/course_card_view.h"

#include <algorithm>
#include <cmath>

#include "core/atan.h"
#include "render/menu/menu_camera.h"

namespace kamata::render::menu {
namespace {

constexpr std::int32_t kLookBack = 0x52;              // the target is this many path points behind the camera in its direction [observed @ 0x27E0B8]
constexpr std::size_t kOddPathPoints = 0x55B;          // course 6's path: the camera and target are moved by (-1000, -500) in x and z [observed @ 0x27E0B8]
constexpr float kOddShiftX = 1000.0f, kOddShiftZ = 500.0f;
constexpr float kWorldScale = 16.0f;                   // `0x2CA480(16.0, v, v)`: the path's points are in sixteenths of the models' unit
constexpr std::size_t kBaseParts = 3;
constexpr float kWindowLow = 512.0f, kWindowHigh = 3584.0f;   // `0x259098` keeps a strip whose vertices' x and y lie in 0x2000 to 0xE000 (fixed 4)
constexpr float kRouteWindowLow = 1024.0f, kRouteWindowHigh = 3072.0f;   // `0x258D08` sets ADC on a corner outside 0x4000 to 0xC000
constexpr std::int32_t kFadeBias = 0x1E;
constexpr std::int32_t kAlphaFull = 0x80;
constexpr std::uint8_t kRouteAlpha = 0x40;           // `0x258D08`'s alpha [observed: GS stream k8-u6-c2n, 1,197 corners at 0x40]
constexpr std::uint32_t kRouteLastZ = 0x7E;          // a route corner's `depth >> 3` above this is sent as 0

std::uint8_t alphaOf(std::int32_t depth, std::int32_t nearCut, std::int32_t fade) {
  const std::int32_t raw = (depth - nearCut) * (fade + kFadeBias);
  const std::int32_t rounded = raw < 0 ? raw + 0x1F : raw;                       // the shift's rounding towards zero
  const std::int32_t level = static_cast<std::int8_t>(static_cast<std::uint8_t>(rounded >> 5));   // `(v << 0x13) >> 0x18`: bits 5 to 12, signed
  return static_cast<std::uint8_t>(std::clamp(level, 0, kAlphaFull));
}

// A strip of `out` begun at `begin`: kept when it has a triangle, else taken back. Returns whether it was kept.
bool closeStrip(CourseCardStrips& out, std::size_t begin, bool kept) {
  if (kept && out.vertices.size() - begin >= 3) {
    out.starts.push_back(static_cast<std::uint32_t>(out.vertices.size()));
    return true;
  }
  out.vertices.resize(begin);
  return false;
}

// One part's strips through `total` (`0x259098`), appended to `out`.

void project(const MenuCourseCardSceneArt& scene, const std::array<std::uint32_t, 2>& part, const Matrix& total, std::int32_t nearCut, std::int32_t fade, float farLimit, CourseCardStrips& out, CourseCardCulls& culls) {
  for (std::uint32_t s = part[0]; s < part[1] && s + 1 < scene.stripStarts.size(); ++s) {
    const std::size_t begin = out.vertices.size();
    bool kept = true;
    for (std::uint32_t i = scene.stripStarts[s]; i < scene.stripStarts[s + 1] && i < scene.vertices.size(); ++i) {
      const MenuCourseCardVertexArt& v = scene.vertices[i];
      float clip[4];
      for (int j = 0; j < 4; ++j) clip[j] = v.position[0] * total.m[0][j] + v.position[1] * total.m[1][j] + v.position[2] * total.m[2][j] + total.m[3][j];
      if (!(clip[3] > kNearestW) || !std::isfinite(clip[0]) || !std::isfinite(clip[1]) || !std::isfinite(clip[2])) {
        ++culls.behind;
        kept = false;
        break;
      }
      const float inverse = 1.0f / clip[3];
      const float gx = fixed4(clip[0] * inverse), gy = fixed4(clip[1] * inverse);
      const std::int32_t depth = static_cast<std::int32_t>(clip[2] * inverse);   // `vftoi4` then `>> 4`: the integer part
      const bool nearer = depth < nearCut, deeper = farLimit < static_cast<float>(depth), outside = gx < kWindowLow || gx > kWindowHigh || gy < kWindowLow || gy > kWindowHigh;
      if (nearer || deeper || outside) {
        culls.nearCut += nearer;
        culls.farLimit += !nearer && deeper;
        culls.window += !nearer && !deeper && outside;
        kept = false;
        break;
      }
      CourseCardVertex2d out2d;
      out2d.x = gx - kScreenOffsetX;
      out2d.y = 2.0f * (gy - kScreenOffsetY);
      out2d.depth = depth;
      out2d.colour = v.colour;
      out2d.alpha = alphaOf(depth, nearCut, fade);
      out.vertices.push_back(out2d);
    }
    if (closeStrip(out, begin, kept)) ++culls.kept;
  }
}

// The route (`0x258D08`, part 0): every corner is sent; one behind the camera, deeper than the route's far limit or outside the window gets ADC (its triangle is not drawn). The colour is
// `(z * colour(0x5F) >> 8) + colour(0x5D)` per channel with z = depth >> 3 (0 when, unsigned, above 0x7E), the GS keeping the low byte; the alpha 0x40; the z sent is that z.
void projectRoute(const MenuCourseCardSceneArt& scene, const Matrix& total, float farLimit, const CourseCardRouteColours& colours, CourseCardStrips& out, CourseCardCulls& culls) {
  const auto channel = [](std::uint32_t word, int shift) { return static_cast<std::int32_t>((word >> shift) & 0xFF); };
  out.vertices.reserve(scene.routeVertices.size());
  for (std::size_t s = 0; s + 1 < scene.routeStripStarts.size(); ++s) {
    const std::size_t begin = out.vertices.size();
    for (std::uint32_t i = scene.routeStripStarts[s]; i < scene.routeStripStarts[s + 1] && i < scene.routeVertices.size(); ++i) {
      const std::array<std::int16_t, 3>& p = scene.routeVertices[i];
      float clip[4];
      for (int j = 0; j < 4; ++j) clip[j] = static_cast<float>(p[0]) * total.m[0][j] + static_cast<float>(p[1]) * total.m[1][j] + static_cast<float>(p[2]) * total.m[2][j] + total.m[3][j];
      CourseCardVertex2d v;
      const bool behind = !(clip[3] > kNearestW) || !std::isfinite(clip[0]) || !std::isfinite(clip[1]) || !std::isfinite(clip[2]);
      std::int32_t depth = 0;
      if (!behind) {
        const float inverse = 1.0f / clip[3];
        const float gx = fixed4(clip[0] * inverse), gy = fixed4(clip[1] * inverse);
        depth = static_cast<std::int32_t>(clip[2] * inverse);
        v.x = gx - kScreenOffsetX;
        v.y = 2.0f * (gy - kScreenOffsetY);
        v.kick = static_cast<float>(depth) <= farLimit && gx >= kRouteWindowLow && gx <= kRouteWindowHigh && gy >= kRouteWindowLow && gy <= kRouteWindowHigh;
      } else {
        v.kick = false;
      }
      culls.routeAdc += v.kick ? 0 : 1;
      std::uint32_t z = static_cast<std::uint32_t>(depth >> 3);
      if (z > kRouteLastZ) z = 0;
      const auto shade = [&](int shift) { return static_cast<std::uint32_t>((static_cast<std::int32_t>(z) * channel(colours.scale, shift) >> 8) + channel(colours.base, shift)) & 0xFFu; };
      v.depth = static_cast<std::int32_t>(z);
      v.colour = shade(0) | shade(8) << 8 | shade(16) << 16;
      v.alpha = kRouteAlpha;
      out.vertices.push_back(v);
    }
    closeStrip(out, begin, true);
  }
}

}  // namespace

std::array<float, 7> courseCardCameraBlock(const MenuCourseCardArt& art, const CourseCardCamera& camera) {
  std::array<float, 7> block{};
  if (camera.scene >= art.scenes.size()) return block;
  const MenuCourseCardSceneArt& scene = art.scenes[camera.scene];
  const std::size_t count = scene.path.size();
  if (count == 0) return block;
  const std::size_t at = camera.pointIndex % count;
  const std::int64_t back = (static_cast<std::int64_t>(at) + static_cast<std::int64_t>(count) - kLookBack * camera.direction) % static_cast<std::int64_t>(count);
  std::array<float, 3> eye = scene.path[at], target = scene.path[static_cast<std::size_t>(back < 0 ? back + static_cast<std::int64_t>(count) : back)];
  eye[1] -= art.eyeDrop;
  if (count == kOddPathPoints) {
    eye[0] -= kOddShiftX, eye[2] -= kOddShiftZ;
    target[0] -= kOddShiftX, target[2] -= kOddShiftZ;
  }
  for (std::size_t k = 0; k < 3; ++k) eye[k] *= kWorldScale, target[k] *= kWorldScale;
  const float dx = target[0] - eye[0], dy = target[1] - eye[1], dz = target[2] - eye[2];
  block[1] = core::arctangent2Core(dx, dz);                                   // the yaw `0x1DE0E14`
  block[0] = -core::arctangent2Core(dy, std::sqrt(dx * dx + dz * dz));         // the pitch `0x1DE0E10`, the other way
  block[2] = 0.0f;                                                             // the roll `0x1DE0E18`
  block[4] = eye[0], block[5] = eye[1], block[6] = eye[2];
  return block;
}

CourseCardView courseCardView(const MenuCourseCardArt& art, const CourseCardCamera& camera, const CourseCardRouteColours& colours, CourseCardCulls* cullsOut) {
  CourseCardCulls ignored;
  CourseCardCulls& culls = cullsOut != nullptr ? *cullsOut : ignored;
  CourseCardView view;
  if (camera.scene >= art.scenes.size()) return view;
  const MenuCourseCardSceneArt& scene = art.scenes[camera.scene];
  if (scene.path.empty()) return view;
  const Matrix total = multiply(menu::camera(courseCardCameraBlock(art, camera)), projection(art.projection, art.mirrored));
  // The GS's order (the calls' reversed): the parts model's flagged parts from the highest down (each `0x259098` call one chunk), then the route, then the base parts 2, 1, 0.
  if (scene.pointsPerRow != 0) {
    const std::size_t row = (camera.pointIndex % scene.path.size()) / scene.pointsPerRow;
    if (row < scene.rows.size()) {
      const std::array<std::uint8_t, 16>& r = scene.rows[row];
      for (std::size_t p = std::min(scene.parts.size(), r.size() - 2); p-- > 0;) {
        if (r[2 + p] == 1) project(scene, scene.parts[p], total, camera.nearCut, camera.fade, art.farLimit, view.parts, culls);
      }
    }
  }
  projectRoute(scene, total, art.routeFarLimit, colours, view.route, culls);
  for (std::size_t p = std::min(kBaseParts, scene.base.size()); p-- > 0;) project(scene, scene.base[p], total, 0, 0, art.farLimit, view.base, culls);
  return view;
}

const CourseCardView& CourseCardViewMemo::view(const MenuCourseCardArt& art, const CourseCardCamera& camera, const CourseCardRouteColours& colours) {
  if (art_ != &art || camera_ != camera || colours_ != colours) {
    view_ = courseCardView(art, camera, colours);
    art_ = &art, camera_ = camera, colours_ = colours;
  }
  return view_;
}

}  // namespace kamata::render::menu
