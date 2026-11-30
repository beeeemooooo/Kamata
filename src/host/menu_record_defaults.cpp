#include "host/menu_record_defaults.h"

#include "assets/record_initialiser.h"
#include "career/record_initialiser.h"
#include "load/disc_game.h"

namespace kamata::host {

core::Outcome<career::RecordDefaults> gameRecordDefaults(const assets::ExecutableImage& image, const assets::ReleaseInfo& release) {
  const auto source = assets::readRecordInitialiserSource(image, release.recordInitialiser);
  if (!source.ok()) return core::Outcome<career::RecordDefaults>::failure("the new record's defaults: " + source.error);
  auto made = career::make_record_defaults(source.value);
  if (!made.ok()) return core::Outcome<career::RecordDefaults>::failure("the new record's defaults: " + made.error);
  return made;
}

core::Outcome<career::RecordDefaults> gameRecordDefaultsOf(const std::filesystem::path& disc) {
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) return core::Outcome<career::RecordDefaults>::failure(game.error);
  return gameRecordDefaults(game.value->image(), game.value->release());
}

std::shared_ptr<const career::RecordDefaults> menuRecordDefaults(const career::RecordDefaults& made, const career::Record* fromSave) {
  if (fromSave == nullptr) return std::make_shared<const career::RecordDefaults>(made);
  auto defaults = std::make_shared<career::RecordDefaults>();
  for (std::size_t difficulty = 0; difficulty < career::kDifficultyCount; ++difficulty) {
    career::Record r = *fromSave;
    r.difficulty = static_cast<std::int8_t>(difficulty);
    defaults->templates[difficulty] = r;   // the mask stays zero: unknown, `fresh_record` takes the whole template
  }
  return defaults;
}

}  // namespace kamata::host
