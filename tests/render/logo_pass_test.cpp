// The pass that draws the Namco logo (src/render/logo_pass) on the GPU, on every hardware adapter, with the D3D12 debug layer on: a draw list made here drawn into the logo's picture and
// shown on an offscreen output, read back and checked at hand-chosen pixels: a point is one field pixel (a column and two rows), the fog darkens it, a triangle and a sprite are added or laid
// over by their alpha, the shade covers the picture, the feedback lays nine copies of the field before it over the plate's black in whole bytes (and nothing after `restart`), the picture is shown 4:3 and centred on a wider
// output, and a draw the pass cannot take is refused. Exit codes: 0 passed, 1 a check failed or the device was lost, 77 nothing could run (as the executor's test).
#include <array>
#include <optional>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/texture/cpu_texture.h"
#include "render/execute/readback.h"
#include "render/frontend/logo_draw.h"
#include "render/frontend/logo_model.h"
#include "render/logo_pass/plan/logo_glow.h"
#include "render/logo_pass/logo_art.h"
#include "render/logo_pass/logo_pass.h"
#include "render/logo_pass/logo_recorder.h"
#include "rhi/error.h"

using namespace kamata::render;
namespace rhi = kamata::rhi;
namespace assets = kamata::assets;
namespace view = kamata::view;

namespace {

int g_failures = 0;
#define CHECK(cond)                                                   \
  do {                                                                \
    if (!(cond)) {                                                    \
      std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                   \
    }                                                                 \
  } while (0)

// The output is 640 x 480: the picture (640 x 448, shown 4:3 at the output's height) is 640 wide there, so a field pixel is one column; a field line is 480 / 224 rows, so a row is checked at the middle of the line's.
constexpr std::uint32_t kWidth = 640, kHeight = 480;
std::uint32_t rowOf(float line) { return static_cast<std::uint32_t>((line + 0.5f) * static_cast<float>(kHeight) / kLogoHeight); }

struct Pixel {
  int r, g, b, a;
};
Pixel at(const std::vector<std::uint8_t>& image, std::uint32_t x, std::uint32_t y, std::uint32_t width = kWidth) {
  const std::size_t i = (std::size_t{y} * width + x) * 4;
  return {image[i], image[i + 1], image[i + 2], image[i + 3]};
}
bool is(const Pixel& p, int r, int g, int b, int tolerance = 2) { return std::abs(p.r - r) <= tolerance && std::abs(p.g - g) <= tolerance && std::abs(p.b - b) <= tolerance && p.a == 255; }

// A picture of a solid colour the game's way: indexed, one palette entry (the game's word: red low, alpha 0x80 opaque).
assets::CpuTexture solid(std::uint32_t word, std::uint32_t size) {
  assets::CpuTexture texture;
  texture.width = texture.height = size;
  texture.indexed = true;
  texture.indices.assign(std::size_t{size} * size, 1);
  texture.palette[1] = word;
  return texture;
}

LogoPoint point(float x, float y, std::uint8_t red, std::uint8_t fog = 255) {
  LogoPoint p;
  p.x = x, p.y = y;
  p.colour = {red, 0, 0, 0x80};
  p.fog = fog;
  return p;
}

// A model of five plates, each one triangle with its face to the camera (the normal towards -z), the first at the middle of the field, and a scene with the game's ambient colour: the sphere's picture
// (a solid colour) is added at the ambient (the oracle's light matrix is zero, render-logo.md 4). The part's own frame is the game's: x across, y down, so the triangle's corners (-10, -10), (10, -10) and (0, 10) are a plate of 20 by 20.
LogoModel plates() {
  LogoModel model;
  for (std::size_t i = 0; i < kLogoParts; ++i) {
    const float x = static_cast<float>(i) * 40.0f - 80.0f;   // parts side by side from -80 to 80
    const float corners[3][2] = {{x - 10.0f, -10.0f}, {x + 10.0f, -10.0f}, {x, 10.0f}};
    for (const auto& corner : corners) {
      LogoModelVertex v;
      v.position[0] = corner[0], v.position[1] = corner[1], v.position[2] = 0.0f;
      v.normal[2] = -1.0f;
      model.vertices.push_back(v);
    }
    model.parts[i] = {static_cast<std::uint32_t>(3 * i), 3, 3};
  }
  model.environmentImage = 0;
  model.scene.focal = 108.0f, model.scene.yScale = 1.0f, model.scene.cameraZ = -108.0f;   // one unit of the model is one field pixel at the origin
  model.scene.ambient = 0.25f;
  return model;
}

struct Rig {
  rhi::Device& device;
  std::vector<std::vector<std::uint8_t>> texels;
  std::unique_ptr<LogoPass> pass;
  std::shared_ptr<rhi::Texture> output;
  std::uint32_t width, height;

