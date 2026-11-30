#include "survey_options.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <thread>

#include "command.h"

namespace kamata::tool {

bool parseSurveyOptions(std::span<const std::string_view> args, const char* usage, SurveyOptions& options) {
  if (args.empty()) {
    std::fprintf(stderr, "%s", usage);
    return false;
  }
  options.disc = std::string(args[0]);
  options.threads = std::max(1u, std::thread::hardware_concurrency());
  for (std::size_t i = 1; i < args.size(); ++i) {
    const std::string_view arg = args[i];
    if (arg == "--threads" && i + 1 < args.size()) {
      const std::string_view text = args[++i];
      unsigned value = 0;
      const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
      if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || value == 0 || value > 9999) {
        std::fprintf(stderr, "kamatatool: --threads wants a number from 1 to 9999\n");
        return false;
      }
      options.threads = value;
    } else if (arg == "--expect" && i + 1 < args.size()) {
      if (!options.expectations.add(args[++i])) return false;
    } else {
      std::fprintf(stderr, "kamatatool: unknown argument '%s'\n%s", std::string(arg).c_str(), usage);
      return false;
    }
  }
  return true;
}

}  // namespace kamata::tool
