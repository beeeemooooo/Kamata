#include "host/menu_floor.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "assets/r5_pack.h"
#include "assets/sprite_sheet.h"
#include "assets/texture/chain_file_picture.h"
#include "assets/texture/cpu_texture.h"
#include "core/rotation.h"
#include "render/frontend/command_stream.h"
#include "view/menu_scene_kinds.h"
#include "view/view_facts.h"

namespace kamata::host {

namespace {

constexpr float kTileYaw = -1.57079637f;   // the pose record's angle about y (`0x266F40` sets it from the word at gp - 0x7064: minus a quarter turn, as the car's)
constexpr float kByteOne = 128.0f;         // the colour byte of one, in the scene's vertex colour (alpha 0x80 is one too)
constexpr std::uint32_t kFadedRoad = 0xC, kFadedRoadCount = 4, kFadedCurb = 0x20, kFadedCurbCount = 7;
constexpr std::uint64_t kPlatformTexture = 0x2003DA0621411A80ull;   // the platform's TEX0_2 in Fukami's capture of the list (256 wide, 4-bit, block 0x1A80, palette block 0x1ED0)
constexpr std::size_t kPlatformLoad = 4;     // `MenuRelease::screenLoads` row of the car select's second load, resource 0x2F4 (the first, 0x2E8, is row 3)
constexpr std::uint32_t kPlatformY = 0x333548;   // the word at gp - 0x7128 (gp is 0x33A670): the height of the platform's quads (`0x2669F0`)
constexpr std::int32_t kPlatformPixels = 64;
constexpr int kPlatformQuads = kMenuPlatformQuads;
constexpr std::uint32_t kPlatformColour = 0x75;   // the colour table entry the platform's vertices take

float real(std::uint32_t word) {
  float v;
  std::memcpy(&v, &word, sizeof v);
  return v;
}

bool fades(std::uint32_t id) { return (id >= kFadedRoad && id < kFadedRoad + kFadedRoadCount) || (id >= kFadedCurb && id < kFadedCurb + kFadedCurbCount); }

// A corner of the tile mesh, made once: the pose `0x258640` gives (the identity turned by the pose's angle about y, and moved by (0, 0, z): `translated` adds each lane of the translation to row 3) is the same turn for every
// tile, so what depends on the turn alone is computed here, in the order `core::transform` sums it: x and y are whole (their translation is 0.0f), z is its first three terms, and the draw's transform adds the tile's translation.
assets::RenderMenuFloorVertex cornerOf(const assets::HudMeshVertex& corner, const core::Mat4& turned, const core::Mat4& placedAtOrigin, const std::vector<std::uint32_t>& colours) {
  const core::Vec4 point = {static_cast<float>(corner.x), static_cast<float>(corner.y), static_cast<float>(corner.z), 1.0f};
  const core::Vec4 world = core::transform(placedAtOrigin, point);
  const std::uint32_t word = corner.colourIndex < colours.size() ? colours[corner.colourIndex] : 0;
  assets::RenderMenuFloorVertex out;
  out.position[0] = world.x;
  out.position[1] = world.y;
  out.position[2] = (turned.row[0].z * point.x + turned.row[1].z * point.y) + turned.row[2].z * point.z;
  out.colour[0] = static_cast<float>(word & 0xFF) / kByteOne;
  out.colour[1] = static_cast<float>((word >> 8) & 0xFF) / kByteOne;
  out.colour[2] = static_cast<float>((word >> 16) & 0xFF) / kByteOne;
  out.alphaByte = static_cast<float>(word >> 24);
  out.colour[3] = out.alphaByte / kByteOne;
  out.fades = fades(corner.colourIndex);
  return out;
}

// The platform's picture: the file's chain played into an image memory, the register's texture read from it (256 wide, 4-bit, the palette at block 0x1ED0), and its 64 by 64 corner, which is all the platform's s and t reach
// (a quarter of the width: `0x2669F0`), expanded as the renderer's textures are.
core::Outcome<assets::RenderTexture> readPlatformPicture(assets::GameFiles& game) {
  using Result = core::Outcome<assets::RenderTexture>;
  const std::uint32_t entry = game.release().menu.screenLoads[kPlatformLoad][0];
  const auto texture = assets::loadChainFilePicture(game, entry, kPlatformTexture, "the platform's file");
  if (!texture.ok()) return Result::failure(texture.error);
  const assets::CpuTexture corner = assets::cropTexture(texture.value, 0, 0, kPlatformPixels, kPlatformPixels);
  assets::RenderTexture out;
  out.width = out.height = kPlatformPixels;
  std::vector<std::uint32_t> words = assets::toColours(corner);
  for (std::uint32_t& word : words) word = assets::expandGameColour(word);
  out.levels.push_back(std::move(words));
  return Result::success(std::move(out));
}

// The platform of `0x2669F0` as a mesh of its own: an 8 by 8 grid of quads around (0, y, 0) in grid units (the draw's transform scales them by the quad's side and moves them to the platform's place), each a strip of four corners
// (column by row: (c, r), (c, r + 1), (c + 1, r), (c + 1, r + 1)); s and t run 8 texels of the 64 a quad, the vertex colour is the colour table's entry 0x75. (The game drops a quad whose corner leaves its 4096-pixel guard band:
// not done.) `x`: the garage's platforms stand along x (K8 G1); the car select's at 0.
assets::RenderMenuFloorMesh platformGridOf(const MenuFloorArt& art) {
  const std::uint32_t word = kPlatformColour < art.colours.size() ? art.colours[kPlatformColour] : 0;
  const float colour[4] = {static_cast<float>(word & 0xFF) / kByteOne, static_cast<float>((word >> 8) & 0xFF) / kByteOne, static_cast<float>((word >> 16) & 0xFF) / kByteOne, static_cast<float>(word >> 24) / kByteOne};
  assets::RenderMenuFloorMesh grid;
  for (int row = 0; row < kPlatformQuads; ++row) {
    for (int column = 0; column < kPlatformQuads; ++column) {
      const auto first = static_cast<std::uint32_t>(grid.vertices.size());
      for (int corner = 0; corner < 4; ++corner) {
        const int c = column + corner / 2, r = row + corner % 2;
        assets::RenderMenuFloorVertex v;
        v.position[0] = static_cast<float>(c - kPlatformQuads / 2);
        v.position[1] = art.platformY;
        v.position[2] = static_cast<float>(r - kPlatformQuads / 2);
        for (int k = 0; k < 4; ++k) v.colour[k] = colour[k];
        v.uv[0] = static_cast<float>(c) / static_cast<float>(kPlatformQuads);
        v.uv[1] = static_cast<float>(r) / static_cast<float>(kPlatformQuads);
        grid.vertices.push_back(v);
      }
      for (const std::uint32_t corner : {0u, 1u, 2u, 1u, 2u, 3u}) grid.indices.push_back(first + corner);
    }
  }
  return grid;
}

}  // namespace

core::Outcome<MenuFloorArt> readMenuFloorArt(assets::GameFiles& game, const assets::ExecutableImage& image, std::vector<std::uint32_t> colours) {
  using Result = core::Outcome<MenuFloorArt>;
  assets::ImageReader reader(image);
  const std::uint32_t entry = game.release().menu.blockEntries[0];
  const auto bytes = game.archive().readUnpacked(entry);
  if (!bytes.ok()) return Result::failure("the menus' block pack " + std::to_string(entry) + ": " + bytes.error);
  MenuFloorArt art;
  art.colours = std::move(colours);
  art.platformY = reader.f32(kPlatformY);
  if (!reader.status().ok()) return Result::failure("the platform's height: " + reader.status().error);
  auto platform = readPlatformPicture(game);
  if (platform.ok()) {
    art.platform = std::move(platform.value);
  } else {
    std::fprintf(stderr, "menus: the platform's glow is not drawn: %s\n", platform.error.c_str());   // decoration: the cars and the floor go on without it
  }
  for (std::uint32_t i = 0; i < art.tile.size(); ++i) {
    const auto section = assets::r5PackSection(bytes.value, i);
    if (!section.ok()) return Result::failure("the floor tile mesh " + std::to_string(i) + ": " + section.error);
    auto mesh = assets::readHudMesh(section.value);
    if (!mesh.ok()) return Result::failure("the floor tile mesh " + std::to_string(i) + ": " + mesh.error);
    art.tile[i] = std::move(mesh.value);
  }
  prepareMenuFloorMeshes(art);
  return Result::success(std::move(art));
}

void menuFloorFrame(const MenuFloorArt& art, const view::LightFacts& reflectionLight, const view::MenuCallFrame& frame, render::MenuFloorFrame& out) {
  out.platforms.clear();
  out.tiles.clear();
  out.mirrored.clear();
  // The engine page draws its car a second time through the same mirror (`0x268BD8`: the matrix with y' = -y - 1, lit by `0x266730`'s set): the car is the page's place, word 0 of its platform request. (The model check is `menuEnginePageSlot`'s, where the shapes are known: a slot it refuses stays invisible in the view facts and `addMirroredCarDraws` skips an invisible car, so no mirror is drawn for it.)
  const view::MenuSceneRequest* page = nullptr;
  const view::MenuSceneRequest* pagePlatform = nullptr;
  for (const view::MenuSceneRequest& request : frame.scenes) {
    if (request.kind == view::kindOf(view::MenuSceneKind::CarEngineCar)) page = &request;
    if (request.kind == view::kindOf(view::MenuSceneKind::CarPlatform) && pagePlatform == nullptr) pagePlatform = &request;
  }
  if (page != nullptr && pagePlatform != nullptr && pagePlatform->words[view::car_platform_word::kPlace] < view::kMaxCars) {
    out.mirrored.push_back({static_cast<std::uint8_t>(pagePlatform->words[view::car_platform_word::kPlace]), reflectionLight});
  }
  std::uint64_t platforms = 0, tiles = 0;   // drawn so far: the load's bound of the room counts no more than the screen's tiles and the race's cars
  for (const view::MenuSceneRequest& request : frame.scenes) {
    if (request.kind == view::kindOf(view::MenuSceneKind::CarListCar) && request.words[view::car_list_word::kReflection] != 0 && request.words[view::car_list_word::kPlace] < view::kMaxCars) {
      out.mirrored.push_back({static_cast<std::uint8_t>(request.words[view::car_list_word::kPlace]), reflectionLight});
      continue;
    }
    if (request.kind == view::kindOf(view::MenuSceneKind::CarPlatform)) {
      if (!art.platform.levels.empty() && platforms < kMenuFloorMaxPlatforms) {   // (the room is bounded at load by these counts)
        out.platforms.push_back({0.0f, real(request.words[view::car_platform_word::kZ]), real(request.words[view::car_platform_word::kSize])});
        ++platforms;
      }
      continue;
    }
    // The garage's car view (K8 G1): a car's reflection is its mirrored draw, its platform stands at its own x.
    if (request.kind == view::kindOf(view::MenuSceneKind::GarageCar) && request.words[view::garage_car_word::kReflection] != 0 && request.words[view::garage_car_word::kSlot] < view::kMaxCars) {
      out.mirrored.push_back({static_cast<std::uint8_t>(request.words[view::garage_car_word::kSlot]), reflectionLight});
      continue;
    }
    if (request.kind == view::kindOf(view::MenuSceneKind::GaragePlatform)) {
      namespace stand = view::garage_platform_word;
      if (!art.platform.levels.empty() && platforms < kMenuFloorMaxPlatforms) {
        out.platforms.push_back({real(request.words[stand::kX]), real(request.words[stand::kZ]), real(request.words[stand::kSize])});
        ++platforms;
      }
      continue;
    }
    if (request.kind != view::kindOf(view::MenuSceneKind::CarFloorTile) || tiles++ >= kMenuFloorTilesPerTick) continue;
    // (The corner's w is 1, so the translation's term of the pose's sum is the translation itself: the pose's row 3 z and the tile's place.)
    out.tiles.push_back({art.tileOriginZ + real(request.words[view::car_floor_word::kZ]), static_cast<std::int32_t>(request.words[view::car_floor_word::kStep])});
  }
}

void prepareMenuFloorMeshes(MenuFloorArt& art) {
  // `0x258640`: the identity turned by the pose's angles (`0x2CA7C0`, only the angle about y is set) and moved by the pose's place (0, 0, z) (`0x2CA498`): the turn here, the place per tile (the frame's transform).
  const core::Mat4 turned = core::turnedAboutY(kTileYaw);
  const core::Mat4 placedAtOrigin = core::translated(turned, {0.0f, 0.0f, 0.0f, 1.0f});
  art.tileOriginZ = turned.row[3].z;
  art.tileMesh = {};
  for (const assets::HudMesh& mesh : art.tile) {
    for (const assets::HudMeshStrip& strip : mesh) {
      const std::vector<assets::HudMeshVertex>& v = strip.vertices;
      for (std::size_t k = 0; k + 2 < v.size(); ++k) {
        for (std::size_t corner = 0; corner < 3; ++corner) {
          art.tileMesh.indices.push_back(static_cast<std::uint32_t>(art.tileMesh.vertices.size()));
          art.tileMesh.vertices.push_back(cornerOf(v[k + corner], turned, placedAtOrigin, art.colours));
        }
      }
    }
  }
  art.platformGrid = platformGridOf(art);
}

}  // namespace kamata::host
