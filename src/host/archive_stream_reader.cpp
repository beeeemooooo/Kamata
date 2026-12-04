#include "host/archive_stream_reader.h"

#include <cstdio>
#include <string>
#include <utility>

namespace kamata::host {

ArchiveStreamReader::ArchiveStreamReader(assets::GameSource source) : source_(std::move(source)) {}

core::Status ArchiveStreamReader::open() {
  if (opened_) return openResult_;
  opened_ = true;
  auto game = assets::GameFiles::open(source_.disc, source_.mods);
  if (!game.ok()) {
    openResult_ = core::failed("the disc did not open: " + game.error);
    return openResult_;
  }
  game_ = std::move(game.value);
  return openResult_;
}

void ArchiveStreamReader::prepare() {
  if (const core::Status opened = open(); !opened.ok()) said(opened);
}

core::Status ArchiveStreamReader::said(core::Status failed) {
  if (!said_) std::fprintf(stderr, "sound: a music stream cannot be read from the disc (%s); the music stays silent\n", failed.error.c_str());
  said_ = true;
  return failed;
}

core::Outcome<std::uint64_t> ArchiveStreamReader::size(std::uint32_t entry) {
  using Result = core::Outcome<std::uint64_t>;
  if (const core::Status opened = open(); !opened.ok()) return Result::failure(said(opened).error);
  // An entry outside the table or a compressed one is not a disc failure: the caller is refused, nothing is said (and a real read failure later is still reported).
  const auto found = game_->archive().entry(entry);
  if (!found.ok()) return Result::failure(found.error);
  if (found.value.compressed()) return Result::failure("entry " + std::to_string(entry) + " is compressed");
  return Result::success(found.value.storedBytes);
}

core::Status ArchiveStreamReader::read(std::uint32_t entry, std::uint64_t offset, std::span<std::uint8_t> out) {
  if (const core::Status opened = open(); !opened.ok()) return said(opened);
  const core::Status read = game_->archive().readRange(entry, static_cast<std::uint32_t>(offset), out);
  return read.ok() ? read : said(read);
}

}  // namespace kamata::host
