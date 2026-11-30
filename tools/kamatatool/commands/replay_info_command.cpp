#include "commands/replay_info_command.h"

#include <cstdio>
#include <string>

#include "command.h"
#include "core/hash.h"
#include "core/maths_fingerprint.h"
#include "core/replay.h"
#include "core/replay_compat.h"
#include "file_io.h"

namespace kamata::tool {

int runReplayInfo(std::span<const std::string_view> args) {
  if (args.size() != 1) {
    std::fprintf(stderr, "usage: kamatatool replay-info <file.krpl>\n");
    return kExitError;
  }
  const std::string path(args[0]);
  const auto file = readFile(path);
  if (!file.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", file.error.c_str());
    return kExitError;
  }
  const auto decoded = core::decodeReplay(file.value);
  if (!decoded.ok()) {
    std::fprintf(stderr, "kamatatool: %s: %s\n", path.c_str(), decoded.error.c_str());
    return kExitError;
  }

  const core::Replay& replay = decoded.value;
  const core::ReplayHeader& h = replay.header;
  const auto hex = core::toHex16;
  std::printf("ticks            %zu (%u port(s), %u byte record(s), %u byte tick record)\n", replay.tickCount(), unsigned{h.port_count},
              unsigned{h.record_size}, unsigned{h.tick_record_size});
  std::printf("seed             %s\n", hex(h.seed).c_str());
  std::printf("maths hash       %s\n", hex(h.maths_hash).c_str());
  std::printf("disc fingerprint %s\n", h.disc_fingerprint ? hex(h.disc_fingerprint).c_str() : "not recorded");
  std::printf("ELF fingerprint  %s\n", h.elf_fingerprint ? hex(h.elf_fingerprint).c_str() : "not recorded");
  std::printf("settings hash    %s\n", hex(h.settings_hash).c_str());
  std::printf("build            %s\n", h.build_id.empty() ? "(none)" : h.build_id.c_str());
  std::printf("gpu / driver     %s / %s\n", h.gpu_name.empty() ? "(none)" : h.gpu_name.c_str(),
              h.driver_name.empty() ? "(none)" : h.driver_name.c_str());

  // No disc is loaded here, so the disc and ELF fingerprints are not checked.
  const core::RunIdentity now{core::mathsFingerprint(), h.disc_fingerprint, h.elf_fingerprint};
  const auto reasons = core::replayMismatches(h, now);
  if (reasons.empty()) {
    std::printf("this build can reproduce it (disc and ELF tables not checked)\n");
    return kExitOk;
  }
  for (const std::string& reason : reasons) std::printf("cannot reproduce: %s\n", reason.c_str());
  return kExitDiffers;
}

}  // namespace kamata::tool
