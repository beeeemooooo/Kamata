// The portable launch's disc with no disc (docs/status/k8/portable-launch.md 3): a made-up disc in memory unpacked (the files, the manifest, the start's check that catches a truncated or missing
// file, a cancel or failure that leaves nothing named), and every decision of the first start over a fake UI: a ready disc asks nothing, a chosen CHD is unpacked and the ini value given, a cancel at
// the welcome, the picker or the progress, a wrong disc, a CHD dropped on a hidden run, a hidden run with no CHD, and the command line or the environment winning.
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

#include "assets_test_support.h"
#include "check.h"
#include "host/disc_extract.h"
#include "host/disc_setup.h"
#include "host/lock_file.h"

int g_failures = 0;

namespace {

using namespace kamata::host;
namespace fs = std::filesystem;
using kamata::assets::test::MemoryFiles;

std::vector<std::uint8_t> bytes(std::size_t count, std::uint8_t seed) {
  std::vector<std::uint8_t> out(count);
  for (std::size_t i = 0; i < count; ++i) out[i] = static_cast<std::uint8_t>(seed + i * 7);
  return out;
}

std::unique_ptr<MemoryFiles> madeUpDisc() {
  auto disc = std::make_unique<MemoryFiles>();
  disc->add("SYSTEM.CNF", bytes(40, 1));
  disc->add("BIG.ALL", bytes((3u << 20) + 123, 2));   // several of the extractor's pieces
  disc->add("EMPTY.BIN", {});
  return disc;
}

std::uintmax_t sizeOf(const fs::path& file) {
  std::error_code ec;
  return fs::file_size(file, ec);
}

fs::path freshFolder(const fs::path& work, const char* name) {
  const fs::path folder = work / name;
  fs::remove_all(folder);
  fs::create_directories(folder);
  return folder;
}

void testExtract(const fs::path& work) {
  const fs::path root = freshFolder(work, "extract");
  const fs::path disc = root / "disc";
  auto source = madeUpDisc();
  std::uint64_t calls = 0, lastDone = 0, total = 0;
  const DiscExtraction made = extractDisc(*source, disc, [&](const ExtractProgress& p) {
    ++calls;
    lastDone = p.bytesDone;
    total = p.bytesTotal;
    return true;
  });
  CHECK(made.status == ExtractStatus::Done);
  CHECK(calls >= 4 && lastDone == total && total == 40 + (3u << 20) + 123);
  CHECK(sizeOf(disc / "BIG.ALL") == (3u << 20) + 123 && sizeOf(disc / "SYSTEM.CNF") == 40 && fs::exists(disc / "EMPTY.BIN"));
  CHECK(hasDiscManifest(disc) && checkUnpackedDisc(disc).ok() && !fs::exists(root / "disc.part"));

  // The start's check: a truncated file, a missing one, a missing manifest.
  fs::resize_file(disc / "BIG.ALL", 100);
  CHECK(!checkUnpackedDisc(disc).ok());
  // Unpacked again over it: an earlier unpack (it has a manifest) is replaced.
  CHECK(extractDisc(*source, disc, nullptr).status == ExtractStatus::Done && checkUnpackedDisc(disc).ok() && !fs::exists(root / "disc.old"));
  fs::remove(disc / "SYSTEM.CNF");
  CHECK(!checkUnpackedDisc(disc).ok());
  CHECK(!checkUnpackedDisc(root / "nothing").ok());

  // Cancelled halfway: nothing named, nothing left.
  const fs::path cancelled = root / "cancelled";
  int left = 2;
  const DiscExtraction stopped = extractDisc(*source, cancelled, [&](const ExtractProgress&) { return --left > 0; });
  CHECK(stopped.status == ExtractStatus::Cancelled && !fs::exists(cancelled) && !fs::exists(root / "cancelled.part"));

  // A folder of the user's (no manifest) where the unpack goes is renamed aside, never deleted.
  const fs::path theirs = root / "theirs";
  fs::create_directories(theirs);
  std::ofstream(theirs / "keep.txt") << "mine";
  CHECK(extractDisc(*source, theirs, nullptr).status == ExtractStatus::Done && checkUnpackedDisc(theirs).ok());
  bool kept = false;
  for (const auto& entry : fs::directory_iterator(root)) kept = kept || (entry.path().filename().string().starts_with("theirs.old-") && fs::exists(entry.path() / "keep.txt"));
  CHECK(kept);

  // What a killed unpack left: removed when its lock is not held; a live one (lock held open) and a folder that is not ours (no lock) are left alone; the unpack refuses to go over either.
  const fs::path later = root / "later";
  CHECK(clearUnfinishedUnpack(later) == UnfinishedUnpack::None);
  fs::create_directories(unfinishedUnpackOf(later));
  std::ofstream(unfinishedUnpackOf(later) / "R5.ALL") << "half";
  CHECK(clearUnfinishedUnpack(later) == UnfinishedUnpack::NotOurs && fs::exists(unfinishedUnpackOf(later) / "R5.ALL"));
  CHECK(extractDisc(*source, later, nullptr).status == ExtractStatus::Failed && fs::exists(unfinishedUnpackOf(later) / "R5.ALL"));
  {
    const HeldLockFile held(unfinishedUnpackOf(later) / kUnpackLockName);   // what the unpacking start holds
    CHECK(clearUnfinishedUnpack(later) == UnfinishedUnpack::InProgress && fs::exists(unfinishedUnpackOf(later) / "R5.ALL"));
    CHECK(extractDisc(*source, later, nullptr).status == ExtractStatus::Failed);
  }
  CHECK(clearUnfinishedUnpack(later) == UnfinishedUnpack::Removed && !fs::exists(unfinishedUnpackOf(later)));
  CHECK(extractDisc(*source, later, nullptr).status == ExtractStatus::Done && !fs::exists(later / kUnpackLockName) && checkUnpackedDisc(later).ok());

  // A disc that fails to read: nothing named.
  MemoryFiles unreadable;
  unreadable.add("BAD/NAME", bytes(4, 3));   // a name with a separator: refused before anything is written
  const DiscExtraction failed = extractDisc(unreadable, root / "failed", nullptr);
  CHECK(failed.status == ExtractStatus::Failed && !fs::exists(root / "failed") && !fs::exists(root / "failed.part"));
}

// A fake UI: scripted answers, and what was shown.
class FakeUi final : public DiscSetupUi {
 public:
  bool goOn = true;
  std::optional<fs::path> chosen;
  bool cancelProgress = false;
  int welcomes = 0, picks = 0, errors = 0, notices = 0, progresses = 0;

