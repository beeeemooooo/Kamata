#include "sim/demo_selector.h"

#include "core/library_random.h"

namespace kamata::sim {

namespace {

// `0x211AA0`: the generator's draw, the recurrence's state shifted down 16.
std::uint32_t draw(std::uint32_t& state) {
  state = core::nextLinearState(state);
  return state >> 16;
}

}  // namespace

// `0x218D80`: the list 0 to 6, then seven swaps, each of the entries at two draws modulo 7.
void DemoSelector::refill() {
  std::uint32_t state = timerSeed_ & 0xFFFFu;   // `0x211A68` keeps the timer's low 16 bits
  for (std::uint32_t i = 0; i < kDemoListSize; ++i) list_[i] = static_cast<std::int32_t>(i);
  for (int swap = 0; swap < 7; ++swap) {
    const std::uint32_t a = draw(state) % kDemoListSize;   // the first draw is evaluated first (two calls, in order)
    const std::uint32_t b = draw(state) % kDemoListSize;
    const std::int32_t held = list_[a];
    list_[a] = list_[b];
    list_[b] = held;
  }
  index_ = 0;
}

// `0x218E68`.
DemoPick DemoSelector::next() {
  if (index_ > kDemoListSize - 1) refill();
  DemoPick pick;
  pick.group = list_[index_++];
  pick.sub = sub_;
  switch (pick.group) {
    case 1:
    case 3:
      if (sub_ == 2) pick.sub = 0;
      break;
    case 4:
      if (sub_ == 1) pick.sub = 2;
      break;
    case 5:
      if (sub_ == 0) pick.sub = 1;
      break;
    case 6:
      if (sub_ != 1) pick.sub = 1;
      break;
    default: break;
  }
  pick.ramp = ramps_[static_cast<std::size_t>(pick.group) * kDemoSubs + static_cast<std::size_t>(pick.sub)];
  sub_ = (sub_ + 1) % 3;
  return pick;
}

}  // namespace kamata::sim
