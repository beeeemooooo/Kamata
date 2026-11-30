#include "oracle_import/pad_log.h"

#include <algorithm>
#include <charconv>
#include <sstream>
#include <string>

namespace kamata::oracle_import {
namespace {

constexpr std::size_t kSampleFields = 13;

// The text after `"key":` up to the next ',' or '}' (a number), or up to the closing quote (a string).
bool field(std::string_view line, std::string_view key, bool quoted, std::string_view& out) {
  const std::string needle = "\"" + std::string(key) + "\":" + (quoted ? "\"" : "");
  const std::size_t at = line.find(needle);
  if (at == std::string_view::npos) return false;
  const std::size_t begin = at + needle.size();
  const std::size_t end = line.find(quoted ? '"' : ',', begin);
  const std::size_t stop = quoted ? end : std::min(end, line.find('}', begin));
  if (stop == std::string_view::npos) return false;
  out = line.substr(begin, stop - begin);
  return true;
}

template <class T>
bool parseNumber(std::string_view text, T& out, int base = 10) {
  const auto result = std::from_chars(text.data(), text.data() + text.size(), out, base);
  return result.ec == std::errc() && result.ptr == text.data() + text.size();
}

bool parseFloat(const std::string& text, float& out) {
  const auto result = std::from_chars(text.data(), text.data() + text.size(), out);  // locale independent
  return result.ec == std::errc() && result.ptr == text.data() + text.size();
}

std::vector<std::string> words(std::string_view text) {
  std::istringstream stream{std::string(text)};
  std::vector<std::string> out;
  for (std::string w; stream >> w;) out.push_back(w);
  return out;
}

// The thirteen fields starting at t[first]: connected, device id, buttons, six axes, analog sticks, analog triggers,
// rumble, dead zone. Nothing may follow them.
bool parseSampleFields(const std::vector<std::string>& t, std::size_t first, PadSample& out) {
  if (t.size() != first + kSampleFields) return false;
  std::uint64_t connected = 0, buttons = 0, analog = 0;
  if (!parseNumber(t[first], connected) || !parseNumber(t[first + 2], buttons, 16) ||
      !parseNumber(t[first + 9], analog))
    return false;
  out.connected = connected != 0;
  out.analog_sticks = analog != 0;
  out.buttons = static_cast<std::uint32_t>(buttons);
  for (std::size_t i = 0; i < out.axes.size(); ++i)
    if (!parseFloat(t[first + 3 + i], out.axes[i])) return false;
  return true;
}

}  // namespace

core::Outcome<PadAdmission> parsePadLine(std::string_view line) {
  using Admission = core::Outcome<PadAdmission>;
  std::string_view cycle, port, sample;
  if (!field(line, "cycle", false, cycle) || !field(line, "port", false, port) || !field(line, "sample", true, sample))
    return Admission::failure("pad line lacks cycle, port or sample");
  PadAdmission out;
  std::uint64_t p = 0;
  if (!parseNumber(cycle, out.cycle) || !parseNumber(port, p) || p > 1)
    return Admission::failure("pad line: bad cycle or port");
  out.port = static_cast<int>(p);
  if (!parseSampleFields(words(sample), 0, out.sample))
    return Admission::failure("pad line: the sample is not " + std::to_string(kSampleFields) + " valid fields");
  return Admission::success(out);
}

core::Outcome<std::vector<PadAdmission>> parsePadLog(std::string_view text) {
  using Log = core::Outcome<std::vector<PadAdmission>>;
  std::vector<PadAdmission> out;
  std::array<std::uint64_t, 2> last{};
  std::size_t number = 0;
  for (std::size_t at = 0; at < text.size();) {
    const std::size_t eol = std::min(text.find('\n', at), text.size());
    const std::string_view line = text.substr(at, eol - at);
    at = eol + 1;
    ++number;
    if (line.find_first_not_of(" \t\r") == std::string_view::npos) continue;
    auto parsed = parsePadLine(line);
    if (!parsed.ok()) return Log::failure("pad log line " + std::to_string(number) + ": " + parsed.error);
    if (parsed.value.cycle < last[static_cast<std::size_t>(parsed.value.port)])
      return Log::failure("pad log line " + std::to_string(number) + ": cycle goes backwards on its port");
    last[static_cast<std::size_t>(parsed.value.port)] = parsed.value.cycle;
    out.push_back(parsed.value);
  }
  return Log::success(std::move(out));
}

core::Outcome<std::array<PadSample, 2>> parsePadInitial(std::string_view workloadText) {
  using Initial = core::Outcome<std::array<PadSample, 2>>;
  std::array<PadSample, 2> out{};
  std::istringstream stream{std::string(workloadText)};
  std::size_t number = 0;
  for (std::string line; std::getline(stream, line);) {
    ++number;
    const auto t = words(line);
    if (t.empty() || t[0] != "pad_initial") continue;
    std::uint64_t port = 0;
    PadSample sample;
    if (t.size() < 2 || !parseNumber(t[1], port) || port > 1 || !parseSampleFields(t, 2, sample))
      return Initial::failure("workload line " + std::to_string(number) + ": malformed pad_initial");
    out[static_cast<std::size_t>(port)] = sample;
  }
  return Initial::success(out);
}

}  // namespace kamata::oracle_import
