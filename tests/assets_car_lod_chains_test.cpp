// The chains a car's draw plays at each level of detail (src/assets/texture/car_lod_rule.h, car_lod_chains.h) and the bundles they come from, over made-up data: the order of the
// chains for every level, the state a part's draw sees, and the walk of a bundle's chain. The match against the game's own contexts is the texture oracle test
// ("levels of detail:").
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <utility>
#include <vector>

#include "assets/geometry/car_draw_parts.h"
#include "assets/geometry/car_lod_tables.h"
#include "assets/texture/car_chain_bundle.h"
#include "assets/texture/car_lod_chains.h"
#include "assets/texture/car_lod_rule.h"
#include "check.h"
#include "load_test_support.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Source = CarChainSource;

// Rows of the shape of the game's tables for the levels 0 to 4 (distinct values in every row, so a swapped row shows).
geometry::CarLodTables makeTables() {
  geometry::CarLodTables tables;
  const std::array<std::array<std::uint8_t, 8>, geometry::kCarLodRows> rows = {{
      {0, 0, 2, 4, 5, 0, 0, 0},      // the shell
      {0, 0, 1, 2, 3, 0, 0, 0},      // chain row A
      {1, 1, 3, 0, 0, 0, 0, 0},      // the underbody
      {0, 0, 1, 0, 0, 0, 0, 0},      // chain row B
      {0, 4, 8, 12, 0, 0, 0, 0},     // the spinning wheels
      {6, 6, 10, 0, 0, 0, 0, 0},     // the pieces of the fourth row
      {15, 15, 17, 19, 0, 0, 0, 0},  // extras of the models 4 and 5
      {15, 15, 16, 17, 0, 0, 0, 0},  // model 8
      {14, 14, 15, 16, 0, 0, 0, 0},  // model 16
      {14, 14, 16, 18, 0, 0, 0, 0},  // model 17
  }};
  tables.rows = rows;
  return tables;
}

std::vector<CarChainRef> refs(std::initializer_list<CarChainRef> list) { return std::vector<CarChainRef>(list); }

void testOrder() {
  const geometry::CarLodTables tables = makeTables();
  // Level 0: the second row's texels and palette section, the first row's texels, section and second texel chain, the hub face, the underbody's own chain.
  CHECK(carLodChains(tables, 0) ==
        refs({{Source::Variant, 8}, {Source::Painted, 4}, {Source::Variant, 0}, {Source::Painted, 0}, {Source::Variant, 4}, {Source::PartSet, 0}, {Source::Variant, 10}}));
  // Levels 1 and 2 play two hub-face chains; level 2's rows are 1.
  CHECK(carLodChains(tables, 1) == refs({{Source::Variant, 8}, {Source::Painted, 4}, {Source::Variant, 0}, {Source::Painted, 0}, {Source::Variant, 4}, {Source::PartSet, 1},
                                          {Source::PartSet, 4}, {Source::Variant, 10}}));
  CHECK(carLodChains(tables, 2) == refs({{Source::Variant, 9}, {Source::Painted, 5}, {Source::Variant, 1}, {Source::Painted, 1}, {Source::Variant, 5}, {Source::PartSet, 2},
                                          {Source::PartSet, 4}, {Source::Variant, 11}}));
  // Level 3 has no second row and no underbody chain; level 4 has no hub face either.
  CHECK(carLodChains(tables, 3) == refs({{Source::Variant, 2}, {Source::Painted, 2}, {Source::Variant, 6}, {Source::PartSet, 3}}));
  CHECK(carLodChains(tables, 4) == refs({{Source::Variant, 3}, {Source::Painted, 3}, {Source::Variant, 7}}));
}