  bool welcome(const fs::path&) override {
    ++welcomes;
    return goOn;
  }
  std::optional<fs::path> pickChd() override {
    ++picks;
    return chosen;
  }
  void message(const std::string&, const std::string&, bool error) override { ++(error ? errors : notices); }
  DiscExtraction showProgress(const std::function<DiscExtraction(const ExtractProgressFn&)>& extract) override {
    ++progresses;
    return extract([this](const ExtractProgress&) { return !cancelProgress; });
  }
};

// Opens "good.chd" as the made-up disc; anything else is not the game.
DiscOpener fakeOpener(int& opened) {
  return [&opened](const fs::path& chd) -> kamata::core::Outcome<std::unique_ptr<kamata::assets::FileSystem>> {
    ++opened;
    if (chd.filename() != "good.chd") return kamata::core::Outcome<std::unique_ptr<kamata::assets::FileSystem>>::failure("SYSTEM.CNF names SLES_123.45, a release Kamata does not know");
    return kamata::core::Outcome<std::unique_ptr<kamata::assets::FileSystem>>::success(madeUpDisc());
  };
}

DiscRequest handPlayed(const fs::path& root) {
  DiscRequest r;
  r.windowed = true;
  r.mayAsk = true;
  r.root = root;
  return r;
}

void testChoices(const fs::path& work) {
  int opened = 0;
  const DiscOpener open = fakeOpener(opened);

  {  // The first start: welcome, picker, unpack, the ini value; the next start asks nothing.
    const fs::path root = freshFolder(work, "first");
    FakeUi ui;
    ui.chosen = root / "good.chd";
    const DiscChoice first = chooseDisc(handPlayed(root), ui, open);
    CHECK(!first.giveUp && first.disc == (root / "disc").string() && first.iniDisc == std::optional<std::string>("disc"));
    CHECK(ui.welcomes == 1 && ui.picks == 1 && ui.progresses == 1 && ui.errors == 0 && checkUnpackedDisc(root / "disc").ok());
    DiscRequest next = handPlayed(root);
    next.iniDisc = "disc";
    FakeUi quiet;
    const DiscChoice second = chooseDisc(next, quiet, open);
    CHECK(!second.giveUp && second.disc == (root / "disc").string() && !second.iniDisc && quiet.welcomes == 0 && quiet.progresses == 0);
    // A fresh ini (no disc named) finds the unpacked disc and names it.
    const DiscChoice fresh = chooseDisc(handPlayed(root), quiet, open);
    CHECK(fresh.disc == (root / "disc").string() && fresh.iniDisc == std::optional<std::string>("disc") && quiet.welcomes == 0);
    // An ini naming a disc that is gone still finds the unpack beside it, names it, and asks nothing.
    DiscRequest gone = handPlayed(root);
    gone.iniDisc = "moved away";
    const DiscChoice back = chooseDisc(gone, quiet, open);
    CHECK(back.disc == root / "disc" && back.iniDisc == std::optional<std::string>("disc") && quiet.welcomes == 0);
    // An unpack that no longer checks is set up again.
    fs::resize_file(root / "disc" / "BIG.ALL", 5);
    FakeUi again;
    again.chosen = root / "good.chd";
    const DiscChoice redone = chooseDisc(next, again, open);
    CHECK(!redone.giveUp && again.welcomes == 1 && checkUnpackedDisc(root / "disc").ok());
  }
  {  // The ini names the player's own folder (no manifest) or a CHD: read as named.
    const fs::path root = freshFolder(work, "named");
    fs::create_directories(root / "my disc");
    DiscRequest r = handPlayed(root);
    r.iniDisc = "my disc";
    FakeUi ui;
    CHECK(chooseDisc(r, ui, open).disc == (root / "my disc").string() && ui.welcomes == 0);
  }
  {  // Cancel at the welcome, at the picker, during the unpack: the run ends, nothing named.
    const fs::path root = freshFolder(work, "cancel");
    FakeUi atWelcome;
    atWelcome.goOn = false;
    const DiscChoice a = chooseDisc(handPlayed(root), atWelcome, open);
    CHECK(a.giveUp && a.disc.empty() && atWelcome.picks == 0);
    FakeUi atPicker;
    const DiscChoice b = chooseDisc(handPlayed(root), atPicker, open);
    CHECK(b.giveUp && atPicker.picks == 1 && atPicker.progresses == 0);
    FakeUi atProgress;
    atProgress.chosen = root / "good.chd";
    atProgress.cancelProgress = true;
    const DiscChoice c = chooseDisc(handPlayed(root), atProgress, open);
    CHECK(c.giveUp && !c.iniDisc && atProgress.notices == 1 && !fs::exists(root / "disc") && !fs::exists(root / "disc.part"));
  }
  {  // A wrong disc: an error, the run ends, nothing written.
    const fs::path root = freshFolder(work, "wrong");
    FakeUi ui;
    ui.chosen = root / "other.chd";
    const DiscChoice wrong = chooseDisc(handPlayed(root), ui, open);
    CHECK(wrong.giveUp && ui.errors == 1 && ui.progresses == 0 && !wrong.iniDisc && !fs::exists(root / "disc"));
  }
  {  // A hidden run: a dropped CHD is unpacked with no dialog; with none, no disc and no question.
    const fs::path root = freshFolder(work, "hidden");
    DiscRequest r = handPlayed(root);
    r.mayAsk = false;
    QuietDiscSetupUi quiet;
    const DiscChoice none = chooseDisc(r, quiet, open);
    CHECK(!none.giveUp && none.disc.empty());
    r.droppedChd = root / "good.chd";
    const DiscChoice dropped = chooseDisc(r, quiet, open);
    CHECK(!dropped.giveUp && dropped.disc == (root / "disc").string() && dropped.iniDisc == std::optional<std::string>("disc"));
  }
  {  // The command line or the environment wins; a run with no window reads nothing else and asks nothing.
    const fs::path root = freshFolder(work, "named-first");
    FakeUi ui;
    DiscRequest r = handPlayed(root);
    r.named = "C:/env/disc";
    r.iniDisc = "elsewhere";
    r.droppedChd = root / "good.chd";
    const DiscChoice env = chooseDisc(r, ui, open);
    CHECK(env.disc == "C:/env/disc" && !env.iniDisc && ui.welcomes == 0 && ui.progresses == 0);
    DiscRequest headless = handPlayed(root);
    headless.windowed = false;
    headless.mayAsk = false;
    headless.iniDisc = "disc";
    CHECK(chooseDisc(headless, ui, open).disc.empty() && ui.welcomes == 0);
  }
}

}  // namespace

int main(int argc, char** argv) {
  const fs::path work = argc > 1 ? fs::path(argv[1]) : fs::current_path() / "host_disc_setup_tmp";   // ctest runs it in the build tree's tests folder
  std::error_code cleared;
  fs::remove_all(work, cleared);   // a run starts from an empty folder: what an earlier run left (a stale sweep, an old ini) must not decide this one
  fs::create_directories(work);
  testExtract(work);
  testChoices(work);
  std::printf("%s (%d failures)\n", g_failures == 0 ? "ok" : "FAILED", g_failures);
  return g_failures == 0 ? 0 : 1;
}
