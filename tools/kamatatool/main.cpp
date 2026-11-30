// kamatatool: Kamata's command-line tools (plan 7.3, "Tools to build"). One
// executable, one subcommand per file under commands/. Surveys, the perf gate
// and trace comparison join as commands when their phases arrive.
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "command.h"

using namespace kamata::tool;

static int printHelp() {
  std::printf("usage: kamatatool <command> [arguments]\n\ncommands:\n");
  for (const Command& c : commands()) {
    const std::string left = std::string(c.name) + (c.usage.empty() ? "" : " " + std::string(c.usage));
    std::printf("  %-34s %.*s\n", left.c_str(), static_cast<int>(c.summary.size()), c.summary.data());
  }
  return kExitOk;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    printHelp();
    return kExitError;
  }
  const std::string_view name = argv[1];
  if (name == "help" || name == "--help") return printHelp();

  const std::vector<std::string_view> args(argv + 2, argv + argc);
  for (const Command& c : commands()) {
    if (c.name == name) return c.run(args);
  }
  std::fprintf(stderr, "kamatatool: unknown command '%s' (try 'kamatatool help')\n", argv[1]);
  return kExitError;
}
