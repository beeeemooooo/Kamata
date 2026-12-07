#pragma once
// A SaveStore that keeps its slots in memory and records every call, for the menus' tests. It follows the contract's refusals (a slot out of range,
// a record with no first name byte) and can be told to fail loads and saves, or to report a slot as unreadable.
#include <array>
#include <optional>
#include <vector>

#include "career/icon_set.h"
#include "career/save_store.h"

namespace kamata::career {

class RecordingSaveStore final : public SaveStore {
 public:
  enum class Call { State, Load, Save };
  struct Entry {
    Call call;
    std::size_t slot;
    bool operator==(const Entry&) const = default;
  };

  SlotState state(std::size_t slot) const override {
    log_.push_back({Call::State, slot});
    if (slot >= kSlotCount) return SlotState::Empty;
    if (unreadable_[slot]) return SlotState::Unreadable;
    return slots_[slot] ? SlotState::Used : SlotState::Empty;
  }

  core::Outcome<Record> load(std::size_t slot) override {
    log_.push_back({Call::Load, slot});
    if (slot >= kSlotCount) return core::Outcome<Record>::failure("slot out of range");
    if (fail_loads_ || unreadable_[slot]) return core::Outcome<Record>::failure("slot unreadable (fake)");
    if (!slots_[slot]) return core::Outcome<Record>::failure("slot is empty");
    return core::Outcome<Record>::success(*slots_[slot]);
  }

  core::Status save(std::size_t slot, const Record& record) override {
    log_.push_back({Call::Save, slot});
    if (slot >= kSlotCount) return core::failed("slot out of range");
    if (record.name_long[0] == 0) return core::failed("a record with no first name byte would read back as an empty slot");
    if (fail_saves_) return core::failed("save failed (fake)");
    slots_[slot] = record;
    unreadable_[slot] = false;
    icon_flag_ = iconFlagAfterSave(record.gp_progress, icon_flag_);
    return core::done();
  }

  std::uint8_t iconSetFlag() const override { return icon_flag_; }

  // The empty folder (D1642): kept as a flag. Neither call is logged: the screens' own `state` calls are the ones the log holds.
  bool hasFolder() const override {
    if (folder_) return true;
    for (std::size_t slot = 0; slot < kSlotCount; ++slot)
      if (slots_[slot] || unreadable_[slot]) return true;
    return false;
  }
  core::Status createFolder() override {
    if (fail_saves_) return core::failed("save failed (fake)");
    folder_ = true;
    return core::done();
  }

  // Test set-up; none of these is logged.
  void set_icon_flag(std::uint8_t flag) { icon_flag_ = flag; }
  void put(std::size_t slot, const Record& record) { slots_.at(slot) = record; }
  void set_unreadable(std::size_t slot, bool on) { unreadable_.at(slot) = on; }
  void fail_loads(bool on) { fail_loads_ = on; }
  void fail_saves(bool on) { fail_saves_ = on; }
  const std::vector<Entry>& calls() const { return log_; }
  void clear_calls() { log_.clear(); }

 private:
  std::array<std::optional<Record>, kSlotCount> slots_{};
  std::array<bool, kSlotCount> unreadable_{};
  mutable std::vector<Entry> log_;
  std::uint8_t icon_flag_ = 0;
  bool folder_ = false;
  bool fail_loads_ = false;
  bool fail_saves_ = false;
};

}  // namespace kamata::career
