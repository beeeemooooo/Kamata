#pragma once
// A whole number in decimal and nothing else, for the commands' options: no sign, no space, no trailing text.
#include <charconv>
#include <string_view>
#include <system_error>

namespace kamata::tool {

template <class T>
bool parseWholeNumber(std::string_view text, T& value) {
  T parsedValue{};
  const auto parsed = std::from_chars(text.data(), text.data() + text.size(), parsedValue);
  if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) return false;
  value = parsedValue;
  return true;
}

}  // namespace kamata::tool
