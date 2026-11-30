#pragma once
// Which disc a run reads, and the first start that sets it up (ours, the portable launch: docs/status/k8/portable-launch.md 3): `--disc` and the environment first; then, for a windowed run, the
// disc `kamata.ini` names, the unpacked disc beside the exe, and else the player's CHD (dropped on the exe, or chosen in a picker when someone plays) checked and unpacked beside the exe. The dialogs
// are behind `DiscSetupUi` (host/live/launch_dialogs.h has the system's), so every decision here runs in a test.
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "assets/file_system.h"
#include "core/outcome.h"
#include "host/disc_extract.h"

namespace kamata::host {

// What the first start shows and asks. A run nobody plays has one that asks nothing (`QuietDiscSetupUi`).
class DiscSetupUi {
 public:
  virtual ~DiscSetupUi() = default;
  // Says what is needed and where it goes; true when the player goes on (OK), false to give up.
  virtual bool welcome(const std::filesystem::path& target) = 0;
  // The CHD the player chose; none when the picker was cancelled.
  virtual std::optional<std::filesystem::path> pickChd() = 0;
  // A message the player reads before the run ends or goes on (`error`: something failed; else a notice).
  virtual void message(const std::string& title, const std::string& body, bool error) = 0;
  // Runs `extract` while showing its progress; the progress function `extract` is given returns false when the player cancelled.
  virtual DiscExtraction showProgress(const std::function<DiscExtraction(const ExtractProgressFn&)>& extract) = 0;
};

// The UI of a run nobody plays (hidden, a tool): no dialog; it never asks and never cancels, and its messages go to standard error.
class QuietDiscSetupUi final : public DiscSetupUi {
 public:
  bool welcome(const std::filesystem::path&) override { return false; }
  std::optional<std::filesystem::path> pickChd() override { return std::nullopt; }
  void message(const std::string& title, const std::string& body, bool error) override;
  DiscExtraction showProgress(const std::function<DiscExtraction(const ExtractProgressFn&)>& extract) override;
};

// Opens a CHD the player gave as the disc to unpack, after checking it is the game's release (`openPlayerDisc`); a test gives its own.
using DiscOpener = std::function<core::Outcome<std::unique_ptr<assets::FileSystem>>(const std::filesystem::path&)>;

// The real opener: the image must open as a disc and be a release Kamata knows (SYSTEM.CNF names its executable and its archive table checks: `assets::GameFiles::open`). Fails saying why.
core::Outcome<std::unique_ptr<assets::FileSystem>> openPlayerDisc(const std::filesystem::path& chd);

struct DiscRequest {
  std::filesystem::path named;          // the disc the command line or the environment names (`discPath`); wins when not empty
  bool windowed = false;                // a windowed run (the flow, or --race in a window): only such a run reads the ini's disc or sets one up
  bool mayAsk = false;                  // someone plays the run: the welcome and the picker may be shown
  std::filesystem::path root;           // the data root (the ini's folder): where `disc` is unpacked and a relative ini value is from
  std::string iniDisc;                  // the ini's `disc`, as written
  std::filesystem::path droppedChd;     // a CHD dropped on the exe; empty: none
};

struct DiscChoice {
  std::filesystem::path disc;           // the disc the run reads; empty: none (the run fails later with the usual "no disc" message)
  std::optional<std::string> iniDisc;   // the value to write as the ini's `disc` (the first start, or an unpacked disc the ini did not name yet)
  bool giveUp = false;                  // the setup was cancelled or failed: the run ends (exit 2), its reason in `message`
  std::string message;
  std::vector<std::string> log;         // lines for the log
};

// The folder the first start unpacks into, beside the ini, and the value the ini gets for it.
inline constexpr const char* kUnpackedDiscFolder = "disc";

DiscChoice chooseDisc(const DiscRequest& request, DiscSetupUi& ui, const DiscOpener& open = openPlayerDisc);


}  // namespace kamata::host