void testStates() {
  const geometry::CarLodTables tables = makeTables();
  // The state of a part's last draw, or nothing when the level does not draw it.
  const auto state = [&](unsigned model, unsigned level, CarPartSet set, unsigned part) {
    std::optional<unsigned> last;
    for (const CarDrawnPart& drawn : carDrawnParts(tables, model, level)) {
      if (drawn.set == set && drawn.part == part) last = drawn.chainsPlayed;
    }
    return last;
  };
  // Level 0: the shell, the fourth row's pieces and the part 14 after the five chains of the two rows; the wheels after the hub face; the underbody (the glass, its last listing) after every chain.
  CHECK(state(0, 0, CarPartSet::Body, 0) == 5u && state(0, 0, CarPartSet::Body, 6) == 5u && state(0, 0, CarPartSet::Body, 9) == 5u && state(0, 0, CarPartSet::Body, 14) == 5u);
  CHECK(state(0, 0, CarPartSet::Wheels, 0) == 6u && state(0, 0, CarPartSet::Wheels, 3) == 6u && state(0, 0, CarPartSet::Wheels, 0x10) == 6u);
  CHECK(state(0, 0, CarPartSet::Body, 1) == 7u);  // every chain of level 0's list: the glass's second call
  CHECK(!state(0, 0, CarPartSet::Wheels, 4) && !state(0, 0, CarPartSet::Body, 2) && !state(0, 0, CarPartSet::Body, 10));
  // Levels 1 and 2 have two hub-face chains: the wheels draw after both.
  CHECK(state(0, 1, CarPartSet::Wheels, 4) == 7u && state(0, 2, CarPartSet::Wheels, 8) == 7u && state(0, 2, CarPartSet::Body, 3) == 8u);
  CHECK(state(0, 1, CarPartSet::Body, 14) == 5u && !state(0, 2, CarPartSet::Body, 14));
  // Level 3 draws the shell after its three chains and the wheels after the hub face; no underbody, no fourth row.
  CHECK(state(0, 3, CarPartSet::Body, 4) == 3u && state(0, 3, CarPartSet::Wheels, 12) == 4u && !state(0, 3, CarPartSet::Body, 3));
  // Level 4: the shell alone, after three chains; no wheels.
  CHECK(state(0, 4, CarPartSet::Body, 5) == 3u && !state(0, 4, CarPartSet::Wheels, 0));
  // The extra pieces of a model class draw with the shell.
  CHECK(state(4, 0, CarPartSet::Body, 15) == 5u && state(4, 0, CarPartSet::Body, 16) == 5u && !state(0, 0, CarPartSet::Body, 15));
  CHECK(state(8, 3, CarPartSet::Body, 17) == 3u && state(16, 2, CarPartSet::Body, 15) == 5u && state(17, 3, CarPartSet::Body, 18) == 3u && state(17, 0, CarPartSet::Body, 15) == 7u);
}

