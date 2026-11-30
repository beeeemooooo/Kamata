#include "view/menu_calls.h"

#include <cstddef>

#include "core/value_hash.h"

namespace kamata::view {

namespace {

using core::mixValue;

template <class Array>
std::uint64_t mixWords(std::uint64_t h, const Array& words) {
  for (const std::uint32_t word : words) h = mixValue(h, word);
  return h;
}

// Structured bindings name every member: a member added to a struct stops the build until its hasher is changed with it.
std::uint64_t mixCall(std::uint64_t h, const MenuCall& call) {
  const auto& [primitive, anchor, intCount, floatCount, stackCount, index, site, ints, floats, stack, extra] = call;
  h = mixValue(h, primitive);
  h = mixValue(h, anchor);
  h = mixValue(h, intCount);
  h = mixValue(h, floatCount);
  h = mixValue(h, stackCount);
  h = mixValue(h, index);
  h = mixValue(h, site);
  h = mixWords(h, ints);
  h = mixWords(h, floats);
  h = mixWords(h, stack);
  return mixWords(h, extra);
}

std::uint64_t mixScene(std::uint64_t h, const MenuSceneRequest& scene) {
  const auto& [kind, site, index, words, callsBefore] = scene;
  h = mixValue(h, kind);
  h = mixValue(h, site);
  h = mixValue(h, index);
  h = mixWords(h, words);
  return mixValue(h, callsBefore);
}

}  // namespace

std::uint64_t hashMenuCallFrame(const MenuCallFrame& frame) {
  std::uint64_t h = core::kFnvOffset;
  h = mixValue(h, static_cast<std::uint64_t>(frame.calls.size()));
  for (const MenuCall& call : frame.calls) h = mixCall(h, call);
  h = mixValue(h, static_cast<std::uint64_t>(frame.scenes.size()));
  for (const MenuSceneRequest& scene : frame.scenes) h = mixScene(h, scene);
  h = mixValue(h, static_cast<std::uint64_t>(frame.textPool.size()));
  for (const char c : frame.textPool) h = mixValue(h, c);
  return h;
}

}  // namespace kamata::view
