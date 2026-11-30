#include "assets/geometry/file_view.h"

#include <bit>
#include <cstdio>
#include <utility>

namespace kamata::assets::geometry {

bool FileView::resolve(std::uint32_t word, std::size_t structureAt, std::size_t& offset) const {
  std::size_t target = 0;
  if (form_ == PointerForm::Offset) {
    target = structureAt + word;
  } else {
    if (word < runtimeBase_) return false;
    target = word - runtimeBase_;
  }
  if (target >= bytes_.size()) return false;
  offset = target;
  return true;
}

void FileReader::fail(std::string message) {
  if (error_.empty()) error_ = std::move(message);
}

std::uint64_t FileReader::take(std::size_t at, std::size_t count) {
  const auto data = view_.bytes();
  if (!error_.empty()) return 0;
  if (at > data.size() || data.size() - at < count) {
    char text[96];
    std::snprintf(text, sizeof text, "read of %zu bytes at offset 0x%zX is outside the file (%zu bytes)", count, at, data.size());
    error_ = text;
    return 0;
  }
  std::uint64_t value = 0;
  for (std::size_t i = 0; i < count; ++i) value |= static_cast<std::uint64_t>(data[at + i]) << (8 * i);
  return value;
}

float FileReader::f32(std::size_t at) { return std::bit_cast<float>(static_cast<std::uint32_t>(take(at, 4))); }

std::span<const std::uint8_t> FileReader::bytes(std::size_t at, std::size_t count) {
  const auto data = view_.bytes();
  if (!error_.empty()) return {};
  if (at > data.size() || data.size() - at < count) {
    char text[96];
    std::snprintf(text, sizeof text, "range of %zu bytes at offset 0x%zX is outside the file (%zu bytes)", count, at, data.size());
    error_ = text;
    return {};
  }
  return data.subspan(at, count);
}

std::size_t FileReader::pointer(std::size_t at, std::size_t structureAt) {
  const std::uint32_t word = u32(at);
  if (!error_.empty()) return 0;
  std::size_t offset = 0;
  if (!view_.resolve(word, structureAt, offset)) {
    char text[112];
    std::snprintf(text, sizeof text, "pointer 0x%X at offset 0x%zX (relative to 0x%zX) names a place outside the file", word, at, structureAt);
    error_ = text;
    return 0;
  }
  return offset;
}

}  // namespace kamata::assets::geometry
