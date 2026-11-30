#pragma once
// The picture's projection as the game keeps it in the camera block (0x1DE0CB0, nine words; docs/behaviour/draw-select.md 6): 0x220A90 makes the view-to-screen matrix from them,
// and 0x220E10 puts the world-to-view matrix (the camera's, `CameraState::worldToView`) before it, for the world-to-screen matrix 0x1DE0D20 that the car cull reads. The
// screen it maps to is the graphics chip's window (16.4 fixed point, centre 2048): that is the game's own arithmetic, ported as it is; nothing here is the window's or the
// renderer's settings (K3 plan decisions 1: the stock values).
#include "core/rotation.h"
#include "core/vec4.h"
#include "sim/camera_state.h"

namespace kamata::sim {

struct Projection {
  float focal = 0;        // +0x00: the camera's focal length (`CameraState::focal`)
  float xScale = 0;       // +0x04: 1.0 in a race (written by 0x200128)
  float yScale = 0;       // +0x08: 0.46 (the word 0x332688)
  float centreX = 0;      // +0x0C: 2048
  float centreY = 0;      // +0x10: 2048
  float depthMin = 0;     // +0x14: 1.0
  float depthMax = 0;     // +0x18: 16777215 (the word 0x33268C)
  float nearDistance = 0; // +0x1C (`CameraState::nearDistance`)
  float farDistance = 0;  // +0x20 (`CameraState::farDistance`)
};

// The camera block's nine words in a race: the camera's own (`CameraState`: the focal length, the near and far planes), the executable's two words (the y scale and the depth
// maximum) and the immediates of 0x200128 (the x scale 1.0, the centre 2048 in both axes, the depth minimum 1.0).
inline constexpr float kProjectionXScale = 1.0f, kProjectionCentre = 2048.0f, kProjectionDepthMin = 1.0f;

inline Projection projectionOf(const CameraState& camera, float yScale, float depthMax) {
  Projection p;
  p.focal = camera.focal;
  p.xScale = kProjectionXScale;
  p.yScale = yScale;
  p.centreX = p.centreY = kProjectionCentre;
  p.depthMin = kProjectionDepthMin;
  p.depthMax = depthMax;
  p.nearDistance = camera.nearDistance;
  p.farDistance = camera.farDistance;
  return p;
}

// 0x220A90: the view-to-screen matrix, every operation in the original's order (the divisions are plain float divisions).
inline core::Mat4 viewToScreen(const Projection& p) {
  const float negNear = -p.nearDistance;
  const float farTimesNear = p.farDistance * p.nearDistance;
  const float farTimesMin = p.farDistance * p.depthMin;
  const float negMin = -p.depthMin;
  const float lower = negNear * p.depthMax + farTimesMin;   // -near * depthMax + far * depthMin
  const float span = negNear + p.farDistance;               // far - near
  const float upper = farTimesNear * (negMin + p.depthMax); // far * near * (depthMax - depthMin)
  core::Mat4 m{};
  m.row[0] = {p.xScale, 0.0f, 0.0f, 0.0f};
  m.row[1] = {0.0f, p.yScale, 0.0f, 0.0f};
  m.row[2] = {p.centreX / p.focal, p.centreY / p.focal, (lower / span) / p.focal, 1.0f / p.focal};
  m.row[3] = {0.0f, 0.0f, (upper / span) / p.focal, 0.0f};
  return m;
}

// 0x220E10 (the one-view branch): the world-to-view matrix, then the view-to-screen one: a point through both.
inline core::Mat4 worldToScreen(const core::Mat4& worldToView, const core::Mat4& viewToScreenMatrix) { return core::rotateRows(viewToScreenMatrix, worldToView); }

}  // namespace kamata::sim
