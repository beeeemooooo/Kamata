#pragma once
// Hashing a record value by value (K3 plan 3.4): each number is mixed in on its own, never the bytes of a struct, whose padding is
// not part of its value. The `static_assert` is the guard: a type that is not a number or an enum does not compile, so a record's
// hasher has to name every field it holds.
#include <cstdint>
#include <type_traits>

#include "core/hash.h"

namespace kamata::core {

template <class Value>
std::uint64_t mixValue(std::uint64_t hash, const Value& value) {
  static_assert(std::is_arithmetic_v<Value> || std::is_enum_v<Value>, "hash value by value, never by the bytes of a record (padding)");
  return fnv1a64(&value, sizeof value, hash);
}

}  // namespace kamata::core