  Rig(rhi::Device& d, std::uint32_t w, std::uint32_t h) : device(d), width(w), height(h) {
    texels.push_back(assets::toRgba8(solid(0x800000FFu, 8)));   // red, opaque
    const PictureView views[] = {{8, 8, texels[0]}};
    pass = std::make_unique<LogoPass>(device, views, plates(), 1);
    rhi::TextureDesc desc;
    desc.fmt = rhi::Format::RGBA8Unorm;
    desc.w = w;
    desc.h = h;
    desc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
    desc.name = "logo test output";
    output = device.createTexture(desc);
  }

  // One field drawn and read back (`ok` false when the pass refused it).
  std::vector<std::uint8_t> draw(const LogoDraw& list, bool* ok = nullptr) {
    rhi::CommandList* cl = device.begin();
    const kamata::core::Status status = pass->record(*cl, list, *output, 0);
    device.wait(device.submit(cl));
    if (ok) *ok = status.ok();
    else CHECK(status.ok());
    return readTexture(device, *output);
  }
};

void run(rhi::Device& device) {
  Rig rig(device, kWidth, kHeight);

  // A point is one field pixel; the rest is black and the picture is opaque.
  LogoDraw one;
  one.points.push_back(point(100.0f, 50.0f, 200));
  one.points.push_back(point(300.5f, 60.9f, 100, 128));   // the pixel that holds the place, and the fog at half
  auto image = rig.draw(one);
  CHECK(is(at(image, 100, rowOf(50)), 200, 0, 0));
  CHECK(is(at(image, 99, rowOf(50)), 0, 0, 0) && is(at(image, 101, rowOf(50)), 0, 0, 0) && is(at(image, 100, rowOf(48)), 0, 0, 0) && is(at(image, 100, rowOf(52)), 0, 0, 0));
  CHECK(is(at(image, 300, rowOf(60)), 50, 0, 0, 1));

  // A sprite is its picture's texels multiplied by the colour (0x80 is one) and laid over by the alpha; added, it adds.
  LogoDraw sprites;
  LogoSprite over;
  over.image = 0;
  over.x0 = 10, over.y0 = 10, over.x1 = 20, over.y1 = 20;
  over.colour = {0x80, 0x80, 0x80, 0x80};
  sprites.sprites.push_back(over);
  sprites.points.push_back(point(30.0f, 15.0f, 90));
  LogoSprite added = over;
  added.x0 = 25, added.x1 = 35, added.additive = true;
  added.colour = {0x40, 0x80, 0x80, 0x80};   // half the red
  sprites.sprites.push_back(added);
  image = rig.draw(sprites);
  CHECK(is(at(image, 15, rowOf(15)), 255, 0, 0) && is(at(image, 15, rowOf(8)), 0, 0, 0) && is(at(image, 15, rowOf(22)), 0, 0, 0) && is(at(image, 8, rowOf(15)), 0, 0, 0) && is(at(image, 21, rowOf(15)), 0, 0, 0));
  CHECK(is(at(image, 30, rowOf(15)), 90, 0, 0));   // the points come after the sprites: laid over the added one
  CHECK(is(at(image, 26, rowOf(15)), 128, 0, 0, 2));

  // The shade covers the picture over what is there; a triangle is added by its alpha.
  LogoDraw shaded;
  shaded.points.push_back(point(100.0f, 50.0f, 200));
  shaded.shade = 0.5f;
  image = rig.draw(shaded);
  CHECK(is(at(image, 100, rowOf(50)), 100, 0, 0));
  LogoDraw triangle;
  LogoTriangle t;
  t.x0 = 200, t.y0 = 100, t.x1 = 260, t.y1 = 100, t.x2 = 200, t.y2 = 160;
  t.colour = {100, 0, 0, 0x80};
  triangle.triangles.push_back(t);
  triangle.triangles.push_back(t);   // twice: the two add
  image = rig.draw(triangle);
  CHECK(is(at(image, 210, rowOf(110)), 200, 0, 0) && is(at(image, 255, rowOf(150)), 0, 0, 0));   // inside; outside the hypotenuse

  // The model's parts: a plate facing the camera shows the sphere's picture at the middle (a solid colour here) at the ambient colour, 255 * 0.25; at depth 108 a unit of the
  // part is a field pixel, so the second part's triangle (x -50 to -30 about -40) is at columns 270 to 290 of the field, centred 320 - 40; at twice the depth it is half the size about the middle.
  LogoDraw plate;
  plate.parts[1] = {true, 0.0f, 0.0f, 0.0f};
  image = rig.draw(plate);
  CHECK(is(at(image, 280, rowOf(106)), 64, 0, 0, 3) && is(at(image, 262, rowOf(106)), 0, 0, 0) && is(at(image, 280, rowOf(124)), 0, 0, 0) && is(at(image, 320, rowOf(106)), 0, 0, 0));   // not the first or the third part
  plate.parts[1].translationZ = 108.0f;
  image = rig.draw(plate);
  CHECK(is(at(image, 300, rowOf(110)), 64, 0, 0, 3) && is(at(image, 280, rowOf(106)), 0, 0, 0));
  plate.parts[1] = {true, 3.14159265f, 0.0f, 0.0f};   // turned about x by a half turn: its face is away (the normal towards +z): the same colour from the picture's corner
  image = rig.draw(plate);
  CHECK(is(at(image, 280, rowOf(118)), 64, 0, 0, 3));
  plate.parts[2] = {true, 0.0f, 0.0f, 0.0f};   // two parts, each as it is
  plate.parts[1] = {true, 0.0f, 0.0f, 0.0f};
  image = rig.draw(plate);
  CHECK(is(at(image, 280, rowOf(106)), 64, 0, 0, 3) && is(at(image, 320, rowOf(106)), 64, 0, 0, 3));
  LogoDraw both = plate;   // the model is added to by the rest of the field: a point over it
  both.points.push_back(point(280.0f, 106.0f, 90));
  image = rig.draw(both);
  CHECK(is(at(image, 280, rowOf(106)), 90, 0, 0, 3));

  // The feedback lays nine copies of the field before this one over the picture, a field pixel apart each way; each copy is weighed by the draw's alpha times the picture's own alpha.
  rig.pass->restart();
  rig.draw(one);
  LogoDraw feedback;
  feedback.feedbackAlpha = 0x80;
  image = rig.draw(feedback);
  CHECK(is(at(image, 99, rowOf(49)), 200, 0, 0, 0) && is(at(image, 100, rowOf(50)), 200, 0, 0, 0) && is(at(image, 101, rowOf(51)), 200, 0, 0, 0) && is(at(image, 98, rowOf(50)), 0, 0, 0, 0) && is(at(image, 102, rowOf(50)), 0, 0, 0, 0));
  rig.draw(one);
  feedback.feedbackAlpha = 0x20;
  image = rig.draw(feedback);
  CHECK(is(at(image, 100, rowOf(50)), 50, 0, 0, 0) && is(at(image, 101, rowOf(51)), 50, 0, 0, 0));   // a quarter alpha: a quarter of the red
  LogoDraw faint;   // a picture whose alpha is 0.375 (an added triangle of alpha 0x30 leaves 0x30 in the alpha channel and 255 * 0.375 in the red)
  LogoTriangle wash;
  wash.x0 = 200, wash.y0 = 100, wash.x1 = 260, wash.y1 = 100, wash.x2 = 200, wash.y2 = 160;
  wash.colour = {255, 0, 0, 0x30};
  faint.triangles.push_back(wash);
  // The glow of a picture whose neighbouring pixels differ, exactly: a block of points (a field pixel each) of different reds and alphas is the picture before; `foldGlow` over the nine taps read from it (the
  // reds from the output, the alphas from how the points were made) is compared with the GPU's pixel at every pixel of the block and its rim, with the glow's alpha 0x80 and 0x20. A float blend would differ
  // by levels here (and from the glow of a flat picture: 96 at a weight of 0.375 comes out 93, not 94.6), and the GPU and the twin must agree to the level; the values are reported if they do not.
  const auto blockAlpha = [](int x, int line) -> std::uint8_t { return (x >= 100 && x < 108 && line >= 50 && line < 58) ? static_cast<std::uint8_t>(0x30 + 0x10 * ((x + 2 * line) % 5)) : std::uint8_t{0}; };
  LogoDraw block;
  for (int line = 50; line < 58; ++line) {
    for (int x = 100; x < 108; ++x) {
      LogoPoint p = point(static_cast<float>(x), static_cast<float>(line), static_cast<std::uint8_t>(60 + 23 * ((3 * x + line) % 8)));
      p.colour.alpha = blockAlpha(x, line);
      block.points.push_back(p);
    }
  }
  const auto glowAgrees = [&](const std::vector<std::uint8_t>& before, const std::vector<std::uint8_t>& after, std::uint32_t vertexAlpha, int* differing) {
    int wrong = 0;
    for (int line = 47; line < 61; ++line) {
      for (int x = 97; x < 111; ++x) {
        std::array<std::optional<GlowTexel>, kGlowCopies> taps{};
        for (std::size_t k = 0; k < kGlowCopies; ++k) {
          const int sx = x - kGlowOffsets[k].x, sy = line - kGlowOffsets[k].y;
          taps[k] = GlowTexel{static_cast<std::uint8_t>(at(before, static_cast<std::uint32_t>(sx), rowOf(static_cast<float>(sy))).r), 0, 0, blockAlpha(sx, sy)};
        }
        bool differ = false;
        for (std::size_t k = 1; k < kGlowCopies; ++k) differ = differ || taps[k]->red != taps[0]->red || taps[k]->alpha != taps[0]->alpha;
        if (differ && differing != nullptr) ++*differing;
        const int expected = foldGlow(taps, vertexAlpha).red, got = at(after, static_cast<std::uint32_t>(x), rowOf(static_cast<float>(line))).r;
        if (got != expected && wrong++ < 8) std::printf("    glow pixel (%d, line %d), vertex alpha %u: GPU %d, foldGlow %d\n", x, line, vertexAlpha, got, expected);
      }
    }
    return wrong == 0;
  };
  for (const std::uint32_t vertexAlpha : {0x80u, 0x20u}) {
    rig.pass->restart();
    const std::vector<std::uint8_t> blockPicture = rig.draw(block);
    feedback.feedbackAlpha = vertexAlpha;
    image = rig.draw(feedback);
    int differing = 0;
    CHECK(glowAgrees(blockPicture, image, vertexAlpha, &differing));
    CHECK(differing > 40);   // the block and its rim have taps that differ from one another
  }
  // A flat picture: 96 at a weight of 0.375 comes out 93 (the nine copies of the twin), and the stronger wash likewise.
  rig.draw(faint);
  feedback.feedbackAlpha = 0x80;
  const std::vector<std::uint8_t> washPicture = rig.draw(faint);
  image = rig.draw(feedback);
  std::array<std::optional<GlowTexel>, kGlowCopies> inner;
  inner.fill(GlowTexel{static_cast<std::uint8_t>(at(washPicture, 208, rowOf(110)).r), 0, 0, 0x30});
  CHECK(at(washPicture, 208, rowOf(110)).r == 96 && foldGlow(inner, 0x80).red == 93 && at(image, 208, rowOf(110)).r == 93);
  wash.colour.alpha = 0x50;
  faint.triangles[0] = wash;
  const std::vector<std::uint8_t> strongPicture = rig.draw(faint);
  image = rig.draw(feedback);
  inner.fill(GlowTexel{static_cast<std::uint8_t>(at(strongPicture, 208, rowOf(110)).r), 0, 0, 0x50});
  CHECK(at(image, 208, rowOf(110)).r == foldGlow(inner, 0x80).red);
  rig.draw(one);
  rig.pass->restart();   // the logo begins again: the field before it is black
  feedback.feedbackAlpha = 0x80;
  image = rig.draw(feedback);
  CHECK(is(at(image, 100, rowOf(50)), 0, 0, 0));

  // A wider output shows the picture 4:3 in the middle and black at the sides.
  Rig wide(device, 1280, 540);   // the picture is 720 wide, from column 280
  LogoDraw edge;
  edge.points.push_back(point(0.0f, 0.0f, 255));
  edge.points.push_back(point(639.0f, 223.0f, 255));
  image = wide.draw(edge);
  CHECK(is(at(image, 100, 5, 1280), 0, 0, 0, 0) && at(image, 280, 0, 1280).r > 200 && is(at(image, 1000, 100, 1280), 0, 0, 0));
  CHECK(at(image, 999, 539, 1280).r > 200 && is(at(image, 1100, 539, 1280), 0, 0, 0));

  // The picture of the last field again (a picture between two ticks): the same pixels on another output, with no field drawn and the history untouched, so the next field's feedback still reads the field
  // and not the repeat; before any field, and onto an output that is not RGBA8, it is refused.
  Rig repeat(device, kWidth, kHeight);
  rhi::TextureDesc other;
  other.fmt = rhi::Format::RGBA8Unorm, other.w = kWidth, other.h = kHeight, other.usage = rhi::UseRenderTarget | rhi::UseShaderRead, other.name = "logo test repeat output";
  const auto second = device.createTexture(other);
  {
    rhi::CommandList* cl = device.begin();
    const kamata::core::Status early = repeat.pass->show(*cl, *second);
    device.wait(device.submit(cl));
    CHECK(!early.ok());   // no field yet
  }
  const auto field = repeat.draw(one);
  for (int times = 0; times < 2; ++times) {   // twice: the repeat is not a field
    rhi::CommandList* cl = device.begin();
    const kamata::core::Status shown = repeat.pass->show(*cl, *second);
    device.wait(device.submit(cl));
    CHECK(shown.ok());
    CHECK(readTexture(device, *second) == field);
  }
  LogoDraw glow;
  glow.feedbackAlpha = 0x80;
  image = repeat.draw(glow);   // the field before this one is `one`'s, though the repeats came between
  CHECK(is(at(image, 100, rowOf(50)), 200, 0, 0) && is(at(image, 101, rowOf(51)), 200, 0, 0));
  {
    rhi::TextureDesc half = other;
    half.fmt = rhi::Format::RGBA16F;
    half.name = "logo test repeat output (not RGBA8)";
    const auto wrong = device.createTexture(half);
    rhi::CommandList* cl = device.begin();
    const kamata::core::Status refused = repeat.pass->show(*cl, *wrong);
    device.wait(device.submit(cl));
    CHECK(!refused.ok());
  }

  // What the pass cannot take is refused.
  bool ok = true;
  LogoDraw tooMany;
  tooMany.points.resize(kMaxLogoPoints + 1);
  rig.draw(tooMany, &ok);
  CHECK(!ok);
  LogoDraw unknown;
  LogoSprite missing = over;
  missing.image = 7;   // the pass holds one image
  unknown.sprites.push_back(missing);
  rig.draw(unknown, &ok);
  CHECK(!ok);
  rig.draw(one, &ok);   // a refusal leaves the pass as it was
  CHECK(ok);
}

// A logo file of made-up parts and pictures that `LogoArt::make` accepts: the five plates of `plates()` as parts of one type 6 block, the eleven atlas pieces at their places and a sphere (chain 1).
assets::LogoFile madeUpFile() {
  assets::LogoFile file;
  const LogoModel model = plates();
  for (std::size_t p = 0; p < kLogoParts; ++p) {
    assets::geometry::CarPart part;
    for (std::uint32_t v = 0; v < 3; ++v) {
      assets::geometry::CarVertex vertex{};
      for (int c = 0; c < 3; ++c) vertex.position[c] = model.vertices[3 * p + v].position[c], vertex.normal[c] = model.vertices[3 * p + v].normal[c];
      part.mesh.vertices.push_back(vertex);
    }
    part.mesh.indices = {0, 1, 2};
    part.mesh.ranges.push_back({{0, 3, {}}, 6});
    file.parts.push_back(part);
  }
  file.images.push_back({0, 0, 0, solid(0x800000FFu, 8)});   // chain 0: the strips' patch
  file.images.push_back({1, 0, 0, solid(0x800000FFu, 8)});   // chain 1: the sphere (a solid red)
  file.images.push_back({2, 0, 0, solid(0x800000FFu, 8)});   // chain 2: the streak
  for (const LogoAtlasPiece& piece : kLogoAtlasPieces) file.images.push_back({kLogoAtlasChain, piece.x, piece.y, solid(0x800000FFu, piece.width < piece.height ? piece.width : piece.height)});
  return file;
}

void artAndRecorder(rhi::Device& device) {
  assets::LogoSceneWords words;
  words.focal = 108.0f, words.yScale = 1.0f;
  assets::LogoFile file = madeUpFile();
  // The art refuses a file whose atlas pictures are not the pieces' sizes (the solids above are square: the piece is 64 x 32 or 160 x 16), and takes one whose pictures are.
  CHECK(!LogoArt::make(file, words).ok());
  for (std::size_t i = 3; i < file.images.size(); ++i) {
    const LogoAtlasPiece& piece = kLogoAtlasPieces[i - 3];
    assets::CpuTexture& texture = file.images[i].texture;
    texture.width = piece.width, texture.height = piece.height;
    texture.indices.assign(std::size_t{piece.width} * piece.height, 1);
  }
  const auto art = LogoArt::make(file, words);
  CHECK(art.ok());
  if (!art.ok()) return;
  CHECK(art.value->images().size() == file.images.size() && art.value->images()[1].width == 8 && art.value->model().environmentImage == 1);

  // The logo recorder: a field drawn once, the last field again (on a larger output too: a resize between two ticks), the first field drawn by a repeat that comes first, and the pass's glow reading the
  // field and not the repeats between.
  LogoRecorder recorder(device, *art.value, 2);
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm, desc.w = kWidth, desc.h = kHeight, desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc, desc.name = "logo recorder output";
  const auto small = device.createTexture(desc);
  desc.w = 2 * kWidth, desc.h = 2 * kHeight, desc.name = "logo recorder larger output";
  const auto large = device.createTexture(desc);
  view::LogoFrame frame;
  frame.phase = view::LogoPhase::Settled;
  frame.dotFog = 255;
  frame.dots.push_back({100.0f, 100.0f, 200});   // the 448-row screen's y 100 is field line 50
  const auto first = recorder.repeatField(frame, *small, rhi::UseCopySrc);   // none yet: this is the first field
  CHECK(first.ok());
  device.wait(first.value);
  auto image = readTexture(device, *small);
  CHECK(is(at(image, 100, rowOf(50)), 200, 0, 0));
  frame.dots[0] = {300.0f, 100.0f, 90};   // the screen has ticked: the next field has its dot elsewhere
  const auto again = recorder.repeatField(frame, *large, rhi::UseCopySrc);   // a repeat shows the first field, on an output twice the size
  CHECK(again.ok());
  device.wait(again.value);
  image = readTexture(device, *large);
  CHECK(is(at(image, 200, 2 * rowOf(50) + 1, 2 * kWidth), 200, 0, 0, 3) && is(at(image, 600, 2 * rowOf(50) + 1, 2 * kWidth), 0, 0, 0));
  const auto second = recorder.drawField(frame, *small, rhi::UseCopySrc);
  CHECK(second.ok());
  device.wait(second.value);
  image = readTexture(device, *small);
  CHECK(is(at(image, 300, rowOf(50)), 90, 0, 0) && is(at(image, 100, rowOf(50)), 0, 0, 0));
  // An unreadable frame is refused with nothing drawn and nothing left open.
  view::LogoFrame bad;
  bad.phase = view::LogoPhase::BuildUp;
  bad.streaks.push_back({0, 0, 0, 0, 5, 9});   // group 9: the frame has alphas for six
  CHECK(!recorder.drawField(bad, *small, rhi::UseCopySrc).ok());
}

int runOn(std::size_t adapter) {
  rhi::DeviceOptions options;
  options.adapter = std::to_string(adapter);
  options.debug = true;
  std::unique_ptr<rhi::Device> device;
  try {
    device = rhi::Device::create(rhi::builtBackend(), options);
  } catch (const rhi::Error& e) {
    const bool unsupported = e.code == rhi::kUnsupportedAdapter;
    std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
    return unsupported ? 77 : 1;
  }
  std::printf("  %s\n", device->adapterName().c_str());
  const int before = g_failures;
  try {
    run(*device);
    artAndRecorder(*device);
    device->flush();
  } catch (const rhi::Error& e) {
    std::printf("    ERROR: %s%s\n", e.what(), e.deviceLost ? " (the device was lost)" : "");
    return 1;
  }
  return g_failures == before ? 0 : 1;
}

}  // namespace

int main() {
  const std::vector<std::string> adapters = rhi::Device::adapters();
  if (adapters.empty()) {
    std::printf("no hardware adapter\n");
    return 77;
  }
  int worst = 77;
  bool anyRan = false;
  for (std::size_t i = 0; i < adapters.size(); ++i) {
    std::printf("adapter %zu:\n", i);
    const int code = runOn(i);
    if (code == 1) worst = 1;
    if (code == 0) {
      anyRan = true;
      if (worst == 77) worst = 0;
    }
  }
  std::printf(anyRan && worst == 0 ? "logo_pass_gpu: ok\n" : "logo_pass_gpu: not ok or skipped\n");
  return worst;
}
