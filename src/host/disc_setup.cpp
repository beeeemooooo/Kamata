#include "host/disc_setup.h"

#include <cstdio>
#include <system_error>

#include "assets/disc_volume.h"
#include "assets/game_files.h"
#include "host/path_text.h"
#include "host/settings_file.h"

namespace kamata::host {

namespace fs = std::filesystem;

namespace {

// The setup ends the run; in a run someone plays, the player has seen why in a dialog.
DiscChoice giveUp(DiscChoice choice, std::string why) {
  choice.giveUp = true;
  choice.message = std::move(why);
  return choice;
}

// Checks, opens and unpacks `chd` into `target`, showing what fails. Sets `disc` and `iniDisc` when it worked.
DiscChoice unpack(DiscChoice choice, const fs::path& chd, const fs::path& target, DiscSetupUi& ui, const DiscOpener& open) {
  choice.log.push_back("setting up the disc from " + utf8Of(chd));
  auto source = open(chd);
  if (!source.ok()) {
    const std::string why = utf8Of(chd) + "\nis not a disc image Kamata can use: " + source.error + "\n\nKamata reads Ridge Racer V, USA release (SLUS-20002), as a CHD file. Nothing was written.";
    ui.message("Kamata: not the game's disc", why, true);
    return giveUp(std::move(choice), "not a disc image Kamata can use: " + source.error);
  }
  const DiscExtraction made = ui.showProgress([&](const ExtractProgressFn& progress) { return extractDisc(*source.value, target, progress); });
  if (made.status == ExtractStatus::Cancelled) {
    ui.message("Kamata: first start", "The game's files were not unpacked, and nothing was kept.\nStart Kamata again to choose your disc image.", false);
    return giveUp(std::move(choice), "the unpacking was cancelled: nothing was kept");
  }
  if (made.status == ExtractStatus::Failed) {
    ui.message("Kamata: the unpacking failed", made.message + "\n\nNothing was kept.", true);
    return giveUp(std::move(choice), "the game's files could not be unpacked: " + made.message);
  }
  choice.log.push_back("unpacked the disc: " + made.message);
  choice.disc = target;
  choice.iniDisc = kUnpackedDiscFolder;
  return choice;
}

}  // namespace

void QuietDiscSetupUi::message(const std::string& title, const std::string& body, bool error) { std::fprintf(stderr, "%s%s: %s\n", error ? "error: " : "", title.c_str(), body.c_str()); }

DiscExtraction QuietDiscSetupUi::showProgress(const std::function<DiscExtraction(const ExtractProgressFn&)>& extract) {
  int lastTenth = -1;
  return extract([&](const ExtractProgress& p) {
    const int tenth = p.bytesTotal == 0 ? 10 : static_cast<int>(p.bytesDone * 10 / p.bytesTotal);
    if (tenth != lastTenth) {
      lastTenth = tenth;
      std::fprintf(stderr, "unpacking the disc: %d%%\n", tenth * 10);
    }
    return true;
  });
}

namespace {

// The checked game's files as the file system the unpacking reads: the image is opened once, checked by `GameFiles`, and read through it.
class CheckedDisc final : public assets::FileSystem {
 public:
  explicit CheckedDisc(std::unique_ptr<assets::GameFiles> game) : game_(std::move(game)) {}
  core::Outcome<std::optional<assets::FileInfo>> stat(std::string_view path) override { return game_->files().stat(path); }
  core::Outcome<std::size_t> read(std::string_view path, std::uint64_t offset, std::span<std::uint8_t> out) override { return game_->files().read(path, offset, out); }
  core::Outcome<std::vector<assets::DirectoryEntry>> list(std::string_view directory) override { return game_->files().list(directory); }

 private:
  std::unique_ptr<assets::GameFiles> game_;
};

}  // namespace

core::Outcome<std::unique_ptr<assets::FileSystem>> openPlayerDisc(const fs::path& chd) {
  using Result = core::Outcome<std::unique_ptr<assets::FileSystem>>;
  std::error_code ec;
  if (!fs::is_regular_file(chd, ec)) return Result::failure("not a file");
  auto game = assets::GameFiles::open(chd);
  if (!game.ok()) return Result::failure(game.error);
  return Result::success(std::make_unique<CheckedDisc>(std::move(game.value)));
}

namespace {

// A disc found with no setup: a dropped CHD is not needed then, and the log says so.
DiscChoice found(DiscChoice choice, const DiscRequest& request, fs::path disc) {
  if (!request.droppedChd.empty()) choice.log.push_back("the disc image dropped on kamata is not used: a disc is set up already (" + utf8Of(disc) + ")");
  choice.disc = std::move(disc);
  return choice;
}

}  // namespace

DiscChoice chooseDisc(const DiscRequest& request, DiscSetupUi& ui, const DiscOpener& open) {
  DiscChoice choice;
  if (!request.named.empty() || !request.windowed) return found(std::move(choice), request, request.named);   // the command line or the environment; a run with no window reads nothing else
  std::error_code ec;
  const fs::path target = request.root / kUnpackedDiscFolder;
  if (const fs::path named = resolveSettingPath(request.root, request.iniDisc); !named.empty()) {
    if (!hasDiscManifest(named) && fs::exists(named, ec)) return found(std::move(choice), request, named);   // the player's own folder or CHD: read as named
    if (const core::Status whole = checkUnpackedDisc(named); whole.ok()) return found(std::move(choice), request, named);
    else choice.log.push_back("the disc kamata.ini names cannot be used: " + whole.error);
  }
  if (checkUnpackedDisc(target).ok()) {   // unpacked before, and the ini does not name it (a fresh ini, or one that names a disc no longer there)
    choice.iniDisc = kUnpackedDiscFolder;
    return found(std::move(choice), request, target);
  }
  if (!request.droppedChd.empty()) return unpack(std::move(choice), request.droppedChd, target, ui, open);
  if (!request.mayAsk) return choice;   // no disc: the run fails later with the usual message
  if (!ui.welcome(target)) return giveUp(std::move(choice), "no disc was chosen");
  const std::optional<fs::path> chd = ui.pickChd();
  if (!chd) return giveUp(std::move(choice), "no disc was chosen");
  return unpack(std::move(choice), *chd, target, ui, open);
}

}  // namespace kamata::host
