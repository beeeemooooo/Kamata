#include "host/career_file.h"

#include <algorithm>
#include <string>

#include "career/codec.h"
#include "career/save_file.h"
#include "core/byte_io.h"
#include "core/hash.h"

namespace kamata::host {
namespace {

constexpr std::uint8_t kMagic[4] = {'K', 'C', 'A', 'R'};
constexpr std::size_t kPrefix = 4 + 4 + 8;  // magic, version, sum

}  // namespace

std::vector<std::uint8_t> encodeCareerFile(const Careers& careers) {
  core::ByteWriter body;
  body.u8(static_cast<std::uint8_t>(career::kSlotCount));
  body.u8(careers.icon_set_flag);
  for (const auto& slot : careers.slots) {
    body.u8(slot ? 1 : 0);
    if (slot) body.raw(career::encode_record(*slot));
  }
  const auto& payload = body.bytes();
  core::ByteWriter out;
  out.raw(std::span<const std::uint8_t>(kMagic, 4));
  out.u32(kCareerFileVersion);
  out.u64(core::fnv1a64(payload.data(), payload.size()));
  out.raw(payload);
  return out.release();
}

core::Outcome<Careers> decodeCareerFile(const std::vector<std::uint8_t>& bytes) {
  using Result = core::Outcome<Careers>;
  if (bytes.size() < kPrefix + 1) return Result::failure("career file is too short");
  if (!std::equal(kMagic, kMagic + 4, bytes.begin())) return Result::failure("career file has the wrong magic");
  core::ByteReader head(std::span<const std::uint8_t>(bytes).subspan(4, 12));
  const std::uint32_t version = head.u32();
  const std::uint64_t sum = head.u64();
  if (version != kCareerFileVersion) return Result::failure("career file version " + std::to_string(version) + " is not known");
  const std::span<const std::uint8_t> payload = std::span<const std::uint8_t>(bytes).subspan(kPrefix);
  if (core::fnv1a64(payload.data(), payload.size()) != sum) return Result::failure("career file checksum differs");

  core::ByteReader in(payload);
  if (in.u8() != career::kSlotCount) return Result::failure("career file has a different slot count");
  Careers out;
  out.icon_set_flag = in.u8();
  for (auto& slot : out.slots) {
    const std::uint8_t present = in.u8();
    if (present > 1) return Result::failure("career file has a bad presence flag");
    if (present == 0) continue;
    const auto slot_bytes = in.raw(career::kSlotSize);
    if (!in.ok() || slot_bytes.size() != career::kSlotSize) return Result::failure("career file is cut short");
    career::Record record = career::decode_record(slot_bytes);
    if (record.name_long[0] == 0) return Result::failure("career file has a used entry with no name");
    slot = record;
  }
  if (!in.ok() || in.remaining() != 0) return Result::failure("career file has the wrong length");
  return Result::success(std::move(out));
}

core::Outcome<Careers> importGameSave(const std::vector<std::uint8_t>& gameFile) {
  const auto decoded = career::decode(gameFile);
  if (!decoded.ok()) return core::Outcome<Careers>::failure(decoded.error);
  Careers out;
  out.icon_set_flag = decoded.value.icon_set_flag;
  for (std::size_t n = 0; n < career::kSlotCount; ++n) out.slots[n] = decoded.value.slots[n].record;
  return core::Outcome<Careers>::success(std::move(out));
}

core::Outcome<std::vector<std::uint8_t>> exportGameSave(const Careers& careers) {
  career::SaveFile file;
  file.icon_set_flag = careers.icon_set_flag;
  bool any = false;
  for (std::size_t n = 0; n < career::kSlotCount; ++n) {
    file.slots[n].record = careers.slots[n];
    any = any || careers.slots[n].has_value();
  }
  if (!any) return core::Outcome<std::vector<std::uint8_t>>::failure("no career to export: the game's empty file is not written");
  return career::encode(file);
}

}  // namespace kamata::host
