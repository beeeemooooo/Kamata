// Kamata's career file, the file store, the game-file import and export, the card folder and the presets (K8 C1b), over made-up records.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "career/codec.h"
#include "career/slot_scan.h"
#include "career/rules/mode_gate.h"
#include "host/card_export.h"
#include "host/career_file.h"
#include "host/career_presets.h"
#include "host/file_bytes.h"
#include "host/file_save_store.h"
#include "check.h"

using namespace kamata;
namespace fs = std::filesystem;

int g_failures = 0;

namespace {

career::Record made_up_record(std::uint8_t seed, std::int8_t progress) {
  career::Record r;
  r.name_long[0] = 'A' + seed;
  r.name_short[0] = 'A' + seed;
  r.gp_progress = progress;
  r.career_distance = 1000u + seed;
  r.history[2].time = 4242u + seed;
  r.time_attack[1].best_total[13][4].name[11] = seed;
  r.reserved.tail[7] = 0x5A;
  return r;
}

const fs::path kDir = "career_host_tmp";

void fresh_dir() {
  std::error_code ignored;
  fs::remove_all(kDir, ignored);
  fs::create_directories(kDir);
}

void career_file_round_trip() {
  host::Careers c;
  c.slots[0] = made_up_record(1, 0);
  c.slots[2] = made_up_record(2, 5);
  const auto bytes = host::encodeCareerFile(c);
  const auto back = host::decodeCareerFile(bytes);
  CHECK(back.ok() && back.value == c);

  const auto empty = host::decodeCareerFile(host::encodeCareerFile(host::Careers{}));
  CHECK(empty.ok() && empty.value == host::Careers{});

  auto bad = bytes;
  bad[0] = 'X';
  CHECK(!host::decodeCareerFile(bad).ok());                  // magic
  bad = bytes;
  bad[4] = 2;
  CHECK(!host::decodeCareerFile(bad).ok());                  // a version this build does not know
  bad = bytes;
  bad[bytes.size() - 1] ^= 1;
  CHECK(!host::decodeCareerFile(bad).ok());                  // sum
  bad = bytes;
  bad.pop_back();
  CHECK(!host::decodeCareerFile(bad).ok());                  // cut short
  bad = bytes;
  bad.push_back(0);
  CHECK(!host::decodeCareerFile(bad).ok());                  // too long
  CHECK(!host::decodeCareerFile({}).ok());
}

void game_file_import_export() {
  host::Careers c;
  c.slots[1] = made_up_record(3, 5);
  c.icon_set_flag = 1;
  const auto exported = host::exportGameSave(c);
  CHECK(exported.ok() && exported.value.size() == career::kFileSize);
  if (!exported.ok()) return;
  CHECK(exported.value[0x69D0] == 1);  // the flag is written as it is held, and an import keeps it
  const auto imported = host::importGameSave(exported.value);
  CHECK(imported.ok() && imported.value == c);
  // The game's file made by the export is the codec's: decode then encode gives the same bytes.
  const auto decoded = career::decode(exported.value);
  CHECK(decoded.ok() && career::encode(decoded.value).value == exported.value);

  host::Careers low;
  low.slots[0] = made_up_record(4, 4);
  CHECK(host::exportGameSave(low).value[0x69D0] == 0);
  CHECK(host::importGameSave(host::exportGameSave(low).value).value.icon_set_flag == 0);
  CHECK(!host::exportGameSave(host::Careers{}).ok());  // no career: the all-zero file is not written
  auto broken = exported.value;
  broken[0x100] ^= 1;
  CHECK(!host::importGameSave(broken).ok());
}

void file_store() {
  fresh_dir();
  const std::string path = (kDir / "careers.kcar").string();
  host::FileSaveStore store(path);
  career::SaveStore& s = store;
  CHECK(s.state(0) == career::SlotState::Empty);  // no file yet
  CHECK(!s.load(0).ok());
  const auto a = made_up_record(1, 0);
  const auto b = made_up_record(2, 1);
  CHECK(s.save(0, a).ok());
  CHECK(s.state(0) == career::SlotState::Used && s.state(1) == career::SlotState::Empty);
  CHECK(!fs::exists(store.backupPath()));  // nothing to keep on the first save
  // The icon flag follows the entry saved, as the game's save path does: set from class 5, back to 0 below it.
  const auto readFlag = [&] { return host::decodeCareerFile(host::readFileBytes(path).value).value.icon_set_flag; };
  CHECK(readFlag() == 0);
  CHECK(s.save(1, made_up_record(5, 5)).ok() && readFlag() == 1);
  CHECK(s.iconSetFlag() == 1);   // the store answers the flag the slot save compares with the career's progress
  CHECK(s.save(1, made_up_record(5, 4)).ok() && readFlag() == 0);
  CHECK(s.iconSetFlag() == 0);
  host::Careers justA;
  justA.slots[0] = a;
  CHECK(store.replaceAll(justA).ok());  // back to the state the test goes on from
  CHECK(s.save(2, b).ok());
  CHECK(fs::exists(store.backupPath()));   // the previous file is kept
  host::FileSaveStore reopened(path);       // a new store reads the same file
  CHECK(reopened.load(0).ok() && reopened.load(0).value == a);
  CHECK(reopened.load(2).ok() && reopened.load(2).value == b);
  CHECK(!s.save(3, a).ok());
  CHECK(!s.save(1, career::Record{}).ok());

  // The backup holds the file before the last save: slot 0 only.
  host::FileSaveStore backup(store.backupPath());
  CHECK(backup.state(0) == career::SlotState::Used && backup.state(2) == career::SlotState::Empty);

  // A failing write leaves the old save: the temporary file's name is taken by a folder, so it cannot be written.
  fs::create_directories(path + ".tmp");
  CHECK(!s.save(1, b).ok());
  CHECK(s.state(1) == career::SlotState::Empty);
  CHECK(s.load(0).ok() && s.load(0).value == a && s.load(2).ok() && s.load(2).value == b);
  fs::remove_all(path + ".tmp");
  CHECK(s.save(1, b).ok());

  // A failing backup write fails the save and leaves the main file as it was.
  const auto before = host::readFileBytes(path);
  fs::create_directories(store.backupPath() + ".tmp");
  CHECK(!s.save(1, a).ok());
  CHECK(host::readFileBytes(path).value == before.value);
  fs::remove_all(store.backupPath() + ".tmp");

  // A damaged file is Unreadable, and a save REFUSES to write over it: it holds the other entries. Twice, so the backup is shown to survive.
  const auto goodBackup = host::readFileBytes(store.backupPath());
  {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "not a career file";
  }
  CHECK(s.state(0) == career::SlotState::Unreadable);
  CHECK(!s.load(0).ok());
  CHECK(!s.save(0, a).ok());
  CHECK(!s.save(0, a).ok());
  CHECK(!store.replaceAll(host::Careers{}).ok());
  CHECK(host::readFileBytes(store.backupPath()).value == goodBackup.value);
  // The player's two ways out: restore the backup, or keep the damaged file aside and start over.
  CHECK(store.restoreFromBackup().ok());
  CHECK(s.state(0) == career::SlotState::Used && s.state(2) == career::SlotState::Used);  // the backup: the file before the last save
  CHECK(fs::exists(store.damagedPath()));
  {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "damaged again";
  }
  CHECK(store.quarantineDamaged().ok());
  CHECK(s.state(0) == career::SlotState::Empty);  // no file now
  CHECK(s.save(0, a).ok());
  CHECK(s.state(0) == career::SlotState::Used && s.state(1) == career::SlotState::Empty);
  CHECK(!store.quarantineDamaged().ok());  // nothing damaged to keep

  // A file of a version this build does not know is Unreadable too, and not overwritten.
  auto newer = host::readFileBytes(path).value;
  newer[4] = 9;
  {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(newer.data()), static_cast<std::streamsize>(newer.size()));
  }
  CHECK(s.state(0) == career::SlotState::Unreadable);
  CHECK(!s.save(1, b).ok());
  CHECK(host::readFileBytes(path).value == newer);
  CHECK(store.quarantineDamaged().ok());

