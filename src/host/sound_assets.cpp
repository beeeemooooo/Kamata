#include "host/sound_assets.h"

#include <string>
#include <utility>

#include "assets/r5_pack.h"
#include "assets/sound/sound_bank.h"

namespace kamata::host {

void CachedStreams::add(std::uint32_t key, std::vector<std::uint8_t> bytes) { entries_[key] = std::make_shared<const std::vector<std::uint8_t>>(std::move(bytes)); }

std::unique_ptr<audio::StreamFeed> CachedStreams::open(std::uint32_t key, std::uint32_t channels) const {
  const auto found = entries_.find(key);
  if (found == entries_.end()) return nullptr;
  return audio::openDecodedStream(found->second, channels);   // the feed shares the bytes: nothing is copied on the thread that renders
}

core::Outcome<SoundAssets> loadSoundAssets(assets::GameFiles& game, const SoundWants& wants) {
  using Result = core::Outcome<SoundAssets>;
  SoundAssets out;
  for (const std::uint32_t entry : wants.banks) {
    const std::string name = "sound bank " + std::to_string(entry) + ": ";
    auto bytes = game.archive().readUnpacked(entry);
    if (!bytes.ok()) return Result::failure(name + bytes.error);
    auto bank = assets::readSoundBankEntry(bytes.value);
    if (!bank.ok()) return Result::failure(name + bank.error);
    if (bank.value.shape != assets::SoundBankEntryShape::Samples) return Result::failure(name + "the entry has no samples");
    out.banks.add(entry, std::move(bank.value.samples));
  }
  for (const std::uint32_t entry : wants.streams) {
    auto bytes = game.archive().readUnpacked(entry);
    if (!bytes.ok()) return Result::failure("sound stream " + std::to_string(entry) + ": " + bytes.error);
    out.streams.add(streamKeyOfEntry(entry), std::move(bytes.value));
  }
  std::map<std::uint32_t, std::vector<std::uint8_t>> packs;   // an entry that holds several clips is read once
  for (std::size_t clip = 0; clip < wants.clips.size(); ++clip) {
    const ClipPlace& place = wants.clips[clip];
    const std::string name = "sound clip " + std::to_string(clip) + " (entry " + std::to_string(place.entry) + "): ";
    auto found = packs.find(place.entry);
    if (found == packs.end()) {
      auto bytes = game.archive().readUnpacked(place.entry);
      if (!bytes.ok()) return Result::failure(name + bytes.error);
      found = packs.emplace(place.entry, std::move(bytes.value)).first;
    }
    if (place.section == kWholeClipEntry) {
      out.streams.add(streamKeyOfClip(static_cast<std::uint32_t>(clip)), found->second);
      continue;
    }
    const auto section = assets::r5PackSection(found->second, place.section);
    if (!section.ok()) return Result::failure(name + "section " + std::to_string(place.section) + ": " + section.error);
    out.streams.add(streamKeyOfClip(static_cast<std::uint32_t>(clip)), std::vector<std::uint8_t>(section.value.begin(), section.value.end()));
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::host
