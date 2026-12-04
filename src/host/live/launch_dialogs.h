#pragma once
// The system's dialogs of the launch (ours, the portable launch: docs/status/k8/portable-launch.md 2 and 3), shown only in a run someone plays and before SDL starts: the message boxes, the picker for
// the player's CHD and the shell's progress dialog with Cancel while it is unpacked, as Fukami shows them. Windows only; elsewhere the messages go to standard error and nothing is asked.
#include <string>

#include "host/disc_setup.h"

namespace kamata::host::live {

// A message box (and the same line on standard error).
void showLaunchMessage(const std::string& title, const std::string& body, bool error);

// A Yes/No question in a message box (and on standard error); true for Yes.
bool askLaunchQuestion(const std::string& title, const std::string& body);

// The same question with the information icon, for a notice that is no warning (the update check's: a newer release is out); true for Yes.
bool askLaunchNotice(const std::string& title, const std::string& body);

class SystemDiscSetupUi final : public DiscSetupUi {
 public:
  bool welcome(const std::filesystem::path& target) override;
  std::optional<std::filesystem::path> pickChd() override;
  void message(const std::string& title, const std::string& body, bool error) override { showLaunchMessage(title, body, error); }
  DiscExtraction showProgress(const std::function<DiscExtraction(const ExtractProgressFn&)>& extract) override;
};

}  // namespace kamata::host::live
