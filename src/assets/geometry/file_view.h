#pragma once
// One R5.ALL entry as the model decoders read it: its bytes and the form its pointer words are in. A course or a car model is a
// file of structures that point at each other by words that are offsets from the start of the structure holding them
// (docs/formats/COURSE_MODEL.md, CAR_MODEL.md); the loader of the original adds the address it mapped the file at to each of them.
// The decoders read both forms, so a file straight from the disc and the same file as the loader left it give the same geometry.
//
// A FileView is immutable and may be read from many threads. FileReader is the reading end: bounds-checked reads with one failure
// flag, so a parser reads a whole record and asks `ok()` once.
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace kamata::assets::geometry {

enum class PointerForm {
  Offset,     // the file as the disc stores it: a pointer word is an offset from the start of its structure
  Relocated,  // the file as the loader left it: a pointer word is the address of its target
};

class FileView {
 public:
  // A file as stored on the disc.
  static FileView stored(std::span<const std::uint8_t> bytes) { return FileView(bytes, PointerForm::Offset, 0); }
  // A file the loader mapped at `runtimeBase` and relocated.
  static FileView relocated(std::span<const std::uint8_t> bytes, std::uint32_t runtimeBase) {
    return FileView(bytes, PointerForm::Relocated, runtimeBase);
  }

  std::span<const std::uint8_t> bytes() const { return bytes_; }
  std::size_t size() const { return bytes_.size(); }

  // The file offset a pointer word names. `word` is the pointer as read from the file; `structureAt` is the file offset of the
  // structure the word is relative to (its base). Returns false when the word does not name a place inside the file.
  bool resolve(std::uint32_t word, std::size_t structureAt, std::size_t& offset) const;

 private:
  FileView(std::span<const std::uint8_t> bytes, PointerForm form, std::uint32_t runtimeBase)
      : bytes_(bytes), form_(form), runtimeBase_(runtimeBase) {}

  std::span<const std::uint8_t> bytes_;
  PointerForm form_;
  std::uint32_t runtimeBase_;
};

class FileReader {
 public:
  explicit FileReader(FileView view) : view_(view) {}

  std::uint8_t u8(std::size_t at) { return static_cast<std::uint8_t>(take(at, 1)); }
  std::uint16_t u16(std::size_t at) { return static_cast<std::uint16_t>(take(at, 2)); }
  std::int16_t s16(std::size_t at) { return static_cast<std::int16_t>(take(at, 2)); }
  std::uint32_t u32(std::size_t at) { return static_cast<std::uint32_t>(take(at, 4)); }
  std::uint64_t u64(std::size_t at) { return take(at, 8); }
  float f32(std::size_t at);

  // `count` bytes at `at`; empty, and the reader failed, when they are not all inside the file.
  std::span<const std::uint8_t> bytes(std::size_t at, std::size_t count);

  // The file offset of the pointer word at `at`, relative to the structure at `structureAt`; 0 and a failure when it names a
  // place outside the file.
  std::size_t pointer(std::size_t at, std::size_t structureAt);

  bool ok() const { return error_.empty(); }
  const std::string& error() const { return error_; }
  // Marks the read failed with a message of the caller's (a structural check that is not a bounds check).
  void fail(std::string message);

 private:
  std::uint64_t take(std::size_t at, std::size_t count);

  FileView view_;  // a copy: a span and two words
  std::string error_;
};

}  // namespace kamata::assets::geometry
