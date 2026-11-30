#pragma once
// What the stages over the race's list of cars ask of the callables that reach a car (car_order_stage.h, neighbours_stage.h): for a ref of the list (a guest
// address in V1, an index plus one in `sim::step`; simstate.md 3.4, 7.3.4) `CarsByRef` gives an lvalue reference to the car, or to the view of the car's words
// the stage uses, so that a store goes through it; the members the object must have are named by each stage. `KeyByRef` is a lookup of a value of the car.
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "sim/race.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

// A car of the game's pool is the ref `index + 1` (0 is no car; simstate.md 3.4) and the pool index of a ref is `ref - 1`.
inline constexpr std::uint32_t poolCarRef(std::size_t index) { return static_cast<std::uint32_t>(index) + 1; }
inline constexpr std::size_t poolIndexOfRef(std::uint32_t ref) { return static_cast<std::size_t>(ref) - 1; }

// The pool index of a ref the race's lists hold, refused (`SimFault`, `what` says whose) when the ref names no car of the pool: the views follow the car at the head of a list.
inline std::size_t poolIndexChecked(std::uint32_t ref, const char* what) {
  if (ref == 0 || poolIndexOfRef(ref) >= static_cast<std::size_t>(kMaxRaceCars)) throw SimFault(what);
  return poolIndexOfRef(ref);
}

// Whether each of the first `count` refs of a list names a different car (a car in a list twice is not a case the original was written for: the stages that
// reach the cars by reference refuse it: not a case the original was written for, refused as ours, simstate.md 7.4).
template <class Refs>
inline bool refsDistinct(const Refs& refs, std::int32_t count) {
  for (std::int32_t i = 0; i < count; ++i)
    for (std::int32_t j = i + 1; j < count; ++j)
      if (refs[static_cast<std::size_t>(i)] == refs[static_cast<std::size_t>(j)]) return false;
  return true;
}

template <class F>
concept CarsByRef = std::invocable<F&, std::uint32_t> && std::is_lvalue_reference_v<std::invoke_result_t<F&, std::uint32_t>>;

template <class F>
concept KeyByRef = std::invocable<F&, std::uint32_t> && std::convertible_to<std::invoke_result_t<F&, std::uint32_t>, std::int32_t>;

}  // namespace kamata::sim
