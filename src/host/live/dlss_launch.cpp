#include "host/live/dlss_launch.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>

#include "host/apply_settings.h"
#include "host/live/dlss_addon.h"
#include "host/live/launch_dialogs.h"
#include "host/live/progress_window.h"
#include "host/path_text.h"
#include "render/frontend/settings.h"

namespace kamata::host::live {

std::string dlssDirectoryFor(const RaceOptions& options, std::string& note) {
  if (carriedAntiAliasing(options) != render::AntiAliasing::Dlaa) return {};
  const dlss::Release& release = dlss::pinnedRelease();
  std::filesystem::path folder;
  bool mayAsk = options.playedByHand();
  if (const char* own = std::getenv("KAMATA_DLSS_FOLDER"); own != nullptr && *own != '\0') {   // a developer's own copy of the files: never asked about, never fetched
    folder = pathFromUtf8(own);
    mayAsk = false;
  } else if (!options.dlssFolder.empty()) {
    folder = pathFromUtf8(options.dlssFolder);
  } else {
    note = "DLAA needs a folder for NVIDIA's DLSS files and this run has none: the own TAA is used";
    return {};
  }
  if (dlss::verified(folder, release)) return utf8Of(folder);   // sizes and SHA-256 at every start: a file replaced since the install is not loaded
  if (!mayAsk) {
    note = "DLAA was chosen and NVIDIA's DLSS files are not in " + utf8Of(folder) + " (this run asks nothing): the own TAA is used";
    return {};
  }
  // The download shows its progress in a small window with a Cancel button (a cancel ends it cleanly: the own TAA is used); the window opens after the question is answered yes.
  std::unique_ptr<ProgressWindow> window;
  const auto ask = [&](const std::string& title, const std::string& text) {
    if (!askLaunchQuestion(title, text)) return false;
    window = std::make_unique<ProgressWindow>("Kamata: downloading NVIDIA's DLSS files", "Downloading and checking the DLSS files...");
    return true;
  };
  const auto progress = [&](const dlss::Progress& p) { return !window || window->update(p.done, p.total); };
  const dlss::Step step = dlss::settle(folder, release, dlss::httpsFetch(release), ask, dlss::nvidiaAdapterPresent(), progress);
  window.reset();
  note = step.note;
  return step.ready ? utf8Of(folder) : std::string();
}

}  // namespace kamata::host::live
