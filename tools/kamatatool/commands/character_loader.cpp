#include "commands/character_loader.h"

#include <utility>

#include "assets/executable_image.h"
#include "host/cinematic_plan.h"
#include "render/frontend/character_geometry.h"

namespace kamata::tool {
namespace {

class ReadyStream final : public ui::CinematicServices {
 public:
  bool streamReady() override { return true; }
  core::LibraryRandomStream& random() override { return stream_; }

 private:
  core::LibraryRandomStream stream_{1};
};

}  // namespace

core::Outcome<LoadedCharacter> loadCharacter(assets::GameFiles& game) {
  using Result = core::Outcome<LoadedCharacter>;
  auto plan = host::cinematicPlanOf(game);
  if (!plan.ok()) return Result::failure(plan.error);
  const auto& release = game.release();
  const auto pack = game.archive().readUnpacked(release.cinematic.characterEntry);
  if (!pack.ok()) return Result::failure(pack.error);
  auto character = assets::readCinematicCharacter(pack.value);
  if (!character.ok()) return Result::failure(character.error);
  auto exe = assets::readWholeFile(game.files(), release.bootExecutable);
  if (!exe.ok()) return Result::failure(exe.error);
  auto image = assets::ExecutableImage::parse(std::move(exe.value));
  if (!image.ok()) return Result::failure(image.error);
  auto draw = assets::readCinematicCharacterDraw(pack.value, character.value, image.value, release);
  if (!draw.ok()) return Result::failure(draw.error);
  LoadedCharacter out;
  out.materials.present = true;
  for (std::uint32_t i = 0; i < out.materials.parts.size(); ++i) {
    const assets::CharacterPartDraw& p = draw.value.parts[i];
    out.materials.parts[i] = {render::MaterialId{3 * i}, p.prelude.present ? render::MaterialId{3 * i + 1} : render::kNoMaterial, p.environment.present ? render::MaterialId{3 * i + 2} : render::kNoMaterial};
  }
  out.materials.shadow = render::MaterialId{1000};
  auto built = render::buildCharacterGeometry(character.value, draw.value);
  if (!built.ok()) return Result::failure(built.error);
  out.mesh = std::move(built.value.mesh);
  out.materials.geometry = std::make_shared<const render::SceneCharacterGeometry>(std::move(built.value.geometry));
  out.character = std::move(character.value);
  out.draw = std::move(draw.value);
  out.plan = std::move(plan.value);
  return Result::success(std::move(out));
}

std::vector<view::CinematicFrame> characterFrames(const ui::CinematicPlan& plan, std::uint32_t last, std::uint32_t stride, std::vector<std::uint32_t>& ticks) {
  std::vector<view::CinematicFrame> frames;
  ui::CinematicScreen screen(plan);
  ReadyStream stream;
  for (std::uint32_t tick = kCinematicFirstTick; tick <= last; ++tick) {
    ui::CinematicInput input;
    input.fieldOffset = ((tick - kCinematicFirstTick) & 1u) != 0 ? 0u : 8u;
    const view::CinematicFrame& f = screen.step(input, stream);
    if (f.done()) break;
    if (!f.character.present || (tick - kCinematicFirstTick) % stride != 0) continue;
    frames.push_back(f);
    ticks.push_back(tick);
  }
  return frames;
}

}  // namespace kamata::tool