  host::Careers all;
  all.slots[1] = a;
  CHECK(store.replaceAll(all).ok());
  CHECK(s.state(0) == career::SlotState::Empty && s.state(1) == career::SlotState::Used);
  // The career a run continues (playtest 6: the run starts on Continue with it): the first saved one, not slot 0, loaded as it was saved.
  CHECK(career::continueSlot(s) == std::optional<std::size_t>{1} && career::holdsAnySave(s));
  const career::CareerToContinue continued = career::careerToContinue(s);
  CHECK(continued.career.has_value() && continued.career->slot == 1 && continued.career->record == a && continued.problem.empty());
  host::FileSaveStore none((kDir / "none.kcar").string());
  CHECK(!career::careerToContinue(none).career.has_value() && career::careerToContinue(none).problem.empty() && !career::holdsAnySave(none));   // no file: nothing to continue, nothing wrong
  {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << "damaged";
  }
  CHECK(!career::careerToContinue(s).career.has_value() && career::holdsAnySave(s));   // an unreadable file: nothing is loaded (the load screen offers the repair), yet the card holds files
}

// A store whose slot says it holds a career and then fails to load it: the boot says which entry and why, and loads nothing.
class FailingStore final : public career::SaveStore {
 public:
  career::SlotState state(std::size_t slot) const override { return slot == 2 ? career::SlotState::Used : career::SlotState::Empty; }
  core::Outcome<career::Record> load(std::size_t) override { return core::Outcome<career::Record>::failure("read error"); }
  core::Status save(std::size_t, const career::Record&) override { return core::failed("not here"); }
};

