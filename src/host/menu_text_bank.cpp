#include "host/menu_text_bank.h"

#include <string>

#include "assets/menu/menu_tables.h"

namespace kamata::host {

namespace {

std::uint32_t le32(const std::vector<std::uint8_t>& b, std::size_t at) {
  return at + 4 <= b.size() ? (std::uint32_t{b[at]} | std::uint32_t{b[at + 1]} << 8 | std::uint32_t{b[at + 2]} << 16 | std::uint32_t{b[at + 3]} << 24) : 0;
}
std::uint16_t le16(const std::vector<std::uint8_t>& b, std::size_t at) { return at + 2 <= b.size() ? static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8)) : std::uint16_t{0}; }

}  // namespace

core::Outcome<MenuTextBank> MenuTextBank::read(assets::GameFiles& game) {
  using Result = core::Outcome<MenuTextBank>;
  auto sections = assets::readMenuLayoutSections(game);
  if (!sections.ok()) return Result::failure(sections.error);
  MenuTextBank bank(std::move(sections.value));
  const assets::MenuRaceRelease& race = game.release().menu.race;
  for (std::uint32_t k = 0; k < race.textFileCount; ++k) {   // K8 R7: the race's text files; one the archive cannot give is an empty bank (its page's line draws nothing)
    auto file = game.archive().readUnpacked(race.textFileFirst + k);
    bank.addRaceFile(file.ok() ? std::move(file.value) : std::vector<std::uint8_t>{});
  }
  return Result::success(std::move(bank));
}

const std::vector<std::uint8_t>& MenuTextBank::section(std::uint32_t k) const {
  static const std::vector<std::uint8_t> kNone;
  return k < sections_.size() ? sections_[k] : kNone;
}

const std::vector<std::uint8_t>& MenuTextBank::current() const {
  static const std::vector<std::uint8_t> kNone;
  if (raceMode_ != kNoRace) return raceMode_ < raceFiles_.size() ? raceFiles_[raceMode_] : kNone;
  const std::uint32_t word = installed_ != nullptr ? *installed_ : 0;
  const std::uint32_t k = word == 0 ? 0 : word - kLayoutHandleBase;   // a word that is no handle of ours is past the pack: no bank, the line draws nothing
  return section(k);
}

std::uint32_t MenuTextBank::count() const { return le16(current(), 0); }   // the file's first halfword (the game's loader copies it into the second)

std::uint16_t MenuTextBank::half(std::uint32_t id, std::uint32_t index) const {
  const std::vector<std::uint8_t>& b = current();
  if (static_cast<std::uint64_t>(id) * 4 + 8 > b.size()) return 0;
  const std::uint64_t at = static_cast<std::uint64_t>(le32(b, id * 4 + 4)) + static_cast<std::uint64_t>(index) * 2;
  return at + 2 <= b.size() ? le16(b, static_cast<std::size_t>(at)) : std::uint16_t{0};
}

}  // namespace kamata::host