// The parts the game's draw can send, in its order, by model and level (docs/formats/CAR_PAINT.md 5).
void testDrawnParts() {
  const geometry::CarLodTables tables = makeTables();
  // An extra piece is listed with its number among the model's (its hinge's, docs/behaviour/car-draw-passes.md 10): 0 and 1 for the two lamps of model 4 (each listed twice, with the shell's group), 0 for model 8's
  // one piece, and model 17's second piece, which has no hinge, as number 1 after its steering piece's two listings.
  const auto pieceNumbers = [&](unsigned model) {
    std::vector<unsigned> out;
    for (const CarDrawnPart& drawn : carDrawnParts(tables, model, 0)) {
      if (drawn.role == CarPartRole::ExtraPiece) out.push_back(drawn.frameIndex);
    }
    return out;
  };
  CHECK(pieceNumbers(4) == (std::vector<unsigned>{0, 1, 0, 1}) && pieceNumbers(8) == (std::vector<unsigned>{0, 0}) && pieceNumbers(17) == (std::vector<unsigned>{0, 0, 1}) && pieceNumbers(0).empty());
  const auto roles = [&](unsigned model, unsigned level) {
    std::vector<CarPartRole> out;
    for (const CarDrawnPart& drawn : carDrawnParts(tables, model, level)) out.push_back(drawn.role);
    return out;
  };
  using Role = CarPartRole;
  const std::vector<Role> near = {Role::Underbody, Role::SpinningWheel, Role::SpinningWheel, Role::SpinningWheel, Role::SpinningWheel, Role::HubFace,  Role::HubFace,
                                  Role::HubFace,       Role::HubFace,       Role::FixedPiece,    Role::FixedPiece,    Role::FixedPiece, Role::FixedPiece,
                                  Role::EnvironmentPiece, Role::Shell,      Role::Shell,         Role::Underbody};
  CHECK(roles(0, 0) == near);
  // The environment piece is for levels 0 and 1; the fixed pieces and hub faces below level 3; the wheels below level 4; the underbody below level 3.
  // The levels that play two hub-face chains (1 and 2) draw the wheels' group twice, after each: 8 more parts.
  CHECK(roles(0, 1).size() == 25 && roles(0, 2).size() == 24);
  CHECK(roles(0, 1)[0] == Role::Underbody && roles(0, 1)[1] == Role::SpinningWheel && roles(0, 1)[5] == Role::HubFace && roles(0, 1)[9] == Role::SpinningWheel && roles(0, 1)[17] == Role::FixedPiece);
  CHECK(carDrawnParts(makeTables(), 0, 1)[0].chainsPlayed == 2 && carDrawnParts(makeTables(), 0, 1)[1].chainsPlayed == 6 && carDrawnParts(makeTables(), 0, 1)[9].chainsPlayed == 7);
  // The pass kind: levels 1 and 2 draw the wheels' group as a colour pass then an alpha-only pass; every other listing of every level is ordinary.
  for (const unsigned level : {1u, 2u}) {
    for (const CarDrawnPart& part : carDrawnParts(tables, 0, level)) {
      const bool wheelGroup = part.role == Role::SpinningWheel || part.role == Role::HubFace;
      const CarDrawPass expected = !wheelGroup ? CarDrawPass::Ordinary : part.chainsPlayed == carDrawnParts(tables, 0, level)[1].chainsPlayed ? CarDrawPass::Colour : CarDrawPass::AlphaOnly;
      CHECK(part.pass == expected);
    }
  }
  for (const unsigned level : {0u, 3u, 4u}) {
    for (const CarDrawnPart& part : carDrawnParts(tables, 0, level)) CHECK(part.pass == CarDrawPass::Ordinary);
  }
  for (const unsigned level : {1u, 2u}) {
    std::size_t colour = 0, alphaOnly = 0;
    for (const CarDrawnPart& part : carDrawnParts(tables, 0, level)) {
      colour += part.pass == CarDrawPass::Colour;
      alphaOnly += part.pass == CarDrawPass::AlphaOnly;
    }
    CHECK(colour == 8u && alphaOnly == 8u);
  }
  // The glass proper is drawn with every chain played, at every level that draws the underbody.
  for (const unsigned level : {0u, 1u, 2u}) CHECK(carDrawnParts(tables, 0, level).back().role == CarPartRole::Underbody && carDrawnParts(tables, 0, level).back().chainsPlayed == carLodChains(tables, level).size());
  CHECK(carDrawnParts(tables, 0, 1)[1].pass == CarDrawPass::Colour && carDrawnParts(tables, 0, 1)[9].pass == CarDrawPass::AlphaOnly);
  CHECK(
        roles(0, 3) == (std::vector<Role>{Role::SpinningWheel, Role::SpinningWheel, Role::SpinningWheel, Role::SpinningWheel, Role::Shell, Role::Shell}));
  CHECK(roles(0, 4) == (std::vector<Role>{Role::Shell, Role::Shell}));
  // The parts that go on the car without a condition Kamata lacks (everything but the hub faces and the environment piece): the counts of the game's draw.
  const auto drawn = [&](unsigned model, unsigned level) {
    std::size_t count = 0;
    for (const CarDrawnPart& part : carDrawnParts(tables, model, level)) count += part.role != Role::HubFace && part.role != Role::EnvironmentPiece;
    return count;
  };
  CHECK(drawn(0, 0) == 12 && drawn(0, 3) == 6 && drawn(0, 4) == 2);
  CHECK(drawn(4, 0) == 16 && drawn(5, 3) == 10);
  CHECK(drawn(8, 2) == 18 && drawn(16, 4) == 2 && drawn(16, 3) == 8);
  CHECK(drawn(17, 0) == 15);
  // The hub faces are the wheel set's parts 0x10 (wheels 0 and 1) and 0x11 (2 and 3); the fixed pieces are the body set's, the wheels the wheel set's.
  const std::vector<CarDrawnPart> list = carDrawnParts(tables, 0, 0);
  CHECK(list[0].role == CarPartRole::Underbody && list[0].chainsPlayed == 2);  // the glass's first call heads the list, at the second row's state
  CHECK(list[5].set == CarPartSet::Wheels && list[5].part == 0x10 && list[6].part == 0x10 && list[7].part == 0x11 && list[8].part == 0x11 && list[8].frameIndex == 3);
  CHECK(list[1].set == CarPartSet::Wheels && list[4].part == 3 && list[9].set == CarPartSet::Body && list[9].part == 6 && list[12].part == 9 && list[12].frameIndex == 3);
  CHECK(list[13].set == CarPartSet::Body && list[13].part == 14 && list[14].part == 0 && list[15].part == 0 && list[16].part == 1 && list[16].chainsPlayed == 7);  // the glass proper: every chain
  // The shell's group is drawn twice by the game, before the list's last texel chain and after it: the earlier call is listed first (the paint's base coat is in it).
  CHECK(list[14].role == CarPartRole::Shell && list[14].chainsPlayed == 4 && list[15].role == CarPartRole::Shell && list[15].chainsPlayed == 5);
  // The models from 16 have no environment piece (their extra piece is the part 14 at the nearest levels); model 17's second extra piece draws with the underbody.
  const std::vector<CarDrawnPart> seventeen = carDrawnParts(tables, 17, 0);
  const std::vector<Role> sixteen = roles(16, 0);
  CHECK(!sixteen.empty() && std::count(sixteen.begin(), sixteen.end(), Role::EnvironmentPiece) == 0);
  CHECK(seventeen[13].role == Role::Shell && seventeen[14].role == Role::ExtraPiece && seventeen[14].part == 14 && seventeen[14].chainsPlayed == 4 && seventeen[16].part == 14 && seventeen[16].chainsPlayed == 5);
  CHECK(seventeen[17].part == 15 && seventeen[17].chainsPlayed == 7);
  CHECK(seventeen.size() == 19 && seventeen.back().role == Role::Underbody && seventeen.back().part == 1);
  // The glass proper is the underbody's later call (and model 17's second extra piece, drawn with it): marked, and nothing else is, at the levels that have it; none at level 3 and up.
  const auto glassCount = [&](unsigned model, unsigned level) {
    const std::vector<CarDrawnPart> all = carDrawnParts(tables, model, level);
    return std::count_if(all.begin(), all.end(), [](const CarDrawnPart& p) { return p.glassProper; });
  };
  CHECK(glassCount(0, 0) == 1 && glassCount(0, 2) == 1 && glassCount(0, 3) == 0 && glassCount(17, 0) == 2 && glassCount(17, 3) == 0);
  CHECK(list.back().glassProper && !list[0].glassProper && seventeen[17].glassProper && seventeen[18].glassProper && !seventeen[16].glassProper);
}