// D1642: the game's folder with no save in it is a good file with no entry; it is kept across stores and a save goes into it.
void empty_folder() {
  fresh_dir();
  const std::string path = (kDir / "folder.kcar").string();
  host::FileSaveStore store(path);
  CHECK(!store.hasFolder());                       // no file: no folder
  CHECK(store.createFolder().ok() && store.hasFolder());
  CHECK(store.state(0) == career::SlotState::Empty && !career::holdsAnySave(store));   // made empty: no career
  host::FileSaveStore reopened(path);
  CHECK(reopened.hasFolder() && career::continueSlot(reopened) == std::nullopt);
  CHECK(reopened.createFolder().ok() && !fs::exists(reopened.backupPath()));   // already there: nothing is written
  CHECK(reopened.save(1, made_up_record(3, 0)).ok() && reopened.hasFolder() && reopened.state(1) == career::SlotState::Used);
  std::ofstream(path, std::ios::binary | std::ios::trunc) << "junk";   // a file that cannot be read still holds the player's entries: it is a folder, and it is not made over
  CHECK(host::FileSaveStore(path).hasFolder() && !host::FileSaveStore(path).createFolder().ok());
}

void continue_reports_a_failed_load() {
  FailingStore store;
  const career::CareerToContinue continued = career::careerToContinue(store);
  CHECK(!continued.career.has_value() && continued.problem == "entry 3: read error");
}

void card_folder() {
  fresh_dir();
  host::IconSets icons;
  for (std::size_t set = 0; set < 2; ++set) {
    icons[set].iconSys = {static_cast<std::uint8_t>(10 + set)};
    for (std::size_t i = 0; i < 3; ++i) icons[set].icons[i] = {static_cast<std::uint8_t>(20 + 10 * set + i)};
  }
  const std::string folder = (kDir / "card").string();
  host::Careers low;
  low.slots[0] = made_up_record(1, 2);
  CHECK(host::exportCardFolder(folder, "DATA", low, icons).ok());
  CHECK(host::readFileBytes((fs::path(folder) / "icon.sys").string()).value == icons[0].iconSys);
  CHECK(host::readFileBytes((fs::path(folder) / "icon2.ico").string()).value == icons[0].icons[1]);
  CHECK(host::readFileBytes((fs::path(folder) / "DATA").string()).value.size() == career::kFileSize);
  host::Careers high;
  high.slots[0] = made_up_record(1, 5);
  high.icon_set_flag = 1;
  CHECK(host::exportCardFolder(folder, "DATA", high, icons).ok());
  CHECK(host::readFileBytes((fs::path(folder) / "icon3.ico").string()).value == icons[1].icons[2]);  // the second set from class 5
  CHECK(!host::exportCardFolder(folder, "DATA", host::Careers{}, icons).ok());
  CHECK(!host::exportCardFolder(folder, "DATA", low, host::IconSets{}).ok());  // empty icon sets
}

