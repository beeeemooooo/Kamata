#pragma once
// The opening cinematic's colour grade (docs/behaviour/cinematic.md 3.6, the game's 0x2478C0): the scene colour's channels go through the tone curve and are mixed by the three colour words, in place. It runs after the
// executor and before the depth of field, as the game appends its packets to the post list in that order. The pass owns the scratch picture the graded colour is drawn into (a picture cannot be read and written in one draw).
#include <memory>

#include "core/status.h"
#include "render/frontend/command_stream.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::render {

class GradePass {
 public:
  // Throws rhi::Error for a device failure or targets that are not the scene's.
  GradePass(rhi::Device& device, const SceneTargets& targets);
  ~GradePass();
  GradePass(const GradePass&) = delete;
  GradePass& operator=(const GradePass&) = delete;

  // Appends the two draws to `cl` (open, the caller's); nothing is recorded for a grade that is off. The scene colour is left a render target. Fails, touching nothing, for a number that is not finite.
  core::Status record(rhi::CommandList& cl, const ColourGrade& grade);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render
