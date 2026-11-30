#include "oracle_import/oracle_sound_batch.h"

#include <optional>
#include <string>

#include "core/byte_io.h"

namespace kamata::oracle_import {
namespace {

constexpr std::uint32_t kEndWord = 0xFFFFFFFF;

// How many words follow a command's number; nothing for a number the batch does not hold.
std::optional<std::uint32_t> wordsAfter(std::uint32_t number) {
  switch (static_cast<SoundBatchCommandNumber>(number)) {
    case SoundBatchCommandNumber::SelectCore: return 1;
    case SoundBatchCommandNumber::Key: return 2;
    case SoundBatchCommandNumber::Reverb: return 1;
    case SoundBatchCommandNumber::ReverbDepth: return 2;
    case SoundBatchCommandNumber::ReverbVoices: return 2;
    case SoundBatchCommandNumber::StreamTransfer: return 2;
    case SoundBatchCommandNumber::KeyStatus: return 1;
    case SoundBatchCommandNumber::CommonAttributes: return 10;
    case SoundBatchCommandNumber::VoiceAttributes: return 16;
    case SoundBatchCommandNumber::ReverbMode: return 5;
  }
  return std::nullopt;
}

std::string hex(std::uint32_t value) {
  static const char digits[] = "0123456789ABCDEF";
  std::string out = "0x";
  for (int shift = 28; shift >= 0; shift -= 4) out += digits[(value >> shift) & 0xF];
  return out;
}

}  // namespace

core::Outcome<std::vector<SoundBatchCommand>> splitSoundBatch(std::span<const std::uint8_t> sent) {
  using Result = core::Outcome<std::vector<SoundBatchCommand>>;
  std::vector<SoundBatchCommand> commands;
  core::ByteReader in(sent);
  while (true) {
    const std::size_t word = (sent.size() - in.remaining()) / 4;
    const std::uint32_t number = in.u32();
    if (!in.ok()) return Result::failure("a batch with no end word");
    if (number == kEndWord) return Result::success(std::move(commands));
    const auto count = wordsAfter(number);
    if (!count) return Result::failure("the batch command " + hex(number) + " at word " + std::to_string(word) + " is not known");
    SoundBatchCommand command{.number = number, .words = {}};
    for (std::uint32_t i = 0; i < *count; ++i) command.words.push_back(in.u32());
    if (!in.ok()) return Result::failure("the batch command " + hex(number) + " at word " + std::to_string(word) + " runs past the batch");
    commands.push_back(std::move(command));
  }
}

}  // namespace kamata::oracle_import
