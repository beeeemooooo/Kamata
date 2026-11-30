// Contract K2 (view/menu_calls.h): the frame of a menu tick is plain data. Equality is by value, the hash is by value and by order, and every field of a call takes part in both.
#include <cstdio>
#include <utility>

#include "check.h"
#include "view/menu_calls.h"

int g_failures = 0;

namespace {

using namespace kamata::view;

MenuCall call(MenuPrimitive primitive, std::uint32_t site, std::uint16_t index, std::uint32_t first) {
  MenuCall c;
  c.primitive = primitive;
  c.site = site;
  c.index = index;
  c.intCount = 1;
  c.ints[0] = first;
  return c;
}

MenuCallFrame twoCalls() {
  MenuCallFrame frame;
  frame.calls.push_back(call(MenuPrimitive::ColourFetch, 0x275F10, 0, 81));
  frame.calls.push_back(call(MenuPrimitive::Sprite, 0x275F40, 0, 27));
  return frame;
}

}  // namespace

int main() {
  static_assert(static_cast<int>(MenuPrimitive::InfoGlyph) + 1 == kMenuPrimitiveCount);

  const MenuCallFrame a = twoCalls();
  CHECK(a == twoCalls());
  CHECK(hashMenuCallFrame(a) == hashMenuCallFrame(twoCalls()));

  // Order: the same calls swapped are another frame, with another hash.
  MenuCallFrame swapped = a;
  std::swap(swapped.calls[0], swapped.calls[1]);
  CHECK(!(swapped == a));
  CHECK(hashMenuCallFrame(swapped) != hashMenuCallFrame(a));

  // Every field of a call counts, and nothing else: each change alone moves equality and the hash.
  const auto differs = [&](auto change) {
    MenuCallFrame b = a;
    change(b.calls[1]);
    return !(b == a) && hashMenuCallFrame(b) != hashMenuCallFrame(a);
  };
  CHECK(differs([](MenuCall& c) { c.primitive = MenuPrimitive::Text; }));
  CHECK(differs([](MenuCall& c) { c.anchor = MenuAnchor::Right; }));
  CHECK(differs([](MenuCall& c) { c.intCount = 2; }));
  CHECK(differs([](MenuCall& c) { c.floatCount = 1; }));
  CHECK(differs([](MenuCall& c) { c.stackCount = 1; }));
  CHECK(differs([](MenuCall& c) { c.index = 1; }));
  CHECK(differs([](MenuCall& c) { c.site = 0x275F44; }));
  CHECK(differs([](MenuCall& c) { c.ints[7] = 1; }));
  CHECK(differs([](MenuCall& c) { c.floats[3] = 0x3F800000; }));
  CHECK(differs([](MenuCall& c) { c.stack[3] = 5; }));
  CHECK(differs([](MenuCall& c) { c.extra[3] = 5; }));

  // Count: a frame with a call fewer differs even when the calls it has are a prefix.
  MenuCallFrame shorter = a;
  shorter.calls.pop_back();
  CHECK(!(shorter == a) && hashMenuCallFrame(shorter) != hashMenuCallFrame(a));

  // Scene requests take part, and clear() empties both lists.
  MenuCallFrame withScene = a;
  withScene.scenes.push_back(MenuSceneRequest{.kind = 1, .site = 0x2297D0, .index = 0});
  CHECK(!(withScene == a) && hashMenuCallFrame(withScene) != hashMenuCallFrame(a));
  withScene.scenes[0].words[7] = 9;
  MenuCallFrame other = a;
  other.scenes.push_back(MenuSceneRequest{.kind = 1, .site = 0x2297D0, .index = 0});
  CHECK(hashMenuCallFrame(withScene) != hashMenuCallFrame(other));
  MenuCallFrame placed = other;   // a request's place among the calls counts too (the layer orders its pieces against the fills by it)
  placed.scenes[0].callsBefore = 1;
  CHECK(!(placed == other) && hashMenuCallFrame(placed) != hashMenuCallFrame(other));
  MenuCallFrame withText = a;
  withText.textPool = {'a', 0};
  CHECK(!(withText == a) && hashMenuCallFrame(withText) != hashMenuCallFrame(a));
  static_assert(isOracleLogged(MenuPrimitive::ResourceLoad) && !isOracleLogged(MenuPrimitive::DrawState));
  static_assert(text_ref::isStackBacked(text_ref::inlineLiteral(0x275E78, 3)) && !text_ref::isStackBacked(text_ref::runtime(4)) && text_ref::exe(0x32D8D8) == 0x32D8D8);
  withText.clear();
  CHECK(withText.textPool.empty());
  withScene.clear();
  CHECK(withScene.calls.empty() && withScene.scenes.empty());
  CHECK(hashMenuCallFrame(withScene) == hashMenuCallFrame(MenuCallFrame{}));

  if (g_failures == 0) std::printf("view menu calls: ok\n");
  return g_failures == 0 ? 0 : 1;
}
