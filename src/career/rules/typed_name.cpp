#include "career/rules/typed_name.h"

namespace kamata::career {

void trimTypedName(Record& record) {
  auto& name = record.name_short;
  if (name[kShortNameMax - 1] != ' ') return;
  name[kShortNameMax - 1] = 0;
  for (std::size_t i = kShortNameMax - 2; i >= 1 && name[i] == ' '; --i) name[i] = 0;
}

}  // namespace kamata::career
