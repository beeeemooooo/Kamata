#include "assets/executable_image.h"

#include <algorithm>
#include <string>
#include <utility>

#include "core/byte_io.h"
#include "core/float_bits.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kHeaderBytes = 52, kProgramHeaderBytes = 32;
constexpr std::uint8_t kClass32 = 1, kLittleEndian = 1;
constexpr std::uint16_t kMachineMips = 8;
constexpr std::uint32_t kLoadSegment = 1;
constexpr std::uint16_t kTypeExecutable = 2;
constexpr std::size_t kMostProgramHeaders = 64;  // a game executable has one or two; the bound only keeps a damaged count from being read as a table

std::string hex(std::uint32_t value) { return "0x" + core::toHexNumber(value); }

}  // namespace

core::Outcome<ExecutableImage> ExecutableImage::parse(std::vector<std::uint8_t> file) {
  using Result = core::Outcome<ExecutableImage>;
  if (file.size() < kHeaderBytes) return Result::failure("executable: " + std::to_string(file.size()) + " bytes, less than an ELF header");
  core::ByteReader header(file);
  const std::span<const std::uint8_t> magic = header.raw(4);
  if (magic.size() != 4 || magic[0] != 0x7F || magic[1] != 'E' || magic[2] != 'L' || magic[3] != 'F') return Result::failure("executable: not an ELF file");
  const std::uint8_t elfClass = header.u8(), endianness = header.u8();
  if (elfClass != kClass32 || endianness != kLittleEndian) return Result::failure("executable: not a 32-bit little-endian ELF file");
  header.raw(10);                            // the rest of e_ident
  const std::uint16_t fileType = header.u16();
  if (fileType != kTypeExecutable) return Result::failure("executable: ELF type " + std::to_string(fileType) + ", not an executable (2)");
  const std::uint16_t machine = header.u16();
  if (machine != kMachineMips) return Result::failure("executable: machine " + std::to_string(machine) + ", not MIPS (8)");
  header.u32();                              // e_version
  header.u32();                              // e_entry
  const std::uint32_t tableAt = header.u32();
  header.raw(4 + 4 + 2);                     // e_shoff, e_flags, e_ehsize
  const std::uint16_t entryBytes = header.u16(), entryCount = header.u16();
  if (entryBytes != kProgramHeaderBytes) return Result::failure("executable: program headers of " + std::to_string(entryBytes) + " bytes, not 32");
  if (entryCount > kMostProgramHeaders) return Result::failure("executable: " + std::to_string(entryCount) + " program headers");
  if (tableAt > file.size() || std::uint64_t{kProgramHeaderBytes} * entryCount > file.size() - tableAt) {
    return Result::failure("executable: the program headers lie past the end of the file");
  }

  ExecutableImage image;
  core::ByteReader headers(std::span<const std::uint8_t>(file).subspan(tableAt, std::size_t{kProgramHeaderBytes} * entryCount));
  for (std::uint32_t i = 0; i < entryCount; ++i) {
    const std::uint32_t type = headers.u32(), offset = headers.u32(), address = headers.u32();
    headers.u32();  // p_paddr
    const std::uint32_t fileBytes = headers.u32(), memoryBytes = headers.u32();
    headers.raw(kProgramHeaderBytes - 24);  // p_flags, p_align
    if (type != kLoadSegment || fileBytes == 0) continue;
    if (fileBytes > memoryBytes) return Result::failure("executable: segment " + std::to_string(i) + " (" + hex(address) + ") holds more bytes in the file than it maps");
    if (offset > file.size() || fileBytes > file.size() - offset) {
      return Result::failure("executable: segment " + std::to_string(i) + " (" + hex(address) + ") reaches past the end of the file");
    }
    if (memoryBytes > 0xFFFFFFFFu - address) return Result::failure("executable: segment " + std::to_string(i) + " (" + hex(address) + ") wraps the address space");
    image.segments_.push_back({address, offset, fileBytes, memoryBytes});
  }
  if (image.segments_.empty()) return Result::failure("executable: no loadable segment holds bytes of the file");
  std::sort(image.segments_.begin(), image.segments_.end(), [](const Segment& a, const Segment& b) { return a.address < b.address; });
  for (std::size_t i = 1; i < image.segments_.size(); ++i) {
    const Segment& before = image.segments_[i - 1];
    if (image.segments_[i].address < before.address + before.memoryBytes) {
      return Result::failure("executable: the segments at " + hex(before.address) + " and " + hex(image.segments_[i].address) + " overlap");
    }
  }
  image.file_ = std::move(file);
  return Result::success(std::move(image));
}

std::span<const std::uint8_t> ExecutableImage::bytesAt(std::uint32_t address, std::uint32_t bytes) const {
  for (const Segment& segment : segments_) {
    if (address < segment.address) return {};
    const std::uint32_t inside = address - segment.address;
    if (inside < segment.fileBytes) {
      if (bytes > segment.fileBytes - inside) return {};
      return std::span<const std::uint8_t>(file_).subspan(segment.fileOffset + inside, bytes);
    }
  }
  return {};
}

std::uint32_t ImageReader::take(std::uint32_t address, std::uint32_t bytes) {
  if (failed_) return 0;
  const std::span<const std::uint8_t> source = image_.bytesAt(address, bytes);
  if (source.size() != bytes) {
    failed_ = true;
    failedAddress_ = address;
    failedBytes_ = bytes;
    return 0;
  }
  std::uint32_t value = 0;
  for (std::uint32_t i = 0; i < bytes; ++i) value |= static_cast<std::uint32_t>(source[i]) << (8 * i);
  return value;
}

float ImageReader::f32(std::uint32_t address) { return core::bitsToFloat(take(address, 4)); }

core::Vec4 ImageReader::vec4(std::uint32_t address) { return {f32(address), f32(address + 4), f32(address + 8), f32(address + 12)}; }

core::Status ImageReader::status() const {
  if (!failed_) return core::done();
  return core::failed("executable: a read of " + std::to_string(failedBytes_) + " bytes at " + hex(failedAddress_) + " is not in the bytes the file holds");
}

}  // namespace kamata::assets
