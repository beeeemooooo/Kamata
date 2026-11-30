#include "commands/pack_sections_command.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#include "assets/cinematic_character.h"
#include "assets/game_files.h"
#include "assets/r5_pack.h"
#include "command.h"

namespace kamata::tool {

int runPackSections(std::span<const std::string_view> args) {
  if (args.size() != 2) {
    std::fprintf(stderr, "usage: kamatatool pack-sections <disc: CHD or folder> <R5.ALL entry>\n");
    return kExitError;
  }
  const std::string disc(args[0]);
  const auto entry = static_cast<std::uint32_t>(std::strtoul(std::string(args[1]).c_str(), nullptr, 0));
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  const auto pack = game.value->archive().readUnpacked(entry);
  if (!pack.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pack.error.c_str()); return kExitError; }
  const std::span<const std::uint8_t> bytes = pack.value;
  const auto count = assets::r5PackSectionCount(bytes);
  if (!count.ok()) { std::printf("entry %u: %zu bytes, not a pack: %s\n", entry, bytes.size(), count.error.c_str()); return kExitError; }
  std::printf("entry %u: %zu bytes, %u sections\n", entry, bytes.size(), count.value);
  for (std::uint32_t i = 0; i < count.value; ++i) {
    const auto s = assets::r5PackSection(bytes, i);
    if (!s.ok()) { std::printf("%3u  %s\n", i, s.error.c_str()); continue; }
    std::printf("%3u  +0x%06zx  %8zu  ", i, static_cast<std::size_t>(s.value.data() - bytes.data()), s.value.size());
    for (std::size_t b = 0; b < 16 && b < s.value.size(); ++b) std::printf("%02x%s", s.value[b], b % 4 == 3 ? " " : "");
    std::printf("\n");
  }
  // The cinematic reader's pieces, tried one by one on the sections (the bone count the hierarchy's head names is read from section 2's first word).
  const auto sec = [&](std::uint32_t i) { return assets::r5PackSection(bytes, i); };
  // (the figure pack's layout, docs/formats/MENU_FIGURE_PACK.md: sections 2 to 15; the bone count is the hierarchy's first word, bounded before use)
  std::uint32_t bones = 0;
  if (count.value >= 16 && sec(2).ok() && sec(2).value.size() >= 4) {
    const std::span<const std::uint8_t> h = sec(2).value;
    bones = h[0] | h[1] << 8 | h[2] << 16 | static_cast<std::uint32_t>(h[3]) << 24;
  }
  if (bones >= 1 && bones <= 255) {
    const std::span<const std::uint8_t> h = sec(2).value;
    const auto say = [](const char* what, bool ok, const std::string& error) { std::printf("  %-34s %s\n", what, ok ? "read" : ("refused: " + error).c_str()); };
    std::printf("the cinematic's section readers, bones %u:\n", bones);
    if (const auto s = sec(0); s.ok()) { const auto r = assets::readCharacterParts(s.value, bones); say("section 0 as a part set", r.ok(), r.error); if (r.ok()) { std::size_t v = 0; for (const auto& p : r.value) v += p.positions.size(); std::printf("    %zu parts, %zu vertices\n", r.value.size(), v); } const auto hd = assets::readCharacterPartSetHeader(s.value); say("section 0's header", hd.ok(), hd.error); if (hd.ok()) std::printf("    scales %g %g\n", hd.value.positionScale, hd.value.morphScale); }
    { const auto r = assets::readHierarchy(h, bones); say("section 2 as the hierarchy", r.ok(), r.error); }
    for (std::uint32_t i = 3; i <= 4; ++i) { const auto r = assets::readRestOffsets(sec(i).value, bones); say(("section " + std::to_string(i) + " as rest offsets").c_str(), r.ok(), r.error); }
    for (std::uint32_t i = 5; i <= 9; ++i) { const auto r = assets::readRotationTrack(sec(i).value, bones); say(("section " + std::to_string(i) + " as a rotation track").c_str(), r.ok(), r.error); if (r.ok()) std::printf("    %u frames\n", r.value.frames); }
    for (std::uint32_t i = 10; i <= 14; ++i) {
      const std::span<const std::uint8_t> t = sec(i).value;
      const std::uint32_t entries = t.size() >= 2 ? t[0] | t[1] << 8 : 0;
      const auto r = assets::readTranslationTrack(t, entries);
      say(("section " + std::to_string(i) + " as a translation track").c_str(), r.ok(), r.error);
      if (r.ok()) std::printf("    %u entries, %u frames\n", r.value.entries, r.value.frames);
    }
    for (std::uint32_t i : {1u, 15u}) {
      const std::span<const std::uint8_t> t = sec(i).value;
      std::printf("section %u, %zu bytes, first 128:\n", i, t.size());
      for (std::size_t b = 0; b < 128 && b < t.size(); ++b) std::printf("%02x%s", t[b], b % 16 == 15 ? "\n" : b % 4 == 3 ? " " : "");
    }
  }
  const auto character = assets::readCinematicCharacter(bytes);
  std::printf("cinematic character reader: %s\n", character.ok() ? "takes it" : ("refuses: " + character.error).c_str());
  return kExitOk;
}

}  // namespace kamata::tool
