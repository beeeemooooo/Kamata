#pragma once
// The SaveStore over Kamata's own career file (K8 C1b, decision 7 and 8): three entries in one file, written through a temporary file that is renamed
// over it, the previous good file kept beside it as `<path>.bak`. The file is read and decoded on every call (no cache: another run or an import may change it).
//
// Safety rules:
// - A save whose write fails (the backup or the new file cannot be written, or the file written does not read back equal) leaves the main file as it was;
//   the backup may then already hold the file as it was (one older generation is lost, never the current one).
// - A file that exists but cannot be read or decoded (damaged, a version this build does not know, a read error) is `Unreadable`, and `save` and `replaceAll`
//   REFUSE to write over it: the other entries are in it. The screen offers the player `quarantineDamaged` (the file is renamed to `<path>.damaged`, never
//   deleted) or `restoreFromBackup`, and only then saves.
// - The backup is taken only from a file that decodes, so a damaged file never replaces the last good one.
#include <string>

#include "career/save_store.h"
#include "host/career_file.h"

namespace kamata::host {

class FileSaveStore final : public career::SaveStore {
 public:
  explicit FileSaveStore(std::string path) : path_(std::move(path)) {}

  career::SlotState state(std::size_t slot) const override;
  core::Outcome<career::Record> load(std::size_t slot) override;
  core::Status save(std::size_t slot, const career::Record& record) override;
  // The file's icon flag; an unreadable file answers 0 (the first set): `save` refuses that file, so the slot save ends unported after its icon calls.
  std::uint8_t iconSetFlag() const override;

  // The empty folder (D1642) is a good file with no entry: it is there when the file is (a file that cannot be read counts, it holds the player's other entries). `createFolder` writes that file when there is none.
  bool hasFolder() const override;
  core::Status createFolder() override;

  // Replaces every entry at once (an import; the shell asks the player first): the same write rules as `save`.
  core::Status replaceAll(const Careers& careers);

  // For an Unreadable file: keep it as `<path>.damaged` (an older `.damaged` is replaced) so that a new save can start.
  core::Status quarantineDamaged();
  // For an Unreadable file: put the backup in its place when the backup decodes. The damaged file is kept as `<path>.damaged`.
  core::Status restoreFromBackup();

  const std::string& path() const { return path_; }
  std::string backupPath() const { return path_ + ".bak"; }
  std::string damagedPath() const { return path_ + ".damaged"; }

 private:
  // What is on disk now: no file (every slot empty), a good file, or an unreadable one (with the reason).
  struct Current {
    bool unreadable = false;
    std::string reason;
    bool present = false;                    // a good file is there; `bytes` and `careers` hold it
    std::vector<std::uint8_t> bytes;
    Careers careers;
  };
  Current read() const;
  core::Status write(const Current& current, const Careers& next);

  std::string path_;
  bool saidFolderRefused_ = false;   // the refusal of `createFolder` is written to the log once (D2040)
};

}  // namespace kamata::host
