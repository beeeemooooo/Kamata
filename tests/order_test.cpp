// The kernels of the race's bookkeeping in src/sim: the order of the cars, the pad channel requests, the ring helpers and the integer
// to float conversion. The comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp); these run without the game.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/vec4.h"
#include "sim/car_order.h"
#include "sim/course.h"
#include "sim/pad_channel.h"
#include "sim/race.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

void testCarOrder() {
  std::array<std::int32_t, kMaxRaceCars> keys{};
  keys[0] = 30; keys[1] = 10; keys[2] = 20; keys[3] = 10;
  CarOrder o = orderCars(keys, 4, 40);
  // the sort is stable: the two cars with key 10 keep their order
  CHECK(o.order[0] == 1 && o.order[1] == 3 && o.order[2] == 2 && o.order[3] == 0);
  // gaps between neighbours round the ring of 40: 10 to 10 is 0, 10 to 20 is 10, 20 to 30 is 10: the first widest is place 2
  CHECK(o.widestGapAt == 2);
  // keys already in order
  keys[0] = 1; keys[1] = 2; keys[2] = 3; keys[3] = 38;
  o = orderCars(keys, 4, 40);
  CHECK(o.order[3] == 3);
  // the gap from 3 to 38 is 35 on a ring of 40: the short way round is 5, the others are 1: the widest is place 3
  CHECK(o.widestGapAt == 3);
  // one car and none
  CHECK(orderCars(keys, 1, 40).widestGapAt == 0 && orderCars(keys, 0, 40).widestGapAt == 0);
  // fourteen cars fit
  std::array<std::int32_t, kMaxRaceCars> many{};
  for (std::int32_t i = 0; i < kMaxRaceCars; ++i) many[static_cast<std::size_t>(i)] = (i * 7) % 5;
  const CarOrder big = orderCars(many, kMaxRaceCars, 40);
  CHECK(many[static_cast<std::size_t>(big.order[0])] == 0 && many[static_cast<std::size_t>(big.order[13])] == 4);
}

void testPadChannel() {
  PadChannelUpdate u = updatePadChannel(0, 50, 40);
  CHECK(u.raisePeak && u.peak == 50 && !u.selectMode);
  u = updatePadChannel(0, 40, 40);
  CHECK(!u.raisePeak && !u.selectMode);
  u = updatePadChannel(2, 10, 99);
  CHECK(u.selectMode && u.mode == 2 && !u.raisePeak);
  CHECK(!updatePadChannel(4, 10, 0).selectMode && !updatePadChannel(-1, 10, 0).selectMode && !updatePadChannel(1ll << 40, 10, 0).selectMode);
  // the request: only in the racing states and while not held
  CHECK(!requestPadChannel(1, 0, 0, 5).send && !requestPadChannel(4, 0, 0, 5).send && !requestPadChannel(2, 1, 0, 5).send);
  PadChannelRequest r = requestPadChannel(3, 0, 0, 77);
  CHECK(r.send && r.request == 0 && r.level == 77);
  // a kind 1 level becomes a mode of 1 to 3, 85 levels each
  CHECK(requestPadChannel(2, 0, 1, 1).request == 1 && requestPadChannel(2, 0, 1, 85).request == 1 && requestPadChannel(2, 0, 1, 86).request == 2);
  CHECK(requestPadChannel(2, 0, 1, 171).request == 3 && requestPadChannel(2, 0, 1, 255).request == 3 && requestPadChannel(2, 0, 1, 0).request == 1);
  CHECK(!requestPadChannel(2, 0, 2, 5).send);
}

void testRingHelpers() {
  CHECK(ringGapMagnitude(10, 20, 40) == 10 && ringGapMagnitude(38, 3, 40) == 5 && ringGapMagnitude(3, 38, 40) == 5 && ringGapMagnitude(0, 20, 40) == 20);
  CHECK(!moreThanHalfRoundAhead(5, 5, 40) && !moreThanHalfRoundAhead(25, 5, 40) && moreThanHalfRoundAhead(26, 5, 40));
  CHECK(!moreThanHalfRoundAhead(3, 30, 40) && moreThanHalfRoundAhead(3, 20, 40));  // 3 - 30 + 40 = 13 is not past half, 3 - 20 + 40 = 23 is
}

void testIntegerConversion() {
  const kamata::core::Vec4 v = kamata::core::fromIntegers(-3, 0, 7, 16777219);
  CHECK(v.x == -3.0f && v.y == 0.0f && v.z == 7.0f && v.w == 16777220.0f);  // rounded to nearest, not truncated
}

}  // namespace

int main() {
  testCarOrder();
  testPadChannel();
  testRingHelpers();
  testIntegerConversion();
  std::printf(g_failures ? "%d check(s) failed\n" : "race order tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
