#pragma once
// The vertex every scene mesh and every frame's own effect geometry is made of (the executor's vertex layout: render/execute/pipelines.cpp checks it). Its own header so that the command
// stream (the frame's contract with the executor) does not include the whole load-time scene.

namespace kamata::render {

// One vertex of every mesh: course, sky and car parts alike (a mesh of the course has a zero normal). A billboard corner (`Material::billboard`) is the exception: its `position` is the anchor, its
// `normal` the corner's offset in the quad's own frame, and the shader turns the offset to face the camera and blends `colour` and `colourB` (docs/behaviour/course-draw-passes.md 8). The world's own axes and units: y is down
// and a car's front is +z (docs/behaviour/render-frontend.md 1).
struct SceneVertex {
  float position[3] = {};
  float normal[3] = {};
  float colour[4] = {};  // 1.0 is the original's byte 0x80; a colour may be above 1 (the modulate brightens up to twice)
  float uv[2] = {};      // 0 to 1 across the texture
  float colourB[3] = {};  // a billboard corner's second colour (the frame's billboard weight blends `colour` to it, `view::BillboardFacts`); zero for every other vertex
};


}  // namespace kamata::render
