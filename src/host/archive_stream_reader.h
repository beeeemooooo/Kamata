#pragma once
// The music streams' reader (docs/behaviour/audio-host.md 3, audio/stream_source.h): the archive entries of the user's disc by byte range, read as the mixer's stream feeds need them. It opens a game of its
// own, which the loader makes on its own thread (`prepare`: a CHD's map and index are not paid inside a tick; a first read opens it as a fallback), and keeps it: a `GameFiles` is not safe to share, so no
// loader's or other mixer's game is used, and every sound has a reader of its own.
// Used on the rendering thread only, one caller at a time (the contract of `audio::StreamEntryReader`). A read that fails is said once on standard error; the feed's slot ends and is silent.
// Ours; nothing of the recompilation's or of any emulator's.
#include <cstdint>
#include <span>
#include <string>

#include "assets/game_files.h"
#include "audio/stream_source.h"

namespace kamata::host {

class ArchiveStreamReader final : public audio::StreamEntryReader {
 public:
  explicit ArchiveStreamReader(assets::GameSource source);

  // Opens the game now (on the caller's thread). A disc that does not open is said once here; later reads then fail without a second message.
  void prepare();
  // Whether a failure was said on standard error (it is said once, whatever failed first).
  bool hasSaid() const { return said_; }

  // The entry's stored size. An entry outside the table and a compressed one are refused (a range of it is not a range of the entry, and no music stream is compressed) with a plain failure: nothing is said.
  core::Outcome<std::uint64_t> size(std::uint32_t entry) override;
  core::Status read(std::uint32_t entry, std::uint64_t offset, std::span<std::uint8_t> out) override;

 private:
  core::Status open();
  core::Status said(core::Status failed);   // `failed`, after saying its reason once

  assets::GameSource source_;
  std::unique_ptr<assets::GameFiles> game_;
  core::Status openResult_ = core::done();
  bool opened_ = false;   // `open` ran (its result is kept, so a disc that failed to open is not tried at every start)
  bool said_ = false;
};

}  // namespace kamata::host
