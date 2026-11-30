#pragma once
// Where the opening cinematic's character may be skinned (D2000): the host chooses the GPU when its floats equal the CPU's on the adapter in use (`Auto`), or never (`Cpu`, the forced fallback the tests and a player with a
// doubt use). The entry points read it once from the environment (`KAMATA_CHARACTER_SKIN`: `auto` or `cpu`; unset is `auto`) and pass it down; a value that is neither is refused there.
#include <cstring>
#include <string>

#include "core/outcome.h"

namespace kamata::host {

enum class CharacterSkinPolicy { Auto, Cpu };

// `text` is the variable's value, null when it is not set.
inline core::Outcome<CharacterSkinPolicy> characterSkinPolicyOf(const char* text) {
  using Result = core::Outcome<CharacterSkinPolicy>;
  if (text == nullptr || *text == 0 || std::strcmp(text, "auto") == 0) return Result::success(CharacterSkinPolicy::Auto);
  if (std::strcmp(text, "cpu") == 0) return Result::success(CharacterSkinPolicy::Cpu);
  return Result::failure(std::string("KAMATA_CHARACTER_SKIN=") + text + " is neither auto nor cpu");
}

}  // namespace kamata::host
