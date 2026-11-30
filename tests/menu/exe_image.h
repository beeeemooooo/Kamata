#pragma once
// The user's executable as a read-only memory image, for the menus' test module only: the tables the game keeps in its program file (the gauge's steps, the font's advances) are read from it by address, and handed
// to the kit through the same interfaces production will fill from its own readers. Found by KAMATA_MENU_EXE, else KAMATA_DISC_FOLDER/SLUS_200.02; absent, a row that needs it is skipped (exit 77).
#include <cstdint>
#include <string>
#include <vector>

#include "career/new_record.h"
#include "ui/menu/kit/ext/exe_tables.h"

namespace kamata::menutest {

class ExeImage final : public ui::menu::kit::ext::exe::ExeReader {
 public:
  // The kit's reader of the image by address (kit/ext/exe_tables.h).
  std::uint8_t byte(std::uint32_t address) const override { return u8(address); }
  std::uint16_t half(std::uint32_t address) const override { return u16(address); }
  std::uint32_t word(std::uint32_t address) const override { return u32(address); }
  float real(std::uint32_t address) const override { return f32(address); }

  // False with a message when the file cannot be read as the game's 32-bit little-endian ELF.
  bool open(const std::string& path, std::string& error);

  // The path from the environment, or empty.
  static std::string pathFromEnvironment();

  bool readable(std::uint32_t address, std::uint32_t length) const;
  std::uint8_t u8(std::uint32_t address) const;
  std::uint16_t u16(std::uint32_t address) const;
  std::uint32_t u32(std::uint32_t address) const;
  float f32(std::uint32_t address) const;

  // How many reads asked for an address the image does not hold (each returned zero): a run that made any is not a valid run.
  int misses() const { return misses_; }

  // The file's bytes as read, for the cross-check of the product's readers against this module's (tests/menu_labels_crosscheck_test.cpp; `assets::ExecutableImage::parse`).
  const std::vector<std::uint8_t>& file() const { return data_; }

 private:
  struct Segment {
    std::uint32_t address = 0;
    std::uint32_t fileSize = 0;
    std::size_t offset = 0;
  };
  const std::uint8_t* at(std::uint32_t address, std::uint32_t length) const;

  std::vector<std::uint8_t> data_;
  std::vector<Segment> segments_;
  mutable int misses_ = 0;
};

// The new record's defaults (one template a difficulty) from the executable: the initialiser `0x27A3E8` is run on a private RAM with the difficulty byte preset, so the tables it copies, the constants built from
// immediates in its code and its fixed stores all come from the user's file (docs/status/k8/requests/k3-record-defaults.md). False with a message when the code does something the interpreter does not know.
bool readRecordDefaults(const ExeImage& exe, career::RecordDefaults& out, std::string& error);

// One run of the initialiser over the slot `previous` (whatever bytes the RAM held; byte 0x1D is set to `difficulty` first, as New Entry does): the slot after it, and which bytes the code stored. The independent
// oracle of the production port `career::initialise_slot` (docs/status/k8/c3.md).
bool runRecordInitialiser(const ExeImage& exe, const std::array<std::uint8_t, career::kSlotSize>& previous, int difficulty, std::array<std::uint8_t, career::kSlotSize>& slot,
                          std::array<std::uint8_t, career::kSlotSize>& written, std::string& error);

// The labels a function builds on its stack from constants in its code (the kit's `inlineLabel(function, slot)`): the function's straight-line prefix is executed and the bytes it stored are split into the maximal
// runs of nonzero bytes in ascending address order; slot `s` (from 1) is the s-th run. This reads the game's own strings from the executable whatever the stride between the labels is (8, 9 and 12 bytes apart
// exist); the text of a slot beyond the runs is empty. The harness compares each label drawn with what the oracle read, so a function the rule does not fit fails loudly.
std::vector<std::string> readInlineLabels(const ExeImage& exe, std::uint32_t function);
// The stack address where each of those runs starts, in the same order (K8 U4): what two drawn labels' stack addresses differ by.
std::vector<std::uint32_t> readInlineLabelOffsets(const ExeImage& exe, std::uint32_t function);

// The texts a piece of code builds in the game's shared text buffer (`0x1E2F550`) from constants, byte or word stores of immediates (the card screens' messages): the straight-line code from `entry` (the address after
// a call, the point where the stores begin) is executed and the bytes it stored in the buffer are split into runs of nonzero bytes, as `readInlineLabels` does for the stack. Slot `s` (from 1) is the s-th run.
// The kit names such a text `inlineLabel(entry, 0x80 + s)` (the 0x80 marks the buffer's kind).
std::vector<std::string> readBufferLabels(const ExeImage& exe, std::uint32_t entry);

// The screens' tables read from the executable by address (the test module's stand-in for the assets lane's reader; request docs/status/k8/requests/u1a-names-tables.md).
ui::menu::kit::ext::exe::ExeTables readExeTables(const ExeImage& exe);

}  // namespace kamata::menutest
