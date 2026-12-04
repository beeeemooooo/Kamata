#include "host/update_check.h"

namespace kamata::host {

namespace {

// One decimal part of a version: 1 to 9 digits (so that it fits an unsigned without a check), nothing else.
bool readPart(std::string_view text, unsigned& out) {
  if (text.empty() || text.size() > 9) return false;
  unsigned value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
    value = value * 10 + static_cast<unsigned>(c - '0');
  }
  out = value;
  return true;
}

bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// The index after the string that starts at `from` (a quote), or npos when it never ends. `escaped` tells whether it held a backslash.
std::size_t skipString(std::string_view json, std::size_t from, bool& escaped) {
  escaped = false;
  for (std::size_t i = from + 1; i < json.size(); ++i) {
    if (json[i] == '\\') {
      escaped = true;
      ++i;   // the escaped character is never the closing quote
    } else if (json[i] == '"') {
      return i + 1;
    }
  }
  return std::string_view::npos;
}

}  // namespace

std::optional<Version> parseVersion(std::string_view text) {
  if (!text.empty() && (text.front() == 'v' || text.front() == 'V')) text.remove_prefix(1);
  const std::size_t first = text.find('.');
  if (first == std::string_view::npos) return std::nullopt;
  const std::size_t second = text.find('.', first + 1);
  if (second == std::string_view::npos) return std::nullopt;
  Version version;
  if (!readPart(text.substr(0, first), version.major) || !readPart(text.substr(first + 1, second - first - 1), version.minor) || !readPart(text.substr(second + 1), version.patch)) return std::nullopt;   // a fourth part's dot makes the last one fail
  return version;
}

std::string versionText(const Version& version) { return std::to_string(version.major) + "." + std::to_string(version.minor) + "." + std::to_string(version.patch); }

bool isNewer(const Version& latest, const Version& current) {
  if (latest.major != current.major) return latest.major > current.major;
  if (latest.minor != current.minor) return latest.minor > current.minor;
  return latest.patch > current.patch;
}

std::optional<std::string> extractTagName(std::string_view json) {
  std::size_t i = 0;
  while (i < json.size() && isSpace(json[i])) ++i;
  if (i >= json.size() || json[i] != '{') return std::nullopt;
  int depth = 0;
  char previous = 0;   // the last character that was not white space and not inside a string: '{' or ',' before a string at depth 1 means that the string is a key
  while (i < json.size()) {
    const char c = json[i];
    if (c == '"') {
      bool escaped = false;
      const std::size_t end = skipString(json, i, escaped);
      if (end == std::string_view::npos) return std::nullopt;
      if (depth == 1 && (previous == '{' || previous == ',') && !escaped && json.substr(i + 1, end - i - 2) == "tag_name") {
        std::size_t at = end;
        while (at < json.size() && isSpace(json[at])) ++at;
        if (at >= json.size() || json[at] != ':') return std::nullopt;
        ++at;
        while (at < json.size() && isSpace(json[at])) ++at;
        if (at >= json.size() || json[at] != '"') return std::nullopt;   // null or a number: no tag
        bool valueEscaped = false;
        const std::size_t valueEnd = skipString(json, at, valueEscaped);
        if (valueEnd == std::string_view::npos || valueEscaped) return std::nullopt;
        return std::string(json.substr(at + 1, valueEnd - at - 2));
      }
      previous = '"';
      i = end;
      continue;
    }
    if (c == '{' || c == '[') ++depth;
    if (c == '}' || c == ']') --depth;
    if (!isSpace(c)) previous = c;
    ++i;
  }
  return std::nullopt;
}

std::optional<Version> updateToOffer(const UpdateQuestion& question) {
  if (!question.enabled || !question.latestTag) return std::nullopt;
  const std::optional<Version> latest = parseVersion(*question.latestTag);
  if (!latest || !isNewer(*latest, question.current)) return std::nullopt;
  if (const std::optional<Version> told = parseVersion(question.notified); told && !isNewer(*latest, *told)) return std::nullopt;   // asked about this release (or a later one) already
  return latest;
}

}  // namespace kamata::host
