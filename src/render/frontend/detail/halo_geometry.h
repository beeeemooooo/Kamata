#pragma once
// What the halo shader's draws share (scene.hlsl `MODE_HALO`; docs/behaviour/course-lamps.md 2.5): the camera as the halos' arithmetic reads it, a world point in the game's picture units and in clip
// space, and the vertex that carries a lamp's disc to the pixel shader. Used by the course's lamps (lamp_draws.cpp) and the cars' lamp glow (car_glow_draws.cpp).
#include <algorithm>

#include "core/rotation.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/projection.h"
#include "view/view_facts.h"

namespace kamata::render::detail {

// The game's picture: 640 columns across the reference width and 224 field lines down (the focal lengths of `smoke_draws.cpp`: the half width and half height of the view rectangle).
inline constexpr float kColumns = kReferenceColumns, kHalfColumns = kReferenceColumns / 2.0f, kFieldLines = kReferenceRows / 2.0f, kHalfFieldLines = kReferenceRows / 4.0f;
// A game alpha byte as a factor: 128 is one.
inline constexpr float kAlphaOne = 1.0f / 128.0f;

// The camera as the halos' arithmetic reads it.
struct Eye {
  core::Vec4 position, right, down, forward;
  float tanAcross, tanDown, focal;   // the tangents of the half fields of view; the game's focal length (320 columns over the horizontal tangent)
  const core::Mat4* viewProjection;
  float width, height, aspect;
};

// A point of the world in the camera's frame and in the game's picture units: the view depth, the columns and the field lines from the picture's centre.
struct Seen {
  float depth, column, line;
};
inline Seen seen(const Eye& eye, const float p[3]) {
  const float dx = p[0] - eye.position.x, dy = p[1] - eye.position.y, dz = p[2] - eye.position.z;
  const float depth = dx * eye.forward.x + dy * eye.forward.y + dz * eye.forward.z;
  const float right = dx * eye.right.x + dy * eye.right.y + dz * eye.right.z;
  const float down = dx * eye.down.x + dy * eye.down.y + dz * eye.down.z;
  return {depth, right / (depth * eye.tanAcross) * kHalfColumns, down / (depth * eye.tanDown) * kHalfFieldLines};
}

// The clip position of a world point through the frame's (jittered) matrix, as a point of the picture in clip units and its depth for the depth buffer (reversed-Z, clamped to the buffer's range).
struct Placed {
  float x, y, z;
};
inline Placed place(const Eye& eye, const float p[3]) {
  const core::Vec4 clip = core::transform(*eye.viewProjection, {p[0], p[1], p[2], 1.0f});
  return {clip.x / clip.w, clip.y / clip.w, std::clamp(clip.z / clip.w, 0.0f, 1.0f)};
}

// The vertex layout of the glow and glare shaders (scene.hlsl, `MODE_HALO` and `MODE_GLARE`). A halo's vertex carries the lamp's constants too: position (clip x, clip y, the disc's depth), normal (the
// lamp's centre in the picture's columns and lines, its disc's radius in columns), colour (the disc's bytes over 255, this vertex's alpha), uv (the vertex's place on the disc), colourB (the centre in output pixels, the disc's alpha).
struct HaloVertex {
  float x, y, z;
  float centreColumn, centreLine, scale;
  float disc[3];
  float alpha;
  float discU, discV;
  float centreX, centreY, discAlpha;
};
inline void addHaloVertex(EffectGeometry& effects, const HaloVertex& h) {
  SceneVertex v;
  v.position[0] = h.x; v.position[1] = h.y; v.position[2] = h.z;
  v.normal[0] = h.centreColumn; v.normal[1] = h.centreLine; v.normal[2] = h.scale;
  for (int c = 0; c < 3; ++c) v.colour[c] = h.disc[c];
  v.colour[3] = h.alpha * kAlphaOne;
  v.uv[0] = h.discU; v.uv[1] = h.discV;
  v.colourB[0] = h.centreX; v.colourB[1] = h.centreY; v.colourB[2] = h.discAlpha;
  effects.vertices.push_back(v);
}

inline Eye makeEye(const CommandStream& stream, const view::CameraFacts& camera) {
  const GamePicture picture = gamePictureOf(camera);
  Eye eye;
  eye.position = camera.pose.row[3];
  eye.right = camera.pose.row[0];
  eye.down = camera.pose.row[1];
  eye.forward = camera.pose.row[2];
  eye.tanDown = picture.tanDown;
  eye.tanAcross = picture.tanAcross;
  eye.focal = picture.focal;
  eye.viewProjection = &stream.frame.viewProjection;
  eye.width = static_cast<float>(stream.frame.renderWidth);
  eye.height = static_cast<float>(stream.frame.renderHeight);
  eye.aspect = eye.width / eye.height;
  return eye;
}

}  // namespace kamata::render::detail
