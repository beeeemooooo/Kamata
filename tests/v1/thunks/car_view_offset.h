#pragma once
// Where a member of a narrow view of a car sits in the game's block: the car's own map says (car_map.h), by the member's name, so that a view declares
// no offset of its own (ARCHITECTURE.md, debt register: the views of the cars that the functions over the race's list name). `KAMATA_CAR_VIEW_FIELD(View,
// member, Class)` is `KAMATA_FIELD` with the offset looked up; `KAMATA_CAR_VIEW_REF` is `KAMATA_REF` for a word that holds a guest pointer. A name the car's
// map does not hold (or holds as a group's member) is a compile-time error.
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <utility>

#include "car_map.h"
#include "field_map.h"
#include "sim/car_record.h"

namespace kamata::v1 {

consteval std::uint32_t carOffset(std::string_view name) {
  for (const FieldEntry& f : kCarMap)
    if (f.group == nullptr && name == f.name) return f.gameOffset;
  throw "carOffset: the car's map has no member of that name";
}

// The member of the view has the type of the car's member of that name.
template <class ViewMember, class CarMember>
consteval bool sameMemberType() {
  static_assert(std::is_same_v<std::remove_cvref_t<ViewMember>, std::remove_cvref_t<CarMember>>, "a member of a view of a car has the type of the car's member");
  return true;
}

}  // namespace kamata::v1

#define KAMATA_CAR_VIEW_CHECK(View, member) \
  ::kamata::v1::sameMemberType<decltype(std::declval<View>().member), decltype(std::declval<::kamata::sim::Car>().member)>()
#define KAMATA_CAR_VIEW_FIELD(View, member, kind) \
  (static_cast<void>(KAMATA_CAR_VIEW_CHECK(View, member)), KAMATA_FIELD(View, member, ::kamata::v1::carOffset(#member), kind))
#define KAMATA_CAR_VIEW_REF(View, member, kind) \
  (static_cast<void>(KAMATA_CAR_VIEW_CHECK(View, member)), KAMATA_REF(View, member, ::kamata::v1::carOffset(#member), kind))
