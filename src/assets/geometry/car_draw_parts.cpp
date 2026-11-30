#include "assets/geometry/car_draw_parts.h"

#include <algorithm>

#include "assets/car_extra_hinges.h"

namespace kamata::assets {
namespace {

using geometry::CarLodRow;

constexpr unsigned kLevelsWithWheels = 4;        // levels below this draw the spinning wheels and the extra pieces of a model class
constexpr unsigned kLevelsWithHubFaces = 3;      // levels below this can draw a hub face and the fixed pieces
constexpr unsigned kHubFaceFirst = 0x10, kHubFaceSecond = 0x11;  // the wheel set's hub face parts
constexpr unsigned kPartFourteen = 14;       // the body set's piece drawn at levels 0 and 1
constexpr unsigned kLevelsWithPartFourteen = 2;
constexpr unsigned kPiecesPerRow = 4;
constexpr unsigned kModelsClass4a = 4, kModelsClass4b = 5, kModelClass8 = 8, kModelClass16 = 16, kModelClass17 = 17;
constexpr unsigned kFirstClass16 = 16;      // the environment piece is for the models below this
constexpr unsigned kUnderbodyState = 2;     // the underbody draws after the second row's texels and section

// How many leading chains of `list` are before the hub faces' (all of them when it has none) and how many are before the end of the hub faces'.
struct ListShape {
  unsigned beforeHubFaces = 0;
  unsigned afterHubFaces = 0;
  unsigned hubFaceChains = 0;  // how many chains of the part set the list plays (the wheels' group is drawn after each)
};

ListShape shapeOf(const std::vector<CarChainRef>& list) {
  ListShape shape;
  const auto first = std::find_if(list.begin(), list.end(), [](const CarChainRef& ref) { return ref.source == CarChainSource::PartSet; });
  const auto last = std::find_if(list.rbegin(), list.rend(), [](const CarChainRef& ref) { return ref.source == CarChainSource::PartSet; });
  shape.beforeHubFaces = static_cast<unsigned>(first - list.begin());
  shape.afterHubFaces = first == list.end() ? shape.beforeHubFaces : static_cast<unsigned>(list.rend() - last);
  shape.hubFaceChains = shape.afterHubFaces - shape.beforeHubFaces;
  if (first == list.end()) {
    // No hub face: the list is the rows' chains alone (the underbody's chain is not played at such a level).
    shape.beforeHubFaces = shape.afterHubFaces = static_cast<unsigned>(list.size());
  }
  return shape;
}

}  // namespace

std::vector<CarDrawnPart> turntableSweepParts(unsigned model) {
  constexpr unsigned kFirstFixedPiece = 6, kExtraE = 0xE, kExtraF = 0xF, kExtra10 = 0x10;
  std::vector<CarDrawnPart> parts;
  const auto add = [&](CarPartSet set, unsigned part, CarPartRole role, unsigned frameIndex) { parts.push_back({set, part, role, frameIndex, 0, CarDrawPass::Ordinary, false}); };
  for (unsigned i = 0; i < kPiecesPerRow; ++i) add(CarPartSet::Wheels, i, CarPartRole::SpinningWheel, i);
  for (unsigned i = 0; i < kPiecesPerRow; ++i) add(CarPartSet::Body, kFirstFixedPiece + i, CarPartRole::FixedPiece, i);
  add(CarPartSet::Body, kTurntableSweepShell, CarPartRole::Shell, 0);
  // The switch on the model (the record's type byte less 4): the extras at their hinges. Model 17 falls through it and then draws 0xF with the matrix 0xE left (docs/behaviour/car-draw-passes.md 10.5).
  if (model == kModelsClass4a || model == kModelsClass4b) {
    add(CarPartSet::Body, kExtraF, CarPartRole::ExtraPiece, 0);
    add(CarPartSet::Body, kExtra10, CarPartRole::ExtraPiece, 1);
  } else if (model == kModelClass8) {
    add(CarPartSet::Body, kExtraF, CarPartRole::ExtraPiece, 0);
  } else if (model == kModelClass16) {
    add(CarPartSet::Body, kExtraE, CarPartRole::ExtraPiece, 0);
  } else if (model == kModelClass17) {
    add(CarPartSet::Body, kExtraE, CarPartRole::ExtraPiece, 0);
    add(CarPartSet::Body, kExtraF, CarPartRole::ExtraPiece, 1);
  }
  add(CarPartSet::Body, kTurntableSweepUnderbody, CarPartRole::Underbody, 0);
  return parts;
}

std::vector<CarDrawnPart> carDrawnParts(const geometry::CarLodTables& tables, unsigned model, unsigned level) {
  const auto id = [&](CarLodRow row) { return static_cast<unsigned>(tables.id(row, level)); };
  const std::vector<CarChainRef> chains = carLodChains(tables, level);
  const ListShape shape = shapeOf(chains);
  const unsigned rows = shape.beforeHubFaces;
  std::vector<CarDrawnPart> parts;
  const auto add = [&](CarPartSet set, unsigned part, CarPartRole role, unsigned frameIndex, unsigned chainsPlayed, CarDrawPass pass = CarDrawPass::Ordinary, bool glassProper = false) {
    parts.push_back({set, part, role, frameIndex, chainsPlayed, pass, glassProper});
  };
  // The underbody (the glass) is the first thing of the first list, drawn with the second row's texels and section alone (state 2): its paint outside the windows writes colour and depth
  // before the shell (the later call is the glass proper, below).
  if (level < kCarLevelsWithSecondRow) add(CarPartSet::Body, id(CarLodRow::Underbody), CarPartRole::Underbody, 0, kUnderbodyState);
  // The wheels' group (a tyre part or a hub face per wheel) is drawn after each of the hub-face chains (docs/formats/CAR_PAINT.md 5): twice at the levels that play two (1 and 2),
  // the earlier call with the rim's picture alone and the later with the second chain's added, so each part is listed at both states, the earlier first.
  const bool drawnTwice = shape.hubFaceChains > 1;
  const unsigned firstWheelState = drawnTwice ? shape.afterHubFaces - 1 : shape.afterHubFaces;
  // When the group is drawn twice the earlier listing is the colour pass and the later the alpha-only pass (`CarDrawPass`).
  for (unsigned state = firstWheelState; state <= shape.afterHubFaces; ++state) {
    CarDrawPass pass = CarDrawPass::Ordinary;
    if (drawnTwice) pass = state == firstWheelState ? CarDrawPass::Colour : CarDrawPass::AlphaOnly;
    if (level < kLevelsWithWheels) {
      for (unsigned i = 0; i < kPiecesPerRow; ++i) add(CarPartSet::Wheels, id(CarLodRow::SpinningWheels) + i, CarPartRole::SpinningWheel, i, state, pass);
    }
    if (level < kLevelsWithHubFaces) {
      for (unsigned i = 0; i < kPiecesPerRow; ++i) add(CarPartSet::Wheels, i < 2 ? kHubFaceFirst : kHubFaceSecond, CarPartRole::HubFace, i, state, pass);
    }
  }
  if (level < kLevelsWithHubFaces) {
    for (unsigned i = 0; i < kPiecesPerRow; ++i) add(CarPartSet::Body, id(CarLodRow::FixedWheels) + i, CarPartRole::FixedPiece, i, rows);
  }
  if (level < kLevelsWithPartFourteen && model < kFirstClass16) add(CarPartSet::Body, kPartFourteen, CarPartRole::EnvironmentPiece, 0, rows);
  // The shell and the extras are one group of the game's draw (the buffer of their parts is called twice, once before the list's last texel chain and once after it:
  // each call draws all of the group), so each is listed twice, the earlier state first.
  const unsigned earlier = rows > 0 ? rows - 1 : 0;
  for (const unsigned state : {earlier, rows}) {
    add(CarPartSet::Body, id(CarLodRow::Body), CarPartRole::Shell, 0, state);
    if (level < kLevelsWithWheels) {
      const auto extras = [&](CarLodRow row, unsigned count) {
        for (unsigned i = 0; i < count; ++i) add(CarPartSet::Body, id(row) + i, CarPartRole::ExtraPiece, i, state);
      };
      const unsigned hinged = carExtraHingeCount(static_cast<std::int32_t>(model));   // the pieces the draw places at a hinge: two for the models 4 and 5, one for 8, 16 and 17
      if (model == kModelsClass4a || model == kModelsClass4b) extras(CarLodRow::ExtraClass4, hinged);
      if (model == kModelClass8) extras(CarLodRow::ExtraClass8, hinged);
      if (model == kModelClass16) extras(CarLodRow::ExtraClass16, hinged);
      if (model == kModelClass17) extras(CarLodRow::ExtraClass17, hinged);
    }
  }
  if (level < kCarLevelsWithSecondRow) {
    // The glass is the underbody's, drawn again on the game's second list, after the shadow, once the underbody's own chain has played too (every chain): in that state its window
    // texels are dark and about 75 % opaque, which hides the interior; in the first call's state (2) they are transparent (docs/behaviour/car-draw-passes.md 9).
    const unsigned allChains = static_cast<unsigned>(chains.size());
    if (model == kModelClass17) add(CarPartSet::Body, id(CarLodRow::ExtraClass17) + 1, CarPartRole::ExtraPiece, 1, allChains, CarDrawPass::Ordinary, true);  // drawn with the underbody [inferred: the same call]; it has no hinge of its own
    add(CarPartSet::Body, id(CarLodRow::Underbody), CarPartRole::Underbody, 0, allChains, CarDrawPass::Ordinary, true);
  }
  return parts;
}

}  // namespace kamata::assets
