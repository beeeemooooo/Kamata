#include "core/replay.h"

#include <algorithm>
#include <limits>
#include <utility>

#include "core/byte_io.h"
#include "core/hash.h"

namespace kamata::core {
namespace {

constexpr std::uint8_t kMagic[4] = {'K', 'R', 'P', 'L'};

std::string validateHeader(const ReplayHeader& h) {
  if (h.port_count == 0) return "port_count is 0";
  if (h.record_size == 0) return "record_size is 0";
  const std::pair<const char*, const std::string*> texts[] = {
      {"build_id", &h.build_id}, {"gpu_name", &h.gpu_name}, {"driver_name", &h.driver_name}};
  for (const auto& [name, text] : texts) {
    if (text->size() > kReplayMaxTextBytes) {
      return std::string(name) + " is " + std::to_string(text->size()) + " bytes, the limit is " +
             std::to_string(kReplayMaxTextBytes);
    }
  }
  if (h.version != kReplayVersion && h.version != kReplayVersionSteps && h.version != kReplayVersionCamera) return "version " + std::to_string(h.version) + " is not one this build writes (3, 4 or 5)";
  if (h.race_start.size() > kReplayMaxBlobBytes) return "race_start is " + std::to_string(h.race_start.size()) + " bytes, the limit is " + std::to_string(kReplayMaxBlobBytes);
  if (h.controls.size() > kReplayMaxBlobBytes) return "controls is " + std::to_string(h.controls.size()) + " bytes, the limit is " + std::to_string(kReplayMaxBlobBytes);
  return {};
}

}  // namespace

Outcome<std::vector<std::uint8_t>> encodeReplay(const Replay& replay) {
  using Result = Outcome<std::vector<std::uint8_t>>;
  const ReplayHeader& h = replay.header;
  if (const std::string bad = validateHeader(h); !bad.empty()) return Result::failure("replay header: " + bad);
  if (replay.inputs.size() % replay.tickBytes() != 0) {
    return Result::failure("replay inputs: " + std::to_string(replay.inputs.size()) +
                           " bytes is not a whole number of ticks of " + std::to_string(replay.tickBytes()));
  }
  if (replay.tickCount() > std::numeric_limits<std::uint32_t>::max()) {
    return Result::failure("replay has " + std::to_string(replay.tickCount()) + " ticks, the limit is 4294967295");
  }

  ByteWriter out;
  out.raw(kMagic);
  out.u32(h.version);
  out.u64(h.seed);
  out.u64(h.maths_hash);
  out.u64(h.disc_fingerprint);
  out.u64(h.elf_fingerprint);
  out.u64(h.settings_hash);
  out.u8(h.port_count);
  out.u16(h.record_size);
  out.u8(h.tick_record_size);
  out.u32(static_cast<std::uint32_t>(replay.tickCount()));
  out.string16(h.build_id);
  out.string16(h.gpu_name);
  out.string16(h.driver_name);
  out.u16(static_cast<std::uint16_t>(h.race_start.size()));
  out.raw(h.race_start);
  out.u16(static_cast<std::uint16_t>(h.controls.size()));
  out.raw(h.controls);
  out.raw(replay.inputs);
  if (!out.ok()) return Result::failure("replay: a text field does not fit the file");
  out.u64(fnv1a64(out.bytes().data(), out.bytes().size()));
  return Result::success(out.release());
}

Outcome<Replay> decodeReplay(std::span<const std::uint8_t> bytes) {
  using Result = Outcome<Replay>;
  constexpr std::size_t kPrefix = sizeof kMagic + sizeof(std::uint32_t);  // magic, version
  if (bytes.size() < kPrefix + sizeof(std::uint64_t)) return Result::failure("replay: file too short");

  // Magic and version first, so a file of another kind or version is named as such rather than as damaged.
  ByteReader prefix(bytes.first(kPrefix));
  const auto magic = prefix.raw(sizeof kMagic);
  if (!prefix.ok() || !std::equal(magic.begin(), magic.end(), kMagic)) return Result::failure("replay: not a replay file (wrong magic)");
  const std::uint32_t version = prefix.u32();
  if (version != kReplayVersion && version != kReplayVersionSteps && version != kReplayVersionCamera) {
    return Result::failure("replay: version " + std::to_string(version) + " is not supported (this build reads versions " + std::to_string(kReplayVersion) + ", " + std::to_string(kReplayVersionSteps) +
                           " and " + std::to_string(kReplayVersionCamera) + ")");
  }

  const std::size_t body = bytes.size() - sizeof(std::uint64_t);
  const std::uint64_t stored = ByteReader(bytes.subspan(body)).u64();
  const std::uint64_t computed = fnv1a64(bytes.data(), body);
  if (stored != computed) {
    return Result::failure("replay: checksum mismatch (stored " + toHex16(stored) + ", computed " + toHex16(computed) +
                           "); the file is damaged or truncated");
  }

  ByteReader in(bytes.first(body).subspan(kPrefix));

  Replay replay;
  ReplayHeader& h = replay.header;
  h.version = version;
  h.seed = in.u64();
  h.maths_hash = in.u64();
  h.disc_fingerprint = in.u64();
  h.elf_fingerprint = in.u64();
  h.settings_hash = in.u64();
  h.port_count = in.u8();
  h.record_size = in.u16();
  h.tick_record_size = in.u8();
  const std::uint32_t ticks = in.u32();
  h.build_id = in.string16();
  h.gpu_name = in.string16();
  h.driver_name = in.string16();
  const auto blob = [&in](std::vector<std::uint8_t>& into) {
    const auto block = in.raw(in.u16());
    into.assign(block.begin(), block.end());
  };
  blob(h.race_start);
  blob(h.controls);
  if (!in.ok()) return Result::failure("replay: header is truncated");
  if (const std::string bad = validateHeader(h); !bad.empty()) return Result::failure("replay header: " + bad);

  const std::size_t expected = static_cast<std::size_t>(ticks) * replay.tickBytes();
  if (in.remaining() != expected) {
    return Result::failure("replay: header promises " + std::to_string(ticks) + " ticks (" + std::to_string(expected) +
                           " bytes) but " + std::to_string(in.remaining()) + " bytes follow");
  }
  const auto inputs = in.raw(expected);
  replay.inputs.assign(inputs.begin(), inputs.end());
  return Result::success(std::move(replay));
}

}  // namespace kamata::core
