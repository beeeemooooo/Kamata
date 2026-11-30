// The logo's model as the renderer reads it (src/render/frontend/logo_model.h): the five parts cut into triangles with the environment blocks (types 6 to 9) at the head of each part's range, the camera and ambient light of the game's set-up, and the refusals. Made-up parts; no byte of the game is in it.
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "render/frontend/logo_model.h"

using namespace kamata::render;
namespace assets = kamata::assets;

namespace {

// A part of two blocks: a block of `type` with one triangle and a block of another type with one triangle, so that the order the model keeps is visible in the first vertex's x.
assets::geometry::CarPart part(float firstX, std::uint8_t firstType, std::uint8_t secondType) {
  assets::geometry::CarPart p;
  for (int v = 0; v < 6; ++v) {
    assets::geometry::CarVertex vertex{};
    vertex.position[0] = v < 3 ? firstX : firstX + 100.0f;
    vertex.position[1] = static_cast<float>(v);
    vertex.normal[2] = -1.0f;
    p.mesh.vertices.push_back(vertex);
  }
  p.mesh.indices = {0, 1, 2, 3, 4, 5};
  p.mesh.ranges.push_back({{0, 3, {}}, firstType});
  p.mesh.ranges.push_back({{3, 3, {}}, secondType});
  return p;
}

assets::LogoFile file() {
  assets::LogoFile f;
  for (int i = 0; i < 5; ++i) f.parts.push_back(part(static_cast<float>(i) * 1000.0f, i == 2 ? 3 : 6, i == 2 ? 7 : 3));   // part 2 lists its plain block first and its environment block second
  f.images.resize(3);
  for (std::size_t i = 0; i < f.images.size(); ++i) f.images[i].chain = static_cast<std::uint32_t>(i);
  return f;
}

assets::LogoSceneWords words() {
  assets::LogoSceneWords w;
  w.focal = 554.0f, w.yScale = 0.5f;
  return w;
}

void parts() {
  const auto built = buildLogoModel(file(), words());
  CHECK(built.ok());
  const LogoModel& m = built.value;
  CHECK(m.vertices.size() == 30 && m.environmentImage == 1);
  for (std::size_t i = 0; i < kLogoParts; ++i) {
    CHECK(m.parts[i].first == 6 * i && m.parts[i].count == 6 && m.parts[i].environmentCount == 3);
    // The environment block is the head of the range: part 2's was listed second and is first here, the plain block follows.
    const float x = static_cast<float>(i) * 1000.0f;
    const float envFirst = i == 2 ? x + 100.0f : x, plainFirst = i == 2 ? x : x + 100.0f;
    CHECK(m.vertices[m.parts[i].first].position[0] == envFirst && m.vertices[m.parts[i].first + 3].position[0] == plainFirst);
  }
  CHECK(m.vertices[0].normal[2] == -1.0f);
}

void scene() {
  const auto built = buildLogoModel(file(), words());
  CHECK(built.ok());
  const LogoScene& s = built.value.scene;
  CHECK(s.focal == 554.0f && s.yScale == 0.5f && s.cameraZ == -108.0f && s.ambient == 0.25f);
}

void refusals() {
  assets::LogoFile few = file();
  few.parts.pop_back();
  CHECK(!buildLogoModel(few, words()).ok());   // not five parts
  assets::LogoFile empty = file();
  empty.parts[3].mesh.ranges.clear();
  CHECK(!buildLogoModel(empty, words()).ok());   // a part with no triangle
  assets::LogoFile past = file();
  past.parts[1].mesh.ranges[1].draw.indexCount = 9;
  CHECK(!buildLogoModel(past, words()).ok());   // a block that runs past the index list
  assets::LogoFile outside = file();
  outside.parts[0].mesh.indices[4] = 99;
  CHECK(!buildLogoModel(outside, words()).ok());   // an index outside the mesh
  assets::LogoFile noSphere = file();
  noSphere.images[1].chain = 2;
  CHECK(!buildLogoModel(noSphere, words()).ok());   // no picture of chain 1
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runLogoModelUnit() {
  parts();
  scene();
  refusals();
  if (g_failures != 0) {
    std::printf("logo_model_unit: %d checks failed\n", g_failures);
    return 1;
  }
  std::printf("logo_model_unit: ok\n");
  return 0;
}
