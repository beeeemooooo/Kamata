#include "oracle_import/oracle_tree.h"

#include <cstring>
#include <string>

#include "core/byte_io.h"
#include "core/hash.h"

namespace kamata::oracle_import {
namespace {

constexpr std::size_t kHeaderBytes = 16;
constexpr std::size_t kTrailerBytes = 8;
constexpr std::uint32_t kVersion = 2;  // 2: an exit is the root's return to its caller (docs/formats/ORACLE_TREE.md)
constexpr std::uint32_t kRamBytes = 0x2000000u;
constexpr std::uint32_t kScratchBytes = 0x4000u;

// u32 run count, then runs of u32 offset, u32 length, bytes; written over `image`.
bool applyDelta(core::ByteReader& in, std::vector<std::uint8_t>& image, const char* what, std::string& error) {
  const std::uint32_t runs = in.u32();
  for (std::uint32_t i = 0; i < runs && in.ok(); ++i) {
    const std::uint32_t offset = in.u32();
    const std::uint32_t length = in.u32();
    if (offset > image.size() || length > image.size() - offset) {
      error = std::string(what) + " delta runs past the image";
      return false;
    }
    const auto bytes = in.raw(length);
    if (!in.ok()) break;
    std::memcpy(image.data() + offset, bytes.data(), length);
  }
  if (!in.ok()) error = std::string(what) + " delta is truncated";
  return in.ok();
}

}  // namespace

core::Outcome<TreeReader> TreeReader::open(std::span<const std::uint8_t> file) {
  using Out = core::Outcome<TreeReader>;
  if (file.size() < kHeaderBytes + kTrailerBytes) return Out::failure("tree snapshot file is too short");
  core::ByteReader header(file.first(kHeaderBytes));
  const auto magic = header.raw(4);
  if (std::memcmp(magic.data(), "KOTR", 4) != 0) return Out::failure("tree snapshot file: bad magic");
  if (header.u32() != kVersion) return Out::failure("tree snapshot file: unknown version");
  if (header.u32() != kRamBytes || header.u32() != kScratchBytes) return Out::failure("tree snapshot file: unexpected sizes");

  const auto payload = file.first(file.size() - kTrailerBytes);
  core::ByteReader trailer(file.last(kTrailerBytes));
  if (core::fnv1a64(payload.data(), payload.size()) != trailer.u64())
    return Out::failure("tree snapshot file: the trailer hash does not match the bytes");

  TreeReader reader;
  reader.body_ = payload.subspan(kHeaderBytes);
  reader.ram_.assign(kRamBytes, 0);
  reader.scratch_.assign(kScratchBytes, 0);
  return Out::success(std::move(reader));
}

bool TreeReader::next(TreeRecord& out) {
  if (!error_.empty() || pos_ >= body_.size()) return false;
  core::ByteReader in(body_.subspan(pos_));
  const std::size_t before = in.remaining();
  const std::uint32_t kind = in.u32();
  out = TreeRecord{};
  out.tick = in.u32();
  out.counter = in.u32();
  if (!in.ok() || kind > 1) {
    error_ = "tree snapshot record header is bad";
    return false;
  }
  out.kind = static_cast<TreeRecordKind>(kind);
  if (out.kind == TreeRecordKind::Entry) {
    out.registers = in.raw(kTreeRegisterImageBytes);
    if (!in.ok()) {
      error_ = "tree snapshot entry is truncated in the register image";
      return false;
    }
  }
  if (!applyDelta(in, ram_, "RAM", error_) || !applyDelta(in, scratch_, "scratchpad", error_)) return false;
  if (out.kind == TreeRecordKind::Exit) {
    const std::uint32_t count = in.u32();
    for (std::uint32_t i = 0; i < count && in.ok(); ++i) {
      TreeEvent e;
      e.rule = in.u32();
      e.site = in.u64();
      e.lanes = in.u32();
      out.events.push_back(e);
    }
    if (!in.ok()) {
      error_ = "tree snapshot exit is truncated in the event list";
      return false;
    }
  }
  pos_ += before - in.remaining();
  return true;
}

}  // namespace kamata::oracle_import