void presets() {
  // Empty defaults are refused (playtest 3: a preset over them had the music list's size 0, so the course card offered no track).
  CHECK(!host::makePresetRecord(host::CareerPreset::EverythingUnlocked, career::RecordDefaults{}).ok());
  career::RecordDefaults defaults;   // known defaults: the initialiser writes the list's size, 10 (the game's `0x27A548`)
  for (std::size_t d = 0; d < career::kDifficultyCount; ++d) {
    defaults.templates[d].list_unlock_level = 10;
    defaults.written[d][0x231C] = 1;
  }
  std::vector<career::Record> made;
  for (const auto p : host::allPresets()) {
    const auto r = host::makePresetRecord(p, defaults);
    CHECK(r.ok());
    if (!r.ok()) return;
    made.push_back(r.value);
    host::Careers c;
    c.slots[0] = r.value;
    const auto game = host::exportGameSave(c);
    CHECK(game.ok() && host::importGameSave(game.value).value == c);  // each is a valid game file
    CHECK(host::decodeCareerFile(host::encodeCareerFile(c)).value == c);
  }
  CHECK(made.size() == 4 && !(made[0] == made[1]) && !(made[1] == made[2]) && !(made[2] == made[3]));
  CHECK(made[0].gp_progress == 0 && made[2].gp_progress == 5);
  // "ending": classes 0 to 3 passed by the class-clear steps, one class short of the ending (progress 4, milestones 1 at difficulty 1: the class list's EXTRA row opens class 4).
  CHECK(made[3].gp_progress == 4 && made[3].gp_milestones == 1 && made[3].difficulty == 1);
  CHECK(made[3].gp_wins[0] == 1 && made[3].gp_wins[3] == 1 && made[3].gp_wins[4] == 0 && made[3].gp_perfect[3] == 1);
  CHECK(made[3].course_unlocked[0] == 1 && made[3].course_unlocked[12] == 1 && made[3].course_unlocked[13] == 0);   // classes 1 to 3 opened theirs, class 4's course is still shut
  CHECK(made[3].car_state[2] == career::CarState::Available && made[3].car_state[17] == career::CarState::Available && made[3].car_state[9] == career::CarState::Won);   // class 4's list: each group's third car
  CHECK(host::presetName(host::CareerPreset::BeforeEnding) == "ending");
  CHECK(made[2].mode_unlocked_count == 8 && made[2].course_unlocked_count == 14);
  CHECK(made[0].list_unlock_level == 10 && made[1].list_unlock_level == 13 && made[2].list_unlock_level == 14);   // the new record's, then as the odometer raises it
  CHECK(career::mode_list_gate(made[2], 0x2C).gate == career::ModeGate::Open && career::mode_list_gate(made[2], 0x2A).gate == career::ModeGate::Open &&
        career::mode_list_gate(made[2], 0x31).gate == career::ModeGate::Open);   // "all": the Free Run, the Time Attack and the second group's modes are open
  CHECK(career::mode_list_gate(made[0], 0x2C).gate != career::ModeGate::Open);   // a new career: shut, as the game's
  CHECK(host::presetName(host::CareerPreset::MidCareer) == "mid");

  // With defaults that already set flags (as the game's init does), every stored count still equals its flags.
  career::RecordDefaults init = defaults;
  for (auto& t : init.templates) {
    t.mode_unlocked = {1, 0, 1, 0, 1, 0, 0};
    t.course_unlocked[2] = t.course_unlocked[3] = 1;
  }
  const auto mid = host::makePresetRecord(host::CareerPreset::MidCareer, init);
  const auto all = host::makePresetRecord(host::CareerPreset::EverythingUnlocked, init);
  CHECK(mid.ok() && all.ok());
  if (mid.ok() && all.ok()) {
    CHECK(mid.value.mode_unlocked_count == 1 + 5);  // modes 0 to 3 set by the preset, 4 by the defaults
    CHECK(mid.value.course_unlocked_count == 9);
    CHECK(all.value.mode_unlocked_count == 8 && all.value.challenge_open_count == 5);
  }
}

}  // namespace

int main() {
  career_file_round_trip();
  game_file_import_export();
  file_store();
  empty_folder();
  continue_reports_a_failed_load();
  card_folder();
  presets();
  std::error_code ignored;
  fs::remove_all(kDir, ignored);
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("career host: all checks passed\n");
  return 0;
}
