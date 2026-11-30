#include "global_words_map.h"
#include "record_io.h"
#include "sim/race_setup.h"
#include "thunk.h"

namespace kamata::v1 {

// The second random stream starts from a0 (sim::seedSecondStream): the data-section words are read through their map, from gp - 0x5BF0, and the
// changed one is stored.
void thunk_211a88(Call& call) {
  const std::uint32_t base = call.globalPointer() - kGlobalWordsBelowGp;
  const sim::GlobalWords before = readRecord<sim::GlobalWords>(call, base, kGlobalWordsMap);
  sim::GlobalWords words = before;
  sim::seedSecondStream(words, call.argument(0));
  writeChanges(call, base, before, words, kGlobalWordsMap);
}

}  // namespace kamata::v1