// A bundle of two chains: the count, two offsets, and at each offset a "cnt" tag of one quadword, its data and a "ret" tag.
std::vector<std::uint8_t> makeBundle() {
  std::vector<std::uint8_t> bytes(0x100, 0);
  load_test::put(bytes, 0, 2, 4);
  load_test::put(bytes, 4, 0x20, 4);
  load_test::put(bytes, 8, 0x60, 4);
  for (std::size_t chain = 0; chain < 2; ++chain) {
    const std::size_t at = 0x20 + 0x40 * chain;
    load_test::put(bytes, at, 0x10000001, 4);
    for (std::size_t i = 0; i < 16; ++i) bytes[at + 16 + i] = static_cast<std::uint8_t>(0x10 * (chain + 1) + i);
    load_test::put(bytes, at + 32, 0x60000000, 4);
  }
  return bytes;
}

void testBundle() {
  const std::vector<std::uint8_t> bundle = makeBundle();
  const auto first = carBundleChain(bundle, 2, 0);
  CHECK(first.ok() && first.value.size() == 16 && first.value[0] == 0x10 && first.value[15] == 0x1F);
  const auto second = carBundleChain(bundle, 2, 1);
  CHECK(second.ok() && second.value.size() == 16 && second.value[0] == 0x20);
  CHECK(!carBundleChain(bundle, 5, 0).ok());  // the count is not the one asked for
  CHECK(!carBundleChain(bundle, 2, 2).ok());  // no such chain
  std::vector<std::uint8_t> outside = bundle;
  load_test::put(outside, 8, 0x400, 4);
  CHECK(!carBundleChain(outside, 2, 1).ok());  // an offset outside the entry
  std::vector<std::uint8_t> open = bundle;
  load_test::put(open, 0x20 + 32, 0x10000040, 4);  // the closing tag becomes a "cnt" that runs past the entry
  CHECK(!carBundleChain(open, 2, 0).ok());
}

