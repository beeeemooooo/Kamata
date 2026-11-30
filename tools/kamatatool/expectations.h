#pragma once
// The `--expect key=value` options of the survey commands: a list of figures the run must show, checked against what the survey found.
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace kamata::tool {

class Expectations {
 public:
  // Takes one `key=value` argument. Returns false, after saying so on stderr, when it has no key or no `=`.
  bool add(std::string_view pair);

  // Compares every expectation with `figure(key)`, which gives a figure's value as text and an empty string for a key the survey does not
  // have. Prints each that differs. Returns kExitOk, kExitDiffers when one differs or `exitCode` already says so, or kExitError for an
  // unknown key.
  int check(const std::function<std::string(const std::string&)>& figure, int exitCode) const;

 private:
  struct Expectation {
    std::string key;
    std::string value;
  };
  std::vector<Expectation> list_;
};

}  // namespace kamata::tool
