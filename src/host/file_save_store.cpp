#include "host/file_save_store.h"

#include <cstdio>
#include <filesystem>

#include "career/icon_set.h"
#include "host/file_bytes.h"

namespace kamata::host {

FileSaveStore::Current FileSaveStore::read() const {
  Current out;
  std::error_code problem;
  const bool exists = std::filesystem::exists(path_, problem);
  if (problem) {
    out.unreadable = true;
    out.reason = "cannot tell whether " + path_ + " exists: " + problem.message();
    return out;
  }
  if (!exists) return out;  // no file: every slot is empty
  auto bytes = readFileBytes(path_);
  if (!bytes.ok()) {
    out.unreadable = true;
    out.reason = bytes.error;
    return out;
  }
  auto careers = decodeCareerFile(bytes.value);
  if (!careers.ok()) {
    out.unreadable = true;
    out.reason = careers.error;
    return out;
  }
  out.present = true;
  out.bytes = std::move(bytes.value);
  out.careers = std::move(careers.value);
  return out;
}

career::SlotState FileSaveStore::state(std::size_t slot) const {
  if (slot >= career::kSlotCount) return career::SlotState::Empty;
  const Current c = read();
  if (c.unreadable) return career::SlotState::Unreadable;
  return c.careers.slots[slot] ? career::SlotState::Used : career::SlotState::Empty;
}

core::Outcome<career::Record> FileSaveStore::load(std::size_t slot) {
  using Result = core::Outcome<career::Record>;
  if (slot >= career::kSlotCount) return Result::failure("slot out of range");
  const Current c = read();
  if (c.unreadable) return Result::failure(c.reason);
  if (!c.careers.slots[slot]) return Result::failure("slot is empty");
  return Result::success(*c.careers.slots[slot]);
}

core::Status FileSaveStore::save(std::size_t slot, const career::Record& record) {
  if (slot >= career::kSlotCount) return core::failed("slot out of range");
  if (record.name_long[0] == 0) return core::failed("a record with no first name byte would read back as an empty slot");
  const Current current = read();
  if (current.unreadable) return core::failed("the career file cannot be read, so it is not overwritten: " + current.reason);
  Careers next = current.careers;
  next.slots[slot] = record;
  next.icon_set_flag = career::iconFlagAfterSave(record.gp_progress, next.icon_set_flag);  // the game's save path (`0x2ABC18` state 2): the flag follows the entry saved when the icon set changes (SAVE.md 6)
  return write(current, next);
}

std::uint8_t FileSaveStore::iconSetFlag() const {
  const Current c = read();
  return c.unreadable ? 0 : c.careers.icon_set_flag;
}

bool FileSaveStore::hasFolder() const {
  const Current c = read();
  return c.unreadable || c.present;
}

core::Status FileSaveStore::createFolder() {
  const Current current = read();
  core::Status made = core::done();
  if (current.unreadable) made = core::failed("the career file cannot be read, so the folder is not made: " + current.reason);
  else if (!current.present) made = write(current, Careers{});
  // The menu goes on as if the card had made the folder (the game's failure message is not ported, D2040): the log says why the career file is not there.
  if (!made.ok() && !saidFolderRefused_) {
    saidFolderRefused_ = true;
    std::fprintf(stderr, "career: the empty folder is not kept (%s); the memory card's menu goes on without it\n", made.error.c_str());
  }
  return made;
}

core::Status FileSaveStore::replaceAll(const Careers& careers) {
  for (const auto& slot : careers.slots)
    if (slot && slot->name_long[0] == 0) return core::failed("an entry with no first name byte would read back as an empty slot");
  const Current current = read();
  if (current.unreadable) return core::failed("the career file cannot be read, so it is not overwritten: " + current.reason);
  return write(current, careers);
}

core::Status FileSaveStore::quarantineDamaged() {
  const Current current = read();
  if (!current.unreadable) return core::failed("the career file is not damaged");
  std::error_code problem;
  std::filesystem::remove(damagedPath(), problem);
  std::filesystem::rename(path_, damagedPath(), problem);
  if (problem) return core::failed("cannot keep the damaged file: " + problem.message());
  return core::done();
}

core::Status FileSaveStore::restoreFromBackup() {
  const Current current = read();
  if (!current.unreadable) return core::failed("the career file is not damaged");
  const auto backup = readFileBytes(backupPath());
  if (!backup.ok() || !decodeCareerFile(backup.value).ok()) return core::failed("there is no good backup to restore");
  const core::Status kept = quarantineDamaged();
  if (!kept.ok()) return kept;
  return writeFileBytes(path_, backup.value);
}

core::Status FileSaveStore::write(const Current& current, const Careers& next) {
  const std::vector<std::uint8_t> bytes = encodeCareerFile(next);
  // The previous good file becomes the backup first (only a file that decodes, see the header).
  if (current.present) {
    const core::Status kept = writeFileBytes(backupPath(), current.bytes);
    if (!kept.ok()) return core::failed("the previous save could not be kept: " + kept.error);
  }
  const core::Status written = writeFileBytes(path_, bytes);
  if (!written.ok()) return written;
  // As the game does (SAVE.md 7): read the file back and compare. A short or damaged write is an error, never a save.
  const auto back = readFileBytes(path_);
  if (!back.ok() || back.value != bytes) return core::failed("the career file did not read back as written: " + path_);
  return core::done();
}

}  // namespace kamata::host