void testCompose() {
  CarChainSet set;
  set.variant.assign(kCarVariantChains, {});
  set.partSet.assign(kCarPartSetChains, {});
  gs::ImageMemory memory;
  const std::vector<CarChainRef> missing = refs({{Source::Variant, 13}});  // a bundle has twelve
  CHECK(!composeCarLodChains(set, missing, memory).ok());
  const std::vector<CarChainRef> empty = refs({{Source::Variant, 0}, {Source::PartSet, 4}});  // empty chains play to nothing
  CHECK(composeCarLodChains(set, empty, memory).ok());
}

// The turntable sweep's list (`turntableSweepParts`, `0x2282D0`): the code's body parts 0 and 1 at the car's matrix are level 0's shell and underbody of the level tables (these rows are the executable's, and
// `assets_menu_engine_disc` checks the disc's); the list is the wheels 0 to 3, the fixed pieces 6 to 9, the shell, the model's extras and the underbody, each once.
void testSweepParts() {
  const geometry::CarLodTables tables = makeTables();
  CHECK(tables.id(geometry::CarLodRow::Body, 0) == kTurntableSweepShell && tables.id(geometry::CarLodRow::Underbody, 0) == kTurntableSweepUnderbody);
  const std::vector<CarDrawnPart> plain = turntableSweepParts(0);
  CHECK(plain.size() == 10);
  for (unsigned i = 0; i < 4 && plain.size() == 10; ++i) {
    CHECK(plain[i].set == CarPartSet::Wheels && plain[i].part == i && plain[i].role == CarPartRole::SpinningWheel && plain[i].frameIndex == i);
    CHECK(plain[4 + i].set == CarPartSet::Body && plain[4 + i].part == 6 + i && plain[4 + i].role == CarPartRole::FixedPiece && plain[4 + i].frameIndex == i);
  }
  if (plain.size() == 10) CHECK(plain[8].role == CarPartRole::Shell && plain[8].part == kTurntableSweepShell && plain[9].role == CarPartRole::Underbody && plain[9].part == kTurntableSweepUnderbody);
  // The extras are level 0's ids of each class's row: 0xF and 0x10 for 4 and 5, 0xF for 8, 0xE for 16, 0xE and 0xF for 17 (its second at the first's hinge: frame index 1, `extraPiecePlace`).
  const auto extras = [](unsigned model) {
    std::vector<std::pair<unsigned, unsigned>> out;
    for (const CarDrawnPart& part : turntableSweepParts(model)) {
      if (part.role == CarPartRole::ExtraPiece) out.push_back({part.part, part.frameIndex});
    }
    return out;
  };
  using Pairs = std::vector<std::pair<unsigned, unsigned>>;
  CHECK(extras(4) == (Pairs{{0xF, 0}, {0x10, 1}}) && extras(5) == extras(4) && extras(8) == (Pairs{{0xF, 0}}) && extras(16) == (Pairs{{0xE, 0}}) && extras(17) == (Pairs{{0xE, 0}, {0xF, 1}}));
  CHECK(tables.id(geometry::CarLodRow::ExtraClass4, 0) == 0xF && tables.id(geometry::CarLodRow::ExtraClass8, 0) == 0xF && tables.id(geometry::CarLodRow::ExtraClass16, 0) == 0xE && tables.id(geometry::CarLodRow::ExtraClass17, 0) == 0xE);
}

}  // namespace

int main() {
  testOrder();
  testStates();
  testDrawnParts();
  testSweepParts();
  testBundle();
  testCompose();
  std::printf("%s\n", g_failures == 0 ? "car lod chains test OK" : "car lod chains test FAILED");
  return g_failures == 0 ? 0 : 1;
}
