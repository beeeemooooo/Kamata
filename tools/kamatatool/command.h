#pragma once
// A kamatatool subcommand. Every command is one file with one entry point;
// commands.cpp is the only list of them.
//
// Exit codes, as in kamata_trail: 0 the answer is "yes/equal/compatible",
// 1 the answer is "no" (a difference was found), 2 usage or file error.
#include <span>
#include <string_view>

namespace kamata::tool {

constexpr int kExitOk = 0;
constexpr int kExitDiffers = 1;
constexpr int kExitError = 2;

struct Command {
  std::string_view name;
  std::string_view usage;    // arguments after the name
  std::string_view summary;  // one line
  int (*run)(std::span<const std::string_view> args);
};

// All commands, in the order `help` lists them.
std::span<const Command> commands();

}  // namespace kamata::tool
