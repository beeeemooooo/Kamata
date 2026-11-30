#pragma once
// Little-endian field-by-field serialisation for Kamata's own file formats
// (docs/formats). Nothing here touches a file: callers hold the bytes.
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace kamata::core {

// One little-endian word of `bytes` at `at`: the one way the lifters and the readers of a pool of bytes read a number out of a buffer. The unchecked pair has the caller's check as its precondition (`at + 4 <= size`,
// `at + 8 <= size`); the checked one says whether the word was there.
inline std::uint32_t readLe32(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

inline std::uint64_t readLe64(std::span<const std::uint8_t> bytes, std::size_t at) {
  return static_cast<std::uint64_t>(readLe32(bytes, at)) | static_cast<std::uint64_t>(readLe32(bytes, at + 4)) << 32;
}

inline bool readLe32(std::span<const std::uint8_t> bytes, std::size_t at, std::uint32_t& out) {
  if (at > bytes.size() || bytes.size() - at < 4) return false;
  out = readLe32(bytes, at);
  return true;
}

class ByteWriter {
 public:
  void u8(std::uint8_t v) { bytes_.push_back(v); }
  void u16(std::uint16_t v) { put(v, 2); }
  void u32(std::uint32_t v) { put(v, 4); }
  void u64(std::uint64_t v) { put(v, 8); }
  void raw(std::span<const std::uint8_t> data) { bytes_.insert(bytes_.end(), data.begin(), data.end()); }
  // u16 length, then the characters. A string over 65535 bytes is not written and ok() turns false.
  void string16(const std::string& s) {
    if (s.size() > 0xFFFF) {
      ok_ = false;
      return;
    }
    u16(static_cast<std::uint16_t>(s.size()));
    bytes_.insert(bytes_.end(), s.begin(), s.end());
  }

  bool ok() const { return ok_; }

  const std::vector<std::uint8_t>& bytes() const { return bytes_; }
  std::vector<std::uint8_t> release() { return std::move(bytes_); }

 private:
  void put(std::uint64_t v, int count) {
    for (int i = 0; i < count; ++i) bytes_.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
  }
  std::vector<std::uint8_t> bytes_;
  bool ok_ = true;
};

// Reads in the order the writer wrote. The first read past the end sets the
// failure flag and every later read returns zero, so a parser reads a whole
// record and checks ok() once.
class ByteReader {
 public:
  explicit ByteReader(std::span<const std::uint8_t> data) : data_(data) {}

  std::uint8_t u8() { return static_cast<std::uint8_t>(take(1)); }
  std::uint16_t u16() { return static_cast<std::uint16_t>(take(2)); }
  std::uint32_t u32() { return static_cast<std::uint32_t>(take(4)); }
  std::uint64_t u64() { return take(8); }
  std::span<const std::uint8_t> raw(std::size_t count) {
    if (!has(count)) return {};
    const auto out = data_.subspan(pos_, count);
    pos_ += count;
    return out;
  }
  std::string string16() {
    const std::size_t length = u16();
    const auto chars = raw(length);
    return std::string(chars.begin(), chars.end());
  }

  bool ok() const { return ok_; }
  std::size_t remaining() const { return data_.size() - pos_; }

 private:
  bool has(std::size_t count) {
    if (ok_ && data_.size() - pos_ >= count) return true;
    ok_ = false;
    return false;
  }
  std::uint64_t take(int count) {
    if (!has(static_cast<std::size_t>(count))) return 0;
    std::uint64_t v = 0;
    for (int i = 0; i < count; ++i) v |= static_cast<std::uint64_t>(data_[pos_ + i]) << (8 * i);
    pos_ += static_cast<std::size_t>(count);
    return v;
  }

  std::span<const std::uint8_t> data_;
  std::size_t pos_ = 0;
  bool ok_ = true;
};

}  // namespace kamata::core
