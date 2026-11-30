#pragma once
// A function of the update tree that cannot go on: a count beyond its list, a ref that names no car, a node outside the course, a course without nodes, a
// point in no segment (the places where the original breaks, loops for ever or indexes past a table). It throws this, with the name of the function and what,
// and stores nothing after the failure; what it stored before stays, so a state after a fault is not one to go on from (docs/behaviour/simstate.md 7.4).
#include <stdexcept>

namespace kamata::sim {

class SimFault : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

}  // namespace kamata::sim
