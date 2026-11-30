#include "commands/trail_command.h"

#include <cstdio>
#include <string>

#include "command.h"
#include "file_io.h"
#include "trail/trail.h"

namespace kamata::tool {

namespace {

core::Outcome<trail::Trail> loadTrail(const std::string& path) {
  const auto file = readFile(path);
  if (!file.ok()) return core::Outcome<trail::Trail>::failure(file.error);
  auto decoded = trail::decodeTrail(file.value);
  if (!decoded.ok()) decoded.error = path + ": " + decoded.error;
  return decoded;
}

}  // namespace

int runTrail(std::span<const std::string_view> args) {
  constexpr const char* kUsage = "usage: kamatatool trail compare <a.ktrl> <b.ktrl> [--names <map.txt>]\n";
  if (args.size() < 3 || args[0] != "compare") {
    std::fprintf(stderr, kUsage);
    return kExitError;
  }
  trail::NameMap names;
  for (std::size_t i = 3; i < args.size(); ++i) {
    if (args[i] != "--names" || i + 1 >= args.size()) {
      std::fprintf(stderr, "kamatatool: unknown argument '%s'\n", std::string(args[i]).c_str());
      return kExitError;
    }
    const std::string path(args[++i]);
    const auto file = readFile(path);
    if (!file.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", file.error.c_str());
      return kExitError;
    }
    auto parsed = trail::parseNameMap(std::string_view(reinterpret_cast<const char*>(file.value.data()), file.value.size()));
    if (!parsed.ok()) {
      std::fprintf(stderr, "kamatatool: %s: %s\n", path.c_str(), parsed.error.c_str());
      return kExitError;
    }
    names = std::move(parsed.value);
  }
  const auto a = loadTrail(std::string(args[1]));
  if (!a.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", a.error.c_str());
    return kExitError;
  }
  const auto b = loadTrail(std::string(args[2]));
  if (!b.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", b.error.c_str());
    return kExitError;
  }
  const trail::Divergence d = trail::compare(a.value, b.value);
  std::printf("A: %zu entries, digest %016llx\nB: %zu entries, digest %016llx\n", a.value.entries.size(), static_cast<unsigned long long>(trail::digest(a.value)),
              b.value.entries.size(), static_cast<unsigned long long>(trail::digest(b.value)));
  std::printf("%s\n", trail::describe(d, names).c_str());
  return d.kind == trail::DivergenceKind::None ? kExitOk : kExitDiffers;
}

}  // namespace kamata::tool
