#include "host/cinematic_cars.h"

#include <string>
#include <utility>

#include "host/light_facts.h"

namespace kamata::host {

namespace {

constexpr std::uint8_t kLampOne = 0x80;       // the alpha lane of a lamp's colour: one
constexpr std::size_t kFirstLampType = 10, kGlowType = 15;   // the table's blocks are the types 10 to 16 (`sim::lampTable`); 15 is the glow's
// The rig's bones in the draw record's order (`0x23E870`: record word `n * 16` is bone `n`; `0x201540`'s frames: slot 0 the car, 2 to 5 the spinning wheels, 6 to 9 the fixed pieces; slot 1 (bone 9) is the race's ground
// matrix, which the parts of a race's car do not use). The wheels' bones are the draw record's slots 2 to 5 and 6 to 9 in the order of `0x23E870`'s copy (bones 2, 1, 4, 3 and 6, 5, 8, 7).
constexpr std::array<std::size_t, 4> kSpinningBone{2, 1, 4, 3};
constexpr std::array<std::size_t, 4> kFixedBone{6, 5, 8, 7};

float dot3(const core::Vec4& a, const core::Vec4& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

}  // namespace

std::array<assets::RaceCarRequest, 2> CinematicCars::requests() {
  // The colours are the words `0x23DF50` case 1 hands `0x22BE78` (four colours of three bytes; the fourth word of each is the alpha 0x80).
  assets::RaceCarRequest first, second;
  first.model = 8;
  first.colour = -1;
  first.ownColours = {{{0xA3, 0x30, 0x30}, {0x87, 0x87, 0x87}, {200, 200, 200}, {0x14, 0x14, 0x14}}};
  first.number = 8;
  second.model = 4;
  second.colour = -1;
  second.ownColours = {{{0x3F, 0x50, 0x9D}, {200, 200, 200}, {200, 200, 200}, {200, 200, 200}}};
  second.number = 15;
  return {first, second};
}

core::Outcome<std::unique_ptr<CinematicCars>> CinematicCars::make(assets::GameFiles& game, const assets::ExecutableImage& image, assets::CourseNodeTable nodes) {
  using Result = core::Outcome<std::unique_ptr<CinematicCars>>;
  auto light = CinematicCarLight::make(game, image, std::move(nodes));
  if (!light.ok()) return Result::failure(light.error);
  return Result::success(std::unique_ptr<CinematicCars>(new CinematicCars(std::move(light.value))));
}

void CinematicCars::apply(const view::CinematicFrame& frame, view::ViewFacts& facts) const {
  static constexpr std::array<std::uint8_t, 2> kModels{8, 4};
  facts.carCount = 2;
  for (std::size_t car = 0; car < 2; ++car) {
    view::CarFacts& out = facts.cars[car];
    out = {};
    out.model = kModels[car];
    const view::CinematicCarRig& rig = frame.carRigs[car];
    if (!rig.drawn) continue;
    out.visible = true;
    out.rig.present = true;
    out.rig.frames[0] = rig.bones[0];
    for (std::size_t wheel = 0; wheel < 4; ++wheel) {
      out.rig.frames[1 + wheel] = rig.bones[kSpinningBone[wheel]];
      out.rig.frames[5 + wheel] = rig.bones[kFixedBone[wheel]];
    }
    out.pose = rig.bones[0];
    // The wheels' places in the car's frame (the shadow's drop to the road reads their height): the fixed frame's origin less the car's, on the car's axes.
    const core::Vec4 at = out.pose.row[3];
    for (std::size_t wheel = 0; wheel < 4; ++wheel) {
      const core::Vec4 from = rig.bones[kFixedBone[wheel]].row[3];
      const core::Vec4 d{from.x - at.x, from.y - at.y, from.z - at.z, 0.0f};
      out.wheels[wheel].anchor = {dot3(d, out.pose.row[0]), dot3(d, out.pose.row[1]), dot3(d, out.pose.row[2]), 1.0f};
    }
    const CarLightMatrices lit = light_->at(at.x, at.z);
    out.light = lightFactsOf(lit.directions, lit.colours);
    // The lamp table is what the oracle's RAM holds at the cinematic's first draw (`0x228CF0` is not called, so the boot values stay: cinematic.md 3.8, D896): the types 10 to 14 and 16 are (0, 0, 0, 0x80) and type 15,
    // the glow's, white with alpha 0.
    for (view::TableColour& colour : out.tableColours) colour = {0, 0, 0, kLampOne};
    out.tableColours[kGlowType - kFirstLampType] = {0xFF, 0xFF, 0xFF, 0};
    out.reflection.mode = view::ReflectionMode::Sky;   // the map is the sky picture (cinematic.md 3.8: measured against the oracle's car frames)
    out.cut = frame.shot;
  }
}

}  // namespace kamata::host
