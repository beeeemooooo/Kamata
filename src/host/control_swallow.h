#pragma once
// A press that closed the settings menu must not reach the game (ours, piece S3): Escape or Triangle held when the menu is left would be a pause or a step back on the game's next tick, Enter or Cross held from the
// last change would be Start, and Circle (the menu's Back) is the look back in the analog pad layout. After the menu closes the buttons that were down stay masked, each until it has been seen up, and a fresh press is
// the game's at once. The directions and pedals are never masked (a race may be steered on the moment the menu closes). The second player's pad is masked for its buttons too (Start, confirm, back, the gears, look back).
// Pure: the host takes the mask at the close (`arm`, with the controls of that moment) and puts every sample of the controls through `filter`.
#include "host/control_state.h"

namespace kamata::host {

class ControlSwallow {
 public:
  // The menu has just closed: the buttons down in `raw` (the controls as they are now) are masked until they are up.
  void arm(const ControlState& raw) { masked_ = buttonsOf(raw); }

  ControlState filter(const ControlState& raw) {
    const Buttons down = buttonsOf(raw);
    masked_.start = masked_.start && down.start;   // a button seen up is the game's again
    masked_.confirm = masked_.confirm && down.confirm;
    masked_.back = masked_.back && down.back;
    masked_.escape = masked_.escape && down.escape;
    masked_.l1 = masked_.l1 && down.l1;
    masked_.r1 = masked_.r1 && down.r1;
    masked_.triangle = masked_.triangle && down.triangle;
    masked_.square = masked_.square && down.square;
    masked_.circle = masked_.circle && down.circle;
    masked_.select = masked_.select && down.select;
    masked_.lookBack = masked_.lookBack && down.lookBack;
    masked_.second = {masked_.second.start && down.second.start, masked_.second.confirm && down.second.confirm, masked_.second.back && down.second.back,
                      masked_.second.l1 && down.second.l1,       masked_.second.r1 && down.second.r1,           masked_.second.lookBack && down.second.lookBack};
    ControlState state = raw;
    state.start = raw.start && !masked_.start;
    state.confirm = raw.confirm && !masked_.confirm;
    state.back = raw.back && !masked_.back;
    state.escape = raw.escape && !masked_.escape;
    state.l1 = raw.l1 && !masked_.l1;
    state.r1 = raw.r1 && !masked_.r1;
    state.triangle = raw.triangle && !masked_.triangle;
    state.square = raw.square && !masked_.square;
    state.circle = raw.circle && !masked_.circle;
    state.select = raw.select && !masked_.select;
    state.lookBack = raw.lookBack && !masked_.lookBack;
    state.second.start = raw.second.start && !masked_.second.start;
    state.second.confirm = raw.second.confirm && !masked_.second.confirm;
    state.second.back = raw.second.back && !masked_.second.back;
    state.second.l1 = raw.second.l1 && !masked_.second.l1;
    state.second.r1 = raw.second.r1 && !masked_.second.r1;
    state.second.lookBack = raw.second.lookBack && !masked_.second.lookBack;
    return state;
  }

 private:
  struct SecondButtons {
    bool start = false, confirm = false, back = false, l1 = false, r1 = false, lookBack = false;
  };
  struct Buttons {
    bool start = false, confirm = false, back = false, escape = false, l1 = false, r1 = false, triangle = false, square = false, select = false, lookBack = false, circle = false;
    SecondButtons second;
  };
  static Buttons buttonsOf(const ControlState& s) {
    return {s.start, s.confirm, s.back, s.escape, s.l1, s.r1, s.triangle, s.square, s.select, s.lookBack, s.circle, {s.second.start, s.second.confirm, s.second.back, s.second.l1, s.second.r1, s.second.lookBack}};
  }

  Buttons masked_;
};

}  // namespace kamata::host
