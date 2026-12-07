#pragma once
// The replay file (docs/formats/REPLAY.md, plan 7.1): everything needed to
// play a run again to the same hashes, as bytes. No file I/O here; the caller
// reads and writes the buffer.
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "core/outcome.h"

namespace kamata::core {

constexpr std::uint32_t kReplayVersion = 3;
// Version 4 (K8 race volumes): the same layout, and a file may hold the options' volume steps (a 71-word race_start block, a 4-byte tick record: REPLAY.md 2.1, 2.4). A recorder writes 3 unless the file needs them,
// so every race at the default volumes is byte for byte what it was; the reader takes both.
constexpr std::uint32_t kReplayVersionSteps = 4;
// Version 5 (the extra chase camera, 2026-12-07): the same layout, and the race_start block may have a 72nd word, the race's camera options (REPLAY.md 2.6). A recorder writes it only for a race that has one, so every
// other race is the file it was; the reader takes 3, 4 and 5.
constexpr std::uint32_t kReplayVersionCamera = 5;
constexpr std::size_t kReplayMaxTextBytes = 256;  // build id, GPU and driver names
constexpr std::size_t kReplayMaxBlobBytes = 4096;  // the race's start words, the players' control setups

// What identifies the run besides its inputs. A fingerprint of 0 means "not
// recorded" (the disc and ELF fingerprints have no producer before K2).
struct ReplayHeader {
  std::uint32_t version = kReplayVersion;   // 3, 4 (`kReplayVersionSteps`) or 5 (`kReplayVersionCamera`); `encodeReplay` refuses another
  std::uint64_t seed = 0;
  std::uint64_t maths_hash = 0;         // mathsFingerprint() of the build that recorded it
  std::uint64_t disc_fingerprint = 0;
  std::uint64_t elf_fingerprint = 0;
  std::uint64_t settings_hash = 0;      // settings that change the run
  std::uint8_t port_count = 1;          // pads per tick
  std::uint16_t record_size = 1;        // bytes of one pad record
  std::uint8_t tick_record_size = 0;          // bytes of a tick's own record, before its pad records: what belongs to the tick and not to a port (the pad driver's race: the pause menu's choice)
  std::string build_id;                 // source revision of the recording build
  std::string gpu_name;                 // informational, never compared
  std::string driver_name;              // informational, never compared
  // Two blocks the run's composer defines (docs/formats/REPLAY.md 2.1 and 2.3) and the file only moves: how the race started (the menu's words, the seed, the
  // intro's length, the frame word's start) and the players' control setups. Either may be empty (a replay of a run that needs none).
  std::vector<std::uint8_t> race_start;
  std::vector<std::uint8_t> controls;
};

struct Replay {
  ReplayHeader header;
  // Per tick, tick-major: the tick's own record (`tick_record_size` bytes), then one record per port. The layout of a record is the
  // simulation's business (defined in K1); the file only moves the bytes.
  std::vector<std::uint8_t> inputs;

  std::size_t tickBytes() const { return std::size_t{header.tick_record_size} + std::size_t{header.port_count} * header.record_size; }
  std::size_t tickCount() const { return tickBytes() == 0 ? 0 : inputs.size() / tickBytes(); }
  // The record of one port at one tick. Both indices must be in range.
  std::span<const std::uint8_t> record(std::size_t tick, std::size_t port) const {
    return std::span<const std::uint8_t>(inputs).subspan(tick * tickBytes() + header.tick_record_size + port * header.record_size,
                                                         header.record_size);
  }
  // The tick's own record (`tick_record_size` bytes; empty when the header has none). `tick` must be in range.
  std::span<const std::uint8_t> tickRecord(std::size_t tick) const { return std::span<const std::uint8_t>(inputs).subspan(tick * tickBytes(), header.tick_record_size); }
};

// Serialise. Fails (with the reason) when the header or the input size is not valid.
Outcome<std::vector<std::uint8_t>> encodeReplay(const Replay& replay);

// Parse. Refuses a wrong magic, a version other than 3, 4 and 5, a
// truncated or overlong file, bad sizes and a failed checksum. Never guesses.
Outcome<Replay> decodeReplay(std::span<const std::uint8_t> bytes);

}  // namespace kamata::core
