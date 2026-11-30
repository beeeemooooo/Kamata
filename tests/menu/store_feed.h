#pragma once
// The store the test module lends to a screen, fed with the walk's card (K8 K6B): the card's data file is decoded through the career codec and every used slot is put in the recording store. Header only, so the
// kit's unit test can check the feeding without the walk runner.
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "career/codec.h"
#include "career/recording_save_store.h"
#include "career/save_file.h"

namespace kamata::menutest {

// Every used slot of the decoded file goes into the store (`RecordingSaveStore::put`); an empty slot stays empty.
inline void feedStore(const career::SaveFile& file, career::RecordingSaveStore& store) {
  for (std::size_t slot = 0; slot < file.slots.size(); ++slot)
    if (file.slots[slot].record) store.put(slot, *file.slots[slot].record);
  store.set_icon_flag(file.icon_set_flag);   // the data file's flag (0x69D0): the slot save reads it
}

// The same from the card's data file on disk: false with a message when the file cannot be read or `career::decode` refuses it (a wrong size or a wrong checksum).
inline bool feedStoreFromFile(const std::string& path, career::RecordingSaveStore& store, std::string& error) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    error = "cannot read the card file " + path;
    return false;
  }
  const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  // On the heap: the decoded file is 27 KB and the address sanitizer's frames multiply it.
  const auto decoded = std::make_unique<core::Outcome<career::SaveFile>>(career::decode(bytes));
  if (!decoded->ok()) {
    error = "the card file " + path + " does not decode: " + decoded->error;
    return false;
  }
  feedStore(decoded->value, store);
  return true;
}

}  // namespace kamata::menutest
