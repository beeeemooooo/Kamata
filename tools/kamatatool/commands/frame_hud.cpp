#include "commands/frame_hud.h"

#include <filesystem>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/hud/hud_art_build.h"
#include "render/execute/readback.h"
#include "render/hud/hud_layer.h"
#include "render/hud/hud_layout.h"
#include "render/hud_pass/hud_pass.h"
#include "render/post/compose_pass.h"
#include "render/post/hud_target.h"
#include "view/view_facts.h"

namespace kamata::tool {
namespace {

constexpr std::int32_t kOwnersRaceCars = 14;   // the owner's race has fourteen cars (record B +4, hud.md 2)

// The HUD of Fukami's frame t-4806 as read from the picture (hud.md 9): place 9 of 14, 140 mph, the gear word 4 (the digit shown is the word plus one: "AT 5"), the lap record 0'59"765, the first lap 0'02"773, the tachometer unlit; the
// shown speed word is the one whose digits read 140 (`word * 0x3E / 10000 ...`, hud.md 8) and the revs are read off the needle (about 6,250: assumed, matched by eye to the pointer of the frame, not a record's value).
view::HudFacts ownersRace() {
  view::HudFacts hud;
  hud.kind = 0;
  hud.lapRowCount = 3;
  hud.raceMode = core::RaceMode::GrandPrix;
  hud.manual = 0;
  hud.gear = 4;
  hud.place = 9;
  hud.lap = 1;
  hud.lapThreshold = 3;
  hud.shownSpeed = 226;
  hud.revs = 6250;
  hud.lit = false;
  hud.bestLap = 59765;
  hud.total = 2773;
  hud.lapRows = {2773, 0, 0, 0, 0};
  return hud;
}

}  // namespace

core::Outcome<ComposedFrame> composeOwnersRaceHud(const std::string& disc, std::uint32_t course, bool lit, const HudOverrides& overrides, rhi::Device& device, const render::SceneTargets& targets) {
  using Result = core::Outcome<ComposedFrame>;
  auto game = assets::GameFiles::open(std::filesystem::path(disc));
  if (!game.ok()) return Result::failure(game.error);
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) return Result::failure(bytes.error);
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) return Result::failure(image.error);
  view::HudFacts facts = ownersRace();
  facts.lit = lit;   // --hud-lit: the tunnel's lit tachometer (the other facts are the owner's frame's)
  if (overrides.kind >= 0) facts.kind = overrides.kind;
  if (overrides.revs >= 0) facts.revs = overrides.revs;
  if (overrides.gear >= 0) facts.gear = overrides.gear;
  if (overrides.shownSpeed >= 0) facts.shownSpeed = overrides.shownSpeed;
  if (overrides.manual >= 0) facts.manual = overrides.manual;
  auto art = assets::buildHudArt(*game.value, image.value, facts.kind, course, 0);   // the owner's frame: the rank table's entry 0 (class 0, round 0)
  if (!art.ok()) return Result::failure(art.error);
  const auto layer = render::hud::buildHudLayer(facts, kOwnersRaceCars, art.value, static_cast<float>(targets.width) / static_cast<float>(targets.height));
  if (!layer.ok()) return Result::failure(layer.error);

  const std::uint32_t width = targets.width, height = targets.height;
  render::HudPass pass(device, art.value.sheets, 1);
  const auto hud = render::makeHudTarget(device, width, height);
  rhi::TextureDesc outputDesc;   // what a swap chain buffer is: RGBA8, a render target
  outputDesc.fmt = rhi::Format::RGBA8Unorm;
  outputDesc.w = width;
  outputDesc.h = height;
  outputDesc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  outputDesc.name = "frame-draw output";
  const auto output = device.createTexture(outputDesc);
  render::ComposePass compose(device, {targets.colour, targets.colour}, hud);   // no resolve: the scene colour is the picture, so both slots name it
  rhi::CommandList* cl = device.begin();
  core::Status recorded = pass.record(*cl, *hud, layer.value, 0);
  if (recorded.ok()) recorded = compose.record(*cl, *targets.colour, *output);
  device.submit(cl);   // a list begun is always submitted, so the device gets it back
  if (!recorded.ok()) return Result::failure(recorded.error);
  device.flush();
  ComposedFrame frame;
  frame.hud = render::readTexture(device, *hud);
  frame.picture = render::readTexture(device, *output);
  return Result::success(std::move(frame));
}

}  // namespace kamata::tool
