// The two readers of inline labels agree on the user's executable (K8 U6): the product's `assets::readInlineLabel` (what the host's layers draw) and the menus' test module's interpreter
// (`menutest::readInlineLabels`, which the walks compare with the oracle's text). For every function a screen names a label of, each slot reads the same text, and the slot after the last is refused by the product.
// Lives outside tests/menu on purpose: the test module may not use the production readers (layering), so the comparison is a test of its own. Skipped (exit 77) without the disc.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/inline_label.h"
#include "menu/exe_image.h"

namespace {

// The functions the screens build labels in (the screens' `inlineLabel(function, slot)` constants): main menu, sound set-up, class list, new entry difficulty, the Time Attack and course type pages, the
// two players' results, the course card's information, the status report's car panel (two).
constexpr std::uint32_t kFunctions[] = {0x275E78, 0x2918F0, 0x262558, 0x283D90, 0x280E38, 0x280920, 0x273840, 0x27DCC8, 0x27EB28, 0x27F1A8};

// Where the test module reads more runs than there are labels: the extra runs are not labels, and the product rightly reads none there. 0x280E38 (the Time Attack page) stores `(3 - a0) << 4` and that
// plus 4 at 0x28 and 0x24 of its frame; the test module starts with a0 = 0 and reads '0' and '4' as slots 4 and 5. The screens draw slots 1 to 3 (STANDARD, EXTRA, DUEL).
std::size_t labelsOf(std::uint32_t function, std::size_t testModuleRuns) { return function == 0x280E38 ? 3 : testModuleRuns; }

}  // namespace

int main() {
  const std::string path = kamata::menutest::ExeImage::pathFromEnvironment();
  if (path.empty()) {
    std::printf("skipped: set KAMATA_DISC_FOLDER or KAMATA_MENU_EXE\n");
    return 77;
  }
  kamata::menutest::ExeImage exe;
  std::string error;
  if (!exe.open(path, error)) {
    std::printf("skipped: %s\n", error.c_str());
    return 77;
  }
  auto image = kamata::assets::ExecutableImage::parse(exe.file());
  if (!image.ok()) {
    std::printf("FAIL: the product cannot parse %s: %s\n", path.c_str(), image.error.c_str());
    return 1;
  }
  int failures = 0, labels = 0;
  for (const std::uint32_t function : kFunctions) {
    std::vector<std::string> theirs = kamata::menutest::readInlineLabels(exe, function);
    theirs.resize(std::min(theirs.size(), labelsOf(function, theirs.size())));
    if (theirs.empty()) {
      std::printf("FAIL: the test module reads no label in 0x%06X\n", function);
      ++failures;
    }
    for (std::uint32_t slot = 1; slot <= theirs.size(); ++slot) {
      const auto ours = kamata::assets::readInlineLabel(image.value, function, slot);
      ++labels;
      if (!ours.ok() || ours.value != theirs[slot - 1]) {
        std::printf("FAIL: 0x%06X slot %u: product '%s', test module '%s'\n", function, slot, ours.ok() ? ours.value.c_str() : ours.error.c_str(), theirs[slot - 1].c_str());
        ++failures;
      }
    }
    if (kamata::assets::readInlineLabel(image.value, function, static_cast<std::uint32_t>(theirs.size()) + 1).ok()) {
      std::printf("FAIL: 0x%06X: the product reads a slot past the test module's %zu\n", function, theirs.size());
      ++failures;
    }
  }
  std::printf("inline labels: %zu functions, %d labels, %d differences\n", sizeof kFunctions / sizeof kFunctions[0], labels, failures);
  return failures == 0 ? 0 : 1;
}
